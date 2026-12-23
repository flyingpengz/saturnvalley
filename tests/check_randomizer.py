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
]
ITEMS, NPCS, STORES, ENEMIES, GROUP_PTRS, GROUPS, PLACE_PTRS, PLACES = range(8)
SWITCHES = ("presents", "shops", "drops", "enemies")
# The same code has to give the same game in every later version. A new number here
# breaks every adventure someone has started: raise RANDOMIZER_VERSION instead.
KNOWN = {"earthbound": "0ea85d9f299cc5fb", "redux": "fb986290134b900c"}


class Options(ctypes.Structure):
    _fields_ = [("seed", ctypes.c_uint32), *((n, ctypes.c_bool) for n in (*SWITCHES, "wild", "redux"))]


class Table(ctypes.Structure):
    _fields_ = [("data", ctypes.POINTER(ctypes.c_uint8)), ("size", ctypes.c_size_t)]


def word(data, at):
    return struct.unpack_from("<H", data, at)[0]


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
        buffers = [ctypes.create_string_buffer(t, len(t)) for t in self.old]
        tables = (Table * len(TABLES))()
        for t, b in zip(tables, buffers, strict=True):
            t.data, t.size = ctypes.cast(b, ctypes.POINTER(ctypes.c_uint8)), len(b)
        assert self.lib.randomizer_shuffle(ctypes.byref(options), tables)
        return [b.raw for b in buffers]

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
        may_change = [set() for _ in TABLES]
        old = self.old
        worth = lambda t, v: v - 256 if v >= 256 else word(t[ITEMS], v * 39 + 26)  # noqa: E731

        def traded(slots, read):
            before, after = [read(old, s) for s in slots], [read(new, s) for s in slots]
            assert Counter(before) == Counter(after), "something went missing"
            for b, a in zip(before, after, strict=True):
                if b != a:
                    assert not {b, a} & (self.story | {0, 256}), f"story item moved: {b} {a}"
                    if not options.wild and worth(old, a) and worth(old, b):
                        low, high = sorted(max(30, worth(old, v)) for v in (a, b))
                        assert high <= low * 4, f"not a fair trade: {b} {a}"
            return sum(b != a for b, a in zip(before, after, strict=True))

        moved = {}
        if options.presents:
            boxes = [i * 17 + 13 for i in range(len(old[NPCS]) // 17) if old[NPCS][i * 17] == 2]
            moved["presents"] = traded(boxes, lambda t, at: word(t[NPCS], at))
            may_change[NPCS] = {at + n for at in boxes for n in (0, 1)}
        if options.shops:
            shelves = range(len(old[STORES]))
            moved["shops"] = traded(shelves, lambda t, at: t[STORES][at])
            may_change[STORES] = set(shelves)
            for at in range(0, len(new[STORES]), 7):
                was, now = (Counter(t[STORES][at : at + 7]) for t in (old, new))
                assert all(n == 1 or not i or n <= was[i] for i, n in now.items()), "sold twice in one shop"
                assert all(worth(new, i) or i in was for i in now), "something is free"
        if options.drops:
            drops = [i * 94 + 88 for i in range(len(old[ENEMIES]) // 94)]
            moved["drops"] = traded(drops, lambda t, at: t[ENEMIES][at])
            may_change[ENEMIES] = {at for at in drops if not old[ENEMIES][at - 2]}
        if options.enemies:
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
        for name, b, a, allowed in zip(TABLES, old, new, may_change, strict=True):
            changed = {i for i, (x, y) in enumerate(zip(b, a, strict=True)) if x != y} if b != a else set()
            assert changed <= allowed, f"{name} changed at {sorted(changed - allowed)[:5]}"
        return moved, new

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
        mask = 15 if seed % 3 else random.Random(seed).randrange(1, 16)  # noqa: S311
        options = Options(seed * 7919 % (1 << 28), *(bool(mask >> i & 1) for i in range(4)), seed & 1, game.redux)
        moved, _ = game.check(options)
        for key, n in moved.items():
            assert n > 20, (key, n)
            totals[key, "wild" if options.wild else "fair"] += n
            totals[key, "wild" if options.wild else "fair", "runs"] += 1
    return totals


def check_codes(library):
    lib = ctypes.CDLL(library)
    lib.randomizer_parse.restype = ctypes.c_bool
    out = ctypes.create_string_buffer(10)
    rng = random.Random(1)  # noqa: S311
    slips = 0
    for _ in range(20000):
        a = Options(rng.randrange(1 << 28), *(rng.random() < 0.5 for _ in range(6)))
        lib.randomizer_code(ctypes.byref(a), out)
        code = out.value.decode()
        assert re.fullmatch(r"[0-9A-HJKMNP-TV-Z]{4}-[0-9A-HJKMNP-TV-Z]{4}", code), code
        for typed in (code, code.lower().replace("-", ""), code.replace("0", "o").replace("1", "l")):
            b = Options()
            assert lib.randomizer_parse(typed.encode(), ctypes.byref(b)) and bytes(a) == bytes(b), typed
        at = rng.choice([0, 1, 2, 3, 5, 6, 7, 8])
        wrong = code[:at] + rng.choice("0123456789ABCDEFGHJKMNPQRSTVWXYZ".replace(code[at], "")) + code[at + 1 :]
        slips += lib.randomizer_parse(wrong.encode(), ctypes.byref(b))
    assert slips < 20000 / 12, slips  # one in 16 slips through
    for bad in ("", "ABCD", "ABCD-EFGH-1", "UUUU-UUUU", "ABC!-EFGH"):
        assert not lib.randomizer_parse(bad.encode(), ctypes.byref(Options())), bad


def build():
    library = str(Path(tempfile.mkdtemp(prefix="randomizer-")) / "randomizer.so")
    source = ROOT / "src/game/randomizer.c"
    command = [os.environ.get("CC", "cc"), "-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-shared", "-fPIC"]
    subprocess.run([*command, f"-I{ROOT}/src", source, "-o", library], check=True)  # noqa: S603
    return library


def main():
    seeds = int(sys.argv[1]) if len(sys.argv) > 1 else 2000
    library = build()
    check_codes(library)
    for name in KNOWN:
        game = Game(library, name)
        game.check_story()
        styles = [game.check(Options(12345, True, True, True, True, wild, game.redux))[1] for wild in (False, True)]
        digest = hashlib.sha256(b"".join(styles[0] + styles[1])).hexdigest()[:16]
        assert digest == KNOWN[name], f"{name}: seed 12345 now gives another game ({digest})"
    workers = os.cpu_count() or 1
    part = max(1, seeds // workers)
    with ProcessPoolExecutor(workers) as pool:
        for name in KNOWN:
            totals = sum(pool.map(run, [(library, name, i * part, part) for i in range(workers)]), Counter())
            averages = {
                f"{k[0]} {k[1]}": round(n / totals[(*k, "runs")]) for k, n in sorted(totals.items()) if len(k) == 2
            }
            print(f"{name}: {part * workers} shuffles, moved on average {averages}")


if __name__ == "__main__":
    main()
