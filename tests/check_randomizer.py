"""Shuffle both games thousands of times and check that nothing went missing.

    python tests/check_randomizer.py [SEEDS]

Needs EB_PACK and REDUX_PACK, and a C compiler. For every seed and set of options it
checks the rules in src/game/randomizer.c from the outside: things only trade places,
what the story asks for stays put, and nothing but the tables' own fields changes.
"""

import ctypes
import hashlib
import os
import random
import re
import struct
import subprocess
import sys
import tempfile
from collections import Counter
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from ebtools.redux_preview import pack_assets  # noqa: E402

TABLES = [
    "data/item_configuration_table.bin",
    "data/npc_config_table.bin",
    "data/store_table.bin",
    "data/enemy_configuration_table.bin",
    "data/btl_entry_ptr_table.bin",
    "data/enemy_battle_groups_table.bin",
    "data/enemy_placement_groups_ptr_table.bin",
    "data/enemy_placement_groups.bin",
    "overworld_sprites/sprite_grouping_ptr_table.bin",
    "overworld_sprites/sprite_grouping_data.bin",
    "data/initial_stats.bin",
    "data/stats_growth_vars.bin",
    "data/psi_ability_table.bin",
    "data/btl_entry_bg_table.bin",
    "data/overworld_event_music_table.bin",
]
(ITEMS, NPCS, STORES, ENEMIES, GROUP_PTRS, GROUPS, PLACE_PTRS, PLACES, SPRITE_PTRS, SPRITES) = range(10)
START, GROWTH, PSI, BACKGROUNDS, MUSIC = range(10, 15)
KINDS = [
    "presents",
    "shops",
    "prices",
    "drops",
    "start",
    "enemies",
    "strength",
    "rewards",
    "growth",
    "psi",
    "party",
    "people",
    "colors",
    "backgrounds",
    "music",
]
OFF, LIGHT, FAIR, CHAOS = range(4)
SPRITE_ROOM = 512
SEEDS = 1 << 21
HEROES = [
    [1, 6, 437, 466, 470, 471, 17, 21],
    [2, 467, 18, 22],
    [3, 468, 19, 23],
    [4, 469, 20, 24],
]
# The same code has to give the same game in every later version. A new number here
# breaks every adventure someone has started: raise RANDOMIZER_VERSION instead.
KNOWN = {"earthbound": "134f40c2d99f0983", "redux": "a55b327f25306933"}


class Options(ctypes.Structure):
    _fields_ = [("seed", ctypes.c_uint32), ("style", ctypes.c_uint8 * len(KINDS))]
    _fields_ += [("cave", ctypes.c_uint8), ("redux", ctypes.c_bool)]


def options(seed, redux, style=OFF, **styles):
    """Every kind in one style, except the ones named."""
    return Options(seed, (ctypes.c_uint8 * len(KINDS))(*(styles.get(k, style) for k in KINDS)), 0, redux)


class Table(ctypes.Structure):
    _fields_ = [("data", ctypes.POINTER(ctypes.c_uint8)), ("size", ctypes.c_size_t)]


def word(data, at):
    return struct.unpack_from("<H", data, at)[0]


def percent(was, now, low, high, least=1, most=1 << 32):
    """Now is was times something between low and high percent, rounded."""
    return now == was or max(least, was * low // 100 - 10) <= now <= max(least, min(most, was * high // 100 + 10))


class Game:
    def __init__(self, library, name):
        self.lib = ctypes.CDLL(library)
        self.lib.randomizer_shuffle.restype = ctypes.c_bool
        self.lib.randomizer_parse.restype = ctypes.c_bool
        self.redux = name == "redux"
        assets = pack_assets(Path(os.environ["REDUX_PACK" if self.redux else "EB_PACK"]).read_bytes())
        self.old = [bytes(assets[t]) for t in TABLES]
        self.dialogue = bytes(assets["dialogue/dialogue.bin"])
        self.story = {i for i in range(1, 254) if self.old[ITEMS][i * 39 + 25] in (0x3A, 0x3B)}
        self.story |= set(self.story_list())

    @staticmethod
    def story_list():
        source = (ROOT / "src/game/randomizer.c").read_text(encoding="utf-8")
        body = re.search(r"story_items\[\] = \{(.*?)\};", source, re.S)[1]
        return [int(n) for n in re.findall(r"\d+", re.sub(r"/\*.*?\*/", "", body))]

    def shuffle(self, options):
        buffers = [ctypes.create_string_buffer(t, len(t) + SPRITE_ROOM) for t in self.old]
        tables = (Table * len(TABLES))()
        for t, b, old in zip(tables, buffers, self.old, strict=True):
            t.data, t.size = ctypes.cast(b, ctypes.POINTER(ctypes.c_uint8)), len(old)
        assert self.lib.randomizer_shuffle(ctypes.byref(options), tables)
        assert all(t.size == len(old) or i == SPRITES for i, (t, old) in enumerate(zip(tables, self.old, strict=True)))
        assert tables[SPRITES].size <= len(self.old[SPRITES]) + SPRITE_ROOM
        return [b.raw[: t.size] for b, t in zip(buffers, tables, strict=True)]

    def placed(self, tables):
        """Every group reference, as (offset, group)."""
        out = []
        for at in range(4, len(tables[PLACE_PTRS]), 4):
            p = (word(tables[PLACE_PTRS], at) | tables[PLACE_PTRS][at + 2] << 16) - 0xD0BBAC
            if not 0 <= p <= len(tables[PLACES]) - 4:
                continue
            flag, first, second = struct.unpack_from("<HBB", tables[PLACES], p)
            need, total, p = 8 * bool(first) + 8 * bool(flag and second), 0, p + 4
            while total < need:
                total += tables[PLACES][p]
                out.append((p + 1, word(tables[PLACES], p + 1)))
                p += 3
            assert total == need, "a list of groups doesn't add up"
        return out

    def group(self, number):
        at = (int.from_bytes(self.old[GROUP_PTRS][number * 8 : number * 8 + 3], "little")) - 0xD0D52D
        out = []
        while self.old[GROUPS][at] != 0xFF:
            out.append((self.old[GROUPS][at], word(self.old[GROUPS], at + 1)))
            at += 3
        return out

    def check(self, options):
        new = self.shuffle(options)
        style = dict(zip(KINDS, options.style, strict=True))
        may_change = [set() for _ in TABLES]
        old = self.old
        worth = lambda t, v: v - 256 if v >= 256 else word(t[ITEMS], v * 39 + 26)  # noqa: E731

        def traded(kind, slots, read):
            before, after = [read(old, s) for s in slots], [read(new, s) for s in slots]
            assert Counter(before) == Counter(after), "something went missing"
            for b, a in zip(before, after, strict=True):
                if b != a:
                    assert not {b, a} & (self.story | {0, 256}), f"story item moved: {b} {a}"
                    if style[kind] != CHAOS and worth(old, a) and worth(old, b):
                        low, high = sorted(max(30, worth(old, v)) for v in (a, b))
                        assert high <= low * 4, f"not a fair trade: {b} {a}"
            return sum(b != a for b, a in zip(before, after, strict=True))

        moved = {}
        if style["presents"]:
            boxes = [i * 17 + 13 for i in range(len(old[NPCS]) // 17) if old[NPCS][i * 17] == 2]
            moved["presents"] = traded("presents", boxes, lambda t, at: word(t[NPCS], at))
            may_change[NPCS] = {at + n for at in boxes for n in (0, 1)}
        if style["shops"]:
            shelves = range(len(old[STORES]))
            moved["shops"] = traded("shops", shelves, lambda t, at: t[STORES][at])
            may_change[STORES] = set(shelves)
            for at in range(0, len(new[STORES]), 7):
                was, now = (Counter(t[STORES][at : at + 7]) for t in (old, new))
                assert all(n == 1 or not i or n <= was[i] for i, n in now.items()), "sold twice in one shop"
                assert all(worth(new, i) or i in was for i in now), "something is free"
        if style["drops"]:
            drops = [i * 94 + 88 for i in range(len(old[ENEMIES]) // 94)]
            moved["drops"] = traded("drops", drops, lambda t, at: t[ENEMIES][at])
            may_change[ENEMIES] |= {at for at in drops if not old[ENEMIES][at - 2]}
        if style["enemies"]:
            before, after = self.placed(old), self.placed(new)
            moved["enemies"] = sum(b != a for b, a in zip(before, after, strict=True))
            becomes = {}
            for (at, b), (at2, a) in zip(before, after, strict=True):
                assert at == at2 and becomes.setdefault(b, a) == a, "a group moved to two places"
                may_change[PLACES] |= {at, at + 1}
            assert sorted(becomes) == sorted(becomes.values()), "a group went missing"
            for b, a in becomes.items():
                was, now = self.group(b), self.group(a)
                if a != b:
                    assert max(a, b) < 431, "a story battle moved"
                    # bosses stay home, and nothing ends up on ground it can't walk on
                    ids = [i for _, i in was + now]
                    assert not any(old[ENEMIES][i * 94 + 86] for i in ids), "a boss moved"
                    assert len({old[ENEMIES][i * 94 + 32] for i in ids}) == 1, "wrong ground"
                    may_change[GROUP_PTRS] |= {a * 8 + n for n in (4, 5, 6)}
                assert new[GROUP_PTRS][a * 8 + 4 : a * 8 + 7] == old[GROUP_PTRS][b * 8 + 4 : b * 8 + 7], "when to run"
        for kind in KINDS:
            if style[kind] and kind not in moved:
                n = getattr(self, f"check_{kind}")(new, style[kind], may_change)
                # With few levels in play and most trades refused, a light shuffle can leave them all (seed 801)
                assert n or (kind == "psi" and style[kind] == LIGHT), f"{kind} changed nothing"
                moved[kind] = n
        for name, b, a, allowed in zip(TABLES, old, new, may_change, strict=True):
            changed = {i for i, (x, y) in enumerate(zip(b, a[: len(b)], strict=True)) if x != y} if b != a else set()
            assert changed <= allowed, f"{name} changed at {sorted(changed - allowed)[:5]}"
        return moved, new

    def check_prices(self, new, style, may_change):
        old, changed = self.old[ITEMS], 0
        for i in range(len(old) // 39):
            at = i * 39 + 26
            was, now = word(old, at), word(new[ITEMS], at)
            if i in self.story or not was:
                assert was == now, f"price of {i}"
            assert percent(was, now, *(None, (85, 120), (70, 140), (33, 300))[style], 2, 9999), (
                f"price of {i}: {was} {now}"
            )
            may_change[ITEMS] |= {at, at + 1}
            changed += was != now
        return changed

    def check_start(self, new, style, may_change):
        old, now = self.old[START], new[START]
        given = [i for b, i in zip(old[10:20], now[10:20], strict=True) if b != i]
        assert len(given) == len(set(given)) == (1 if style == LIGHT else 3) and not set(given) & (self.story | {0}), (
            given
        )
        assert old[10:20].rstrip(b"\0") == now[10:20][: len(old[10:20].rstrip(b"\0"))], "lost something"
        assert word(now, 4) < 1000 if style == CHAOS else 20 <= word(now, 4) <= (100 if style == LIGHT else 200)
        assert style == CHAOS or all(word(self.old[ITEMS], i * 39 + 26) <= 300 for i in given)
        may_change[START] = {4, 5, *range(10, 20)}
        return len(given)

    def scaled(self, new, may_change, limits, fields):
        """Enemies' numbers stay within limits(old row), and twins stay twins."""
        changed, twins = 0, {}
        for i in range(len(self.old[ENEMIES]) // 94):
            was, now = (t[ENEMIES][i * 94 : i * 94 + 94] for t in (self.old, new))
            low, high, cap = limits(was)
            for at, size in fields:
                b, a = (int.from_bytes(t[at : at + size], "little") for t in (was, now))
                if was[55] in (0, 72, 73, 105):
                    assert a == b, f"enemy {i} is not to be changed"
                assert percent(b, a, low, high, 0, max(b, cap(size))), f"enemy {i} at {at}: {b} {a}"
                assert b == a == 0 or a or size == 1, f"enemy {i} at {at} became 0"
                changed += a != b
                key = (was[1:27], was[54], b, at)
                assert twins.setdefault(key, a) == a, f"enemy {i} differs from its twin"
                may_change[ENEMIES] |= {i * 94 + at + n for n in range(size)}
        return changed

    def check_strength(self, new, style, may_change):
        low, most = (None, (90, 110), (80, 125), (50, 200))[style]
        high = lambda e: most if word(e, 56) > 20 else min(most, 125)  # noqa: E731
        fields = [(33, 2), (56, 2), (58, 2), (60, 1)]
        return self.scaled(new, may_change, lambda e: (low, high(e), lambda size: 9999), fields)

    def check_rewards(self, new, style, may_change):
        limits = (None, (85, 120), (70, 140), (33, 300))[style]
        return self.scaled(new, may_change, lambda e: (*limits, lambda size: 1 << 32), [(37, 4), (41, 2)])

    def check_growth(self, new, style, may_change):
        old, now = self.old[GROWTH], new[GROWTH]
        for who in range(0, 28, 7):
            if style == CHAOS:
                assert sorted(old[who : who + 7]) == sorted(now[who : who + 7])
        low, high = (0.8, 1.25) if style == LIGHT else (0.66, 1.5)
        assert style == CHAOS or all(max(2, b * low) - 1 <= a <= b * high + 1 for b, a in zip(old, now, strict=True))
        assert max(now) <= max(old)
        may_change[GROWTH] = set(range(28))
        return sum(b != a for b, a in zip(old, now, strict=True))

    def check_psi(self, new, style, may_change):
        old, now, changed = self.old[PSI], new[PSI], 0
        for at in (6, 7, 8):
            rows = [(old[i], old[i + at], now[i + at]) for i in range(0, len(old), 15) if old[i]]
            assert sorted(b for _, b, _ in rows) == sorted(a for *_, a in rows), "a level went missing"
            for family, b, a in rows:
                assert bool(b) == bool(a) and (family != 17 or a == b), "learns something new"
                changed += a != b
                if style == CHAOS:
                    continue
                assert max(a, b, 10) <= 2 * max(10, min(a, b)), (b, a)
                assert all(a < a2 for f, b2, a2 in rows if f == family and b and b < b2), "beta before alpha"
            may_change[PSI] |= {i + at for i in range(0, len(old), 15)}
        return changed

    def sprite(self, tables, number):
        at = (word(tables[SPRITE_PTRS], number * 4) - 0x1A7F) & 0xFFFF
        return tables[SPRITES][at : at + 41]

    def check_party(self, new, style, may_change):
        assert new[SPRITES].startswith(self.old[SPRITES]), "somebody else's pictures changed"
        count = len(self.old[SPRITE_PTRS]) // 4
        hostile = {word(self.old[ENEMIES], i * 94 + 30) for i in range(len(self.old[ENEMIES]) // 94)}
        looks, palettes, changed = [], set(), 0
        for ids in HEROES:
            walk, climb = (self.sprite(new, i) for i in (ids[0], ids[-1]))
            if style == LIGHT and new[SPRITE_PTRS][ids[0] * 4 :][:2] == self.old[SPRITE_PTRS][ids[0] * 4 :][:2]:
                continue
            changed += 1
            palettes.add(walk[3])
            everyone = [i for i in range(33, count) if self.sprite(self.old, i)[:25] == walk[:25]]
            assert len(walk) == 41 and everyone, "nobody has these pictures"
            assert style == CHAOS or any(i not in hostile for i in everyone), "a fair hero looks like an enemy"
            assert walk[25:41] == walk[13:17] * 2 + walk[21:25] * 2 and climb[9:41] == walk[9:13] * 8
            for i in ids:
                if i < count:
                    assert self.sprite(self.old, i)[:3] == walk[:3], f"sprite {i} is another size"
                    assert self.sprite(new, i) == (climb if 17 <= i <= 24 else walk)
                    may_change[SPRITE_PTRS] |= {i * 4, i * 4 + 1}
            looks.append(walk)
        assert len(set(looks)) == changed == (2 if style == LIGHT else 4) and len(palettes) == 1
        return changed

    def check_people(self, new, style, may_change):
        heroes = {i for ids in HEROES for i in ids}
        hostile = {word(self.old[ENEMIES], i * 94 + 30) for i in range(len(self.old[ENEMIES]) // 94)}
        before, after = Counter(), Counter()
        for i in range(len(self.old[SPRITE_PTRS]) // 4):
            was, now = self.sprite(self.old, i), self.sprite(new, i)
            pointers = [t[SPRITE_PTRS][i * 4 : i * 4 + 4] for t in (self.old, new)]
            if i in heroes or pointers[0] == pointers[1]:
                continue
            assert was[:3] == now[:3] and was[4:8] == now[4:8], f"sprite {i} is another size"
            assert len({now[at : at + 2] for at in range(9, 25, 2)}) == 8, f"sprite {i} can't walk"
            assert i > 32 and (style == CHAOS or i not in hostile)
            before[pointers[0]] += 1
            after[pointers[1]] += 1
            may_change[SPRITE_PTRS] |= {i * 4, i * 4 + 1}
        assert before == after, "somebody went missing"
        return sum(before.values())

    def check_colors(self, new, style, may_change):
        old, now, changed = self.old[ENEMIES], new[ENEMIES], 0
        for at in range(0, len(old), 94):
            if old[at + 55] in (0, 72, 73, 105) or (old[at + 86] and style != CHAOS):
                assert old[at + 53] == now[at + 53]
            changed += old[at + 53] != now[at + 53]
            may_change[ENEMIES].add(at + 53)
        assert set(old[53::94]) >= set(now[53::94])
        return changed

    def check_backgrounds(self, new, style, may_change):
        old, now, changed = self.old[BACKGROUNDS], new[BACKGROUNDS], 0
        rows = lambda t: [t[i : i + 4] for i in range(0, len(t), 4)]  # noqa: E731
        assert Counter(rows(old)) == Counter(rows(now))
        for i, (b, a) in enumerate(zip(rows(old), rows(now), strict=True)):
            if b != a:
                fighters = [self.old[ENEMIES][e * 94 : e * 94 + 94] for _, e in self.group(i)]
                assert not any(e[55] in (0, 72, 73, 105) or (e[86] and style != CHAOS) for e in fighters), i
                changed += 1
                may_change[BACKGROUNDS] |= set(range(i * 4, i * 4 + 4))
        return changed

    def check_music(self, new, style, may_change):
        becomes, battles = {}, {*range(96, 105), 141, 148}
        tracks = [(t[MUSIC][2::4], t[ENEMIES][55::94]) for t in (self.old, new)]
        for b, a in zip(*(area + fight for area, fight in tracks), strict=True):
            assert becomes.setdefault(b, a) == a, "a song became two"
            assert style == CHAOS or (a in battles) == (b in battles)
        assert len(set(becomes.values())) == len(becomes), "two songs became one"
        for still in (0, *range(30, 40), 42, 69, 70, 72, 73, 105, *range(160, 170)):
            assert becomes.get(still, still) == still, f"song {still} changed"
        may_change[MUSIC] = set(range(2, len(self.old[MUSIC]), 4))
        may_change[ENEMIES] |= set(range(55, len(self.old[ENEMIES]), 94))
        return sum(b != a for b, a in becomes.items())

    def check_story(self):
        """Every item a script looks for, takes or compares is on the list."""
        text = self.dialogue
        who = r"[\x00-\x06\xff]"
        wanted = {m[0][-1] for m in re.finditer(rf"\x1d\x05{who}.".encode("latin1"), text, re.S)}
        near = rb"\x19\x19\x00\x00\x1b\x04\x0b(.)(?:(?:\x1b[\x02\x03]....)\x0b(.))?"
        for m in re.finditer(near, text, re.S):
            wanted |= {g[0] for g in m.groups() if g}
        # 0x1D is also the end of a number in other commands: these read as commands but aren't
        noise = {29} if self.redux else set()
        missing = {i for i in wanted if 0 < i < 254} - self.story - noise
        assert len(wanted) > 25 and not missing, f"scripts ask for {sorted(missing)}"


def run(job):
    library, name, start, count = job
    game = Game(library, name)
    totals = Counter()
    for seed in range(start, start + count):
        rng = random.Random(seed)  # noqa: S311
        styles = [rng.randrange(4) for _ in KINDS] if seed % 4 == 0 else [seed % 4] * len(KINDS)
        chosen = options(seed * 7919 % SEEDS, game.redux, **dict(zip(KINDS, styles, strict=True)))
        moved, _ = game.check(chosen)
        for kind, n in moved.items():
            key = (kind, ("off", "light", "fair", "chaos")[styles[KINDS.index(kind)]])
            totals[key] += n
            totals[(*key, "runs")] += 1
    return totals


def check_alone(game):
    """A kind does the same whatever else is on, so nothing can be stuck to anything else."""
    for style in (LIGHT, FAIR, CHAOS):
        for kind in KINDS:
            game.check(options(99, game.redux, **{kind: style}))
    everything = game.shuffle(options(99, game.redux, CHAOS))
    for kind, table in (("presents", NPCS), ("shops", STORES), ("psi", PSI), ("backgrounds", BACKGROUNDS)):
        assert game.shuffle(options(99, game.redux, **{kind: CHAOS}))[table] == everything[table], kind


def check_codes(library):
    lib = ctypes.CDLL(library)
    lib.randomizer_parse.restype = ctypes.c_bool
    out = ctypes.create_string_buffer(15)
    rng = random.Random(1)  # noqa: S311
    letter = "[0-9A-HJKMNP-TV-Z]"
    slips = 0
    for _ in range(20000):
        a = options(rng.randrange(SEEDS), rng.random() < 0.5, **{k: rng.randrange(4) for k in KINDS})
        a.cave = rng.randrange(4)
        lib.randomizer_code(ctypes.byref(a), out)
        code = out.value.decode()
        assert re.fullmatch(f"{letter}{{4}}-{letter}{{4}}-{letter}{{4}}", code), code
        for typed in (code, code.lower().replace("-", ""), code.replace("0", "o").replace("1", "l")):
            b = Options()
            assert lib.randomizer_parse(typed.encode(), ctypes.byref(b)) and bytes(a) == bytes(b), typed
        at = rng.choice([i for i in range(14) if i not in (4, 9)])
        wrong = code[:at] + rng.choice("0123456789ABCDEFGHJKMNPQRSTVWXYZ".replace(code[at], "")) + code[at + 1 :]
        slips += lib.randomizer_parse(wrong.encode(), ctypes.byref(b))
    assert slips < 20000 / 12, slips  # one in 16 slips through
    for bad in ("", "ABCD", "ABCD-EFGH", "ABCD-EFGH-ABCD-1", "UUUU-UUUU-UUUU", "ABC!-EFGH-ABCD"):
        assert not lib.randomizer_parse(bad.encode(), ctypes.byref(Options())), bad


def build():
    library = str(Path(tempfile.mkdtemp(prefix="randomizer-")) / "randomizer.so")
    sources = [ROOT / "src/game/randomizer.c", ROOT / "src/game/ancient_cave.c"]
    command = [os.environ.get("CC", "cc"), "-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-shared", "-fPIC"]
    subprocess.run([*command, f"-I{ROOT}/src", *sources, "-o", library], check=True)  # noqa: S603
    return library


def main():
    seeds = int(sys.argv[1]) if len(sys.argv) > 1 else 2000
    library = build()
    check_codes(library)
    for name in KNOWN:
        game = Game(library, name)
        game.check_story()
        check_alone(game)
        styles = [game.check(options(12345, game.redux, style))[1] for style in (LIGHT, FAIR, CHAOS)]
        digest = hashlib.sha256(b"".join(sum(styles, []))).hexdigest()[:16]
        assert digest == KNOWN[name], f"{name}: seed 12345 now gives another game ({digest})"
    workers = os.cpu_count() or 1
    part = max(1, seeds // workers)
    with ProcessPoolExecutor(workers) as pool:
        for name in KNOWN:
            totals = sum(pool.map(run, [(library, name, i * part, part) for i in range(workers)]), Counter())
            averages = {
                f"{k[0]} {k[1]}": round(n / totals[(*k, "runs")]) for k, n in sorted(totals.items()) if len(k) == 2
            }
            assert averages["psi light"], "light never moves a PSI level"
            print(f"{name}: {part * workers} shuffles, moved on average {averages}")


if __name__ == "__main__":
    main()
