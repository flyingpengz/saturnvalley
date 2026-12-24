"""Play randomizer adventures: open presents, visit shops, meet enemies everywhere.

    python tests/check_randomizer_play.py

Linux only, because every run gets its own XDG_DATA_HOME. Runs without a window and
needs the isolated build, EB_PACK, REDUX_PACK, SV_PLAYTEST_SAVES and a C compiler.
The shuffle itself is tested by check_randomizer.py. This checks that the game uses it
and that an adventure's saves stay in its own folder.
"""

import ctypes
import os
import re
import shutil
import subprocess
import tempfile
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_randomizer import (
    CHAOS,
    ENEMIES,
    FAIR,
    ITEMS,
    LIGHT,
    NPCS,
    PLACE_PTRS,
    SPRITES,
    STORES,
    Game,
    build,
    options,
    word,
)
from check_redux_dialogue import EXE, LOAD, playtest_saves
from PIL import Image

from ebtools.redux_preview import pack_assets

ALL_FOUR = "earthbsave32-LumineHall"
PRESENTS = [  # save, its flag, where to stand, npc
    ("earthbsave01-Start", 805, "7464 754", 1412),
    ("earthbsave02-Sharks", 800, "1904 434", 1407),
]
SHOPS = {1: 9, 2: 8}  # the clerks at both counters of Onett's drugstore
PARTS = 6


def packs(game):
    return os.environ["REDUX_PACK" if game == "redux" else "EB_PACK"]


def play(game, code, save, lines):
    """Run lines in an adventure started from a playtest save. Returns the log."""
    work = Path(tempfile.mkdtemp(prefix="adventure-"))
    env = {**os.environ, "XDG_DATA_HOME": str(work)}
    args = [str(EXE), "--random", code]
    info = subprocess.check_output([*args, "--profile-info"], env=env, text=True)  # noqa: S603
    paths = dict(line.split("=", 1) for line in info.splitlines())
    assert f"/random/{code}/" in paths["save"] and f"/random/{code}/" in paths["states"], info
    assert "random" not in paths["settings"] + paths["mods"], info
    shutil.copy(playtest_saves() / save / "earthbound.srm", paths["save"])
    (work / "t.play").write_text("\n".join([*LOAD, "wait 30", *lines, "state end", "end", ""]), encoding="ascii")
    args += ["--headless", "--no-mods", "--pack", packs(game), "--input", "t.play"]
    proc = subprocess.run(args, cwd=work, env=env, capture_output=True, timeout=300)  # noqa: S603
    log = (proc.stdout + proc.stderr).decode("utf-8", "replace")
    told = (Path(paths["save"]).parent / "spoilers.txt").read_text(encoding="ascii")
    assert code in told and told.count("\n") > 15 and "?" not in told, told[:300]
    assert proc.returncode == 0 and "STATE end" in log, f"{game} {code} {save}: exit {proc.returncode}\n{log[-2000:]}"
    shutil.rmtree(work)
    return log


def item_name(tables, item):
    name = tables[ITEMS][item * 39 : item * 39 + 25].split(b"\0")[0]
    return "".join(chr(c - 0x30) for c in name if c >= 0x50).replace("`", "_")  # as the log has it


def check_present(game, code, tables, case):
    save, flag, where, npc = case
    gift = word(tables[NPCS], npc * 17 + 13)
    lines = [f"flag {flag} 0", f"teleport {where} 0", "wait 30", "press L", "until idle 900 advance"]
    log = play(game, code, save, lines)
    said = " ".join(re.findall(r"^TEXT w1\| ?(.*)", log, re.M))
    want = f"{gift - 256}" if gift >= 256 else item_name(tables, gift)
    assert want in said, f"{game} {code} present {npc}: want {want}, got {said}"


def check_shop(game, code, tables, shop):
    script = int.from_bytes(tables[NPCS][SHOPS[shop] * 17 + 9 :][:4], "little")
    log = play(game, code, "earthbsave02-Sharks", [f"say {script:X}", *["press A", "wait 40"] * 5, "text"])
    stock = [item_name(tables, i) for i in tables[STORES][shop * 7 : shop * 7 + 7] if i]
    missing = [name for name in stock if name not in log]
    assert stock and not missing, f"{game} {code} shop {shop}: no {missing}\n{log[-1500:]}"


def check_looks(game, code, plain):
    """The four look like other people on the map, and so do the ones they meet."""
    pictures = []
    for number, each in enumerate((plain, code)):
        shot = Path(tempfile.mkdtemp(prefix="looks-")) / f"{number}.png"
        play(game, each, ALL_FOUR, ["flag 11 1", "teleport 2700 3600 4", "wait 10", "40 RIGHT", f"shot {shot}"])
        pictures.append(Image.open(shot).convert("RGB").tobytes())
        shutil.rmtree(shot.parent)
    changed = sum(a != b for a, b in zip(*pictures, strict=True))
    assert 100 < changed < len(pictures[0]) / 10, f"{game} {code}: {changed} bytes of the picture changed"


def check_enemies(game, code, rules, tables, part):
    """Walk about in every sixth area with enemies in it. Returns what lives there."""
    enemy_map = bytes(pack_assets(Path(packs(game)).read_bytes())["data/map_enemy_placement.bin"])
    areas = defaultdict(list)
    for i in range(len(enemy_map) // 2):
        areas[word(enemy_map, i * 2)].append(i)
    areas.pop(0)
    middle = [spots[len(spots) // 2] for _, spots in sorted(areas.items())][part::PARTS]
    lines = ["flag 11 0"]
    for i in middle:
        x, y = i % 128, i // 128
        lines += ["heal", f"teleport {x * 64 + 32} {y * 64 + 32} 4", "wait 5", f"note PLACE {i}"]
        lines += ["30 RIGHT", "30 LEFT", "30 DOWN", "30 UP", "ents", *(f"ehp {n} 1" for n in range(3))]
        lines += ["until idle 4000 A*|-"]
    log = play(game, code, ALL_FOUR, lines)
    placed = dict(rules.placed(tables))
    here, met, stuck = set(), 0, False
    for line in log.splitlines():
        if line.startswith("ERR teleport"):
            stuck = True  # still busy at the place before
        elif place := re.match(r"> PLACE (\d+)", line):
            at = int(place[1])
            around = {at + dx + 128 * dy for dx in range(-6, 7) for dy in range(-6, 7)}
            here, arrived, stuck = set(), not stuck, False
            for i in around:
                if 0 <= i < len(enemy_map) // 2 and (area := word(enemy_map, i * 2)):
                    here |= groups_of(tables, placed, area)
        elif (ent := re.match(r"ENT \d+ .*npc=(\d+)", line)) and arrived and 32768 <= int(ent[1]) < 65535:
            group = int(ent[1]) - 32768
            assert group in here | {481}, f"{game} {code}: group {group} near {at}, expected one of {sorted(here)}"
            met += 1
    return met


def groups_of(tables, placed, area):
    """The groups an area picks from. The next area's own come right after its header."""
    at = word(tables[PLACE_PTRS], area * 4) + (tables[PLACE_PTRS][area * 4 + 2] << 16) - 0xD0BBAC + 5
    out = set()
    while at in placed:
        out.add(placed[at])
        at += 3
    return out


def main():
    library = build()
    jobs, met = [], defaultdict(int)
    with ThreadPoolExecutor(os.cpu_count() or 1) as pool:
        for game in ("earthbound", "redux"):
            rules = Game(library, game)
            text = ctypes.create_string_buffer(15)
            looks = options(77, rules.redux, party=FAIR, people=FAIR)
            rules.lib.randomizer_code(ctypes.byref(looks), text)
            dressed = text.value.decode()
            rules.lib.randomizer_code(ctypes.byref(options(77, rules.redux)), text)
            jobs.append(pool.submit(check_looks, game, dressed, text.value.decode()))
            for style in (LIGHT, FAIR, CHAOS):
                chosen = options(261223, rules.redux, style)
                rules.lib.randomizer_code(ctypes.byref(chosen), text)
                code, tables = text.value.decode(), rules.shuffle(chosen)
                assert tables[ENEMIES] != rules.old[ENEMIES] and len(tables[SPRITES]) > len(rules.old[SPRITES])
                jobs += [pool.submit(check_present, game, code, tables, case) for case in PRESENTS]
                jobs += [pool.submit(check_shop, game, code, tables, shop) for shop in SHOPS]
                for part in range(PARTS):
                    job = pool.submit(check_enemies, game, code, rules, tables, part)
                    met[job] = code
                    jobs.append(job)
        totals = defaultdict(int)
        for job in jobs:
            result = job.result()
            if job in met:
                totals[met[job]] += result
    assert all(n > 300 for n in totals.values()), totals
    print(f"presents, shops and {dict(totals)} enemies are where the code says")


if __name__ == "__main__":
    main()
