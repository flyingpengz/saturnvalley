"""Hard mode and New Game Plus in EarthBound and native Redux.

    python tests/check_new_game_plus.py

Linux only, because every run gets its own XDG_DATA_HOME. Runs without a window and
needs the isolated build, EB_PACK, REDUX_PACK and SV_PLAYTEST_SAVES. It starts New
Game Plus each way from the last playtest save, plays to Ness's bedroom, saves with
Dad and loads that again, checks that the finished save keeps every byte, and that the
credits mark a save as finished.
"""

import os
import re
import struct
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_redux_dialogue import EXE, LOAD, ROOT, playtest_saves

GAMES = ("earthbound", "redux")
SLOT, BLOCK = 2560, 1280
CHARACTERS, FLAGS, STORAGE = 505, 1075, 32 + 86
STORE = CHARACTERS + 5 * 95 + 6  # game/difficulty.c PLUS_STORE
LEVELS, ITEMS = 1, 2
KEEP = {LEVELS | ITEMS: 0, LEVELS: 1, ITEMS: 2}  # rows of the menu
MENU = ["until in:SELECTION_MENU 2000 START|-", "wait 15", "press A", "wait 60", "text", "state menu"]
PLUS = [*MENU, "press DOWN", "wait 5", "press A", "wait 30"]
ENEMIES = [55, 159, 37, 161, 34, 190]  # Coil Snake, Spiteful Crow, Titanic Ant, Pokey (an ally), Giygas, Diamond Dog
DAD = ["flag 199 1", "flag 200 1", "flag 73 0", "teleport 664 384 0", "20 UP", "press L", "wait 36"]
DAD += ["until in:SELECTION_MENU 2000 advance", "wait 15", "press A"]
DAD += ["until in:SELECTION_MENU 900 advance", "wait 15", "press A", "wait 1000", "until in:SELECTION_MENU 900 advance"]


def cavern():
    return (playtest_saves() / "earthbsave36-CavePast" / "earthbound.srm").read_bytes()


def sign(data, slot):
    for at in (slot * SLOT, slot * SLOT + BLOCK):
        block = data[at + 32 : at + BLOCK]
        xor = 0
        for (word,) in struct.iter_unpack("<H", block):
            xor ^= word
        struct.pack_into("<HH", data, at + 28, sum(block) & 0xFFFF, xor)


def finished(data, slots=1):
    """Giygas is beaten (flag 73), in the first `slots` files."""
    out = bytearray(data)
    for slot in range(slots):
        out[slot * SLOT : (slot + 1) * SLOT] = data[:SLOT]
        for at in (slot * SLOT, slot * SLOT + BLOCK):
            out[at + FLAGS + 72 // 8] |= 1 << 72 % 8
        sign(out, slot)
    return bytes(out)


def play(game, save, lines):
    """Returns the log and the save file afterwards."""
    with tempfile.TemporaryDirectory(prefix="plus-") as folder:
        env = {**os.environ, "XDG_DATA_HOME": folder}
        info = subprocess.check_output([EXE, "--game", game, "--profile-info"], cwd=folder, env=env, text=True)  # noqa: S603
        path = Path(folder, dict(line.split("=", 1) for line in info.splitlines())["save"])
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(save)
        Path(folder, "t.play").write_text("\n".join([*lines, "state end", "end", ""]), encoding="ascii")
        pack = os.environ["REDUX_PACK" if game == "redux" else "EB_PACK"]
        args = [EXE, "--game", game, "--headless", "--no-mods", "--pack", pack, "--input", "t.play"]
        proc = subprocess.run(args, cwd=folder, env=env, capture_output=True, timeout=300)  # noqa: S603
        log = (proc.stdout + proc.stderr).decode("utf-8", "replace")
        assert proc.returncode == 0 and "STATE end" in log and not re.search(r"^ERR |TIMEOUT", log, re.M), log[-3000:]
        return log, path.read_bytes()


def enemies(log):
    found = re.findall(r"^ENEMY (\d+) (.*) plus=(\d+)", log, re.M)
    return [
        (int(i), {k: int(v) for k, v in (pair.split("=") for pair in stats.split())}, int(plus))
        for i, stats, plus in found
    ]


def show_enemies():
    return [f"enemy {i}" for i in ENEMIES]


def characters(data, slot):
    at = slot * SLOT + CHARACTERS
    return [data[at + i * 95 : at + i * 95 + 95] for i in range(4)]


def check_plus(job):
    game, kept = job
    old = finished(cavern())
    lines = [*PLUS, *["press DOWN"] * KEEP[kept], "wait 5", "press A", "wait 30", "press A"]
    lines += ["until idle 9000 advance", "state bedroom", *show_enemies(), "goods", *DAD]
    log, data = play(game, old, lines)
    where = f"{game}, kept {kept}"
    assert "[New Game Plus]" in log, where
    assert data[:SLOT] == old[:SLOT], f"{where}: the finished save changed"
    assert data[2 * SLOT : 3 * SLOT] == old[2 * SLOT : 3 * SLOT], f"{where}: the third file changed"
    store = data[SLOT + STORE : SLOT + STORE + 4]
    assert store[0] == ord("N") and store[1] == 1 and store[3] == kept, (where, store)
    before, after = characters(old, 0), characters(data, 1)
    for was, now in zip(before, after, strict=True):
        assert was[:5] == now[:5], f"{where}: names"
        if kept & LEVELS:
            assert (was[5:14], was[28:35]) == (now[5:14], now[28:35]), f"{where}: level, EXP, HP, PP and stats"
        if kept & ITEMS:
            worn = [now[35 + slot - 1] for slot in now[49:53] if slot]
            assert worn == [was[35 + slot - 1] for slot in was[49:53] if slot], f"{where}: gear"
        else:
            assert not any(now[49:53]), f"{where}: gear stayed on"
        if kept == LEVELS | ITEMS:
            assert was[21:28] == now[21:28], f"{where}: stats with gear"
    if not kept & LEVELS:
        assert [now[5] for now in after] == [1, 1, 1, 15], where
    storage = data[SLOT + STORAGE : SLOT + STORAGE + 36]
    assert any(storage) == bool(kept & ITEMS) and not any(storage[32:]), where
    stats = enemies(log)
    assert len(stats) == len(ENEMIES) and all(plus == 1 for *_, plus in stats), where

    # Load it again: it is marked with a plus sign, and its enemies are as tough
    log, again = play(
        game,
        data,
        [
            *LOAD[:1],
            "wait 15",
            "press DOWN",
            "wait 5",
            "press A",
            "wait 60",
            "text",
            "press A",
            "wait 120",
            "until idle 1000",
            *show_enemies(),
        ],
    )
    assert re.search(r"2: Ness\+", log) and enemies(log) == stats, (where, log[-1500:])
    assert again == data, f"{where}: loading wrote to the save"
    return kept, {i: s for i, s, _ in stats}


def check_menu(game):
    """Files that aren't finished don't offer it. Without an empty file nothing happens."""
    save = cavern()
    log, data = play(game, save, MENU)
    assert "New Game Plus" not in log and data == save, game
    full = finished(save, 3)
    log, data = play(game, full, [*PLUS, "press A", "wait 30", "text", "press A", "wait 30", "state back", "text"])
    assert "There is no empty file." in log and data == full, game
    assert "[New Game Plus]" in log.split("STATE back")[1], game


def check_hard(game):
    fight = ["flag 11 0", "heal", "teleport 864 8480 4", "wait 30", "egroup 369", "until battle 90 LEFT", "wait 20"]
    fight += ["until input 1500", "state fight", "setting gameplay.hard_mode 0", "wait 5", *show_enemies()]
    fight += ["ehp 0 1", "ehp 1 1", "ehp 2 1", "until idle 9000 A*|-", "wait 5", *show_enemies()]
    steps = [*LOAD, *show_enemies(), "setting gameplay.hard_mode 1", "wait 2", *show_enemies(), *fight]
    log, _ = play(game, (playtest_saves() / "earthbsave32-LumineHall" / "earthbound.srm").read_bytes(), steps)
    count = len(ENEMIES)
    stats = [s for _, s, _ in enemies(log)]
    normal, hard, during, after = (stats[i * count : (i + 1) * count] for i in range(4))
    assert normal == after and hard == during, f"{game}: hard mode changes with the next battle"
    for enemy, was, now in zip(ENEMIES, normal, hard, strict=True):
        if enemy in (161, 34):
            assert was == now, f"{game}: {enemy} should not change"
            continue
        assert now["hp"] == -(-was["hp"] * 140 // 100) and now["offense"] == -(-was["offense"] * 120 // 100), (
            game,
            enemy,
        )
        assert now["money"] == (was["money"] + 1) // 2 and now["exp"] == was["exp"], (game, enemy)
    return normal


def check_credits(game):
    """The credits mark the last save, which was made before Giygas fell."""
    script = (ROOT / "playtest/scripts/redux-ending.play").read_text(encoding="utf-8").splitlines()
    steps = script[: script.index("state post") + 1]
    save = cavern()
    log, data = play(game, save, [*LOAD, *(s for s in steps if s and not s.startswith("#"))])
    for at in (0, BLOCK):
        store = data[at + STORE : at + STORE + 4]
        assert store == bytes([ord("N"), 0, 0, 0x80]), (game, store)
    plain = bytearray(data)
    for at in (0, BLOCK):
        plain[at + STORE : at + STORE + 4] = bytes(4)
    sign(plain, 0)
    assert plain[:SLOT] == save[:SLOT], f"{game}: the credits changed more than the mark"
    log, _ = play(game, data, MENU)
    assert "[New Game Plus]" in log, game


def main():
    with ThreadPoolExecutor() as pool:
        plus = {game: pool.map(check_plus, [(game, kept) for kept in KEEP]) for game in GAMES}
        others = [pool.submit(check, game) for check in (check_menu, check_credits) for game in GAMES]
        hard = {game: pool.submit(check_hard, game) for game in GAMES}
        for game in GAMES:
            normal = dict(zip(ENEMIES, hard[game].result(), strict=True))
            ways = dict(plus[game])
            for way in ways.values():
                assert way[34] == normal[34] and way[161]["hp"] == normal[161]["hp"], game
            for enemy in (55, 159, 37):
                hp = [normal[enemy]["hp"], *(ways[kept][enemy]["hp"] for kept in (ITEMS, LEVELS, LEVELS | ITEMS))]
                assert hp == sorted(set(hp)), (game, enemy, hp)
        for other in others:
            other.result()
    print("New Game Plus and hard mode passed")


if __name__ == "__main__":
    main()
