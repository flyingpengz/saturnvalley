"""Fight the enemy groups and find each enemy's Redux art on screen.

    python tests/check_redux_battle_art.py UPSTREAM_PROJECT_FOLDER

Needs REDUX_PACK (RDX2 revision 14 or later), SV_PLAYTEST_SAVES and the
isolated build, like check_redux_dialogue.py. Save 1 meets a street enemy whose
battle group is swapped, and the screenshot of the first battle menu must
contain the enemy's PNG from the Project folder, pixel for pixel. The scripts
never save, so they can run side by side on one scratch copy of the save.
"""

import re
import subprocess
import sys
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import yaml
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves  # noqa: E402

ROUNDS = 5
MENU_TOP = 144  # the HP/PP boxes start here and cover some sprites


def load_yaml(path):
    return yaml.safe_load(path.read_text(encoding="utf-8").expandtabs())


def fight(folder, group):
    script = folder / f"group{group}.play"
    steps = [
        "flag 11 0",
        "heal",
        f"egroup {group}",
        "teleport 5128 216 0",
        "wait 20",
        "until battle 600 LEFT",
        "wait 20",
        "until input 1500",
        "state fight",
        f"shot group{group}.png",
        "wait 20",
        f"shot ness{group}.png",  # he has risen behind his box
    ]
    # A few groups surround the party or change its position. Another seed
    # brings a street enemy when the first one brings none.
    trace = ""
    for seed in ("123 456", "77 1200", "9 31"):
        script.write_text("\n".join([*LOAD, f"rng {seed}", *steps]) + "\n", encoding="ascii")
        proc = subprocess.run(  # noqa: S603
            [EXE, "--game", "redux", "--headless", "--no-mods", "--pack", PACK, "--input", script],
            cwd=folder,
            capture_output=True,
            text=True,
            timeout=60,
        )
        trace = proc.stdout + proc.stderr
        if not proc.returncode and not re.search(r"ERR |TIMEOUT|WARNING|FATAL", trace):
            break
    script.with_suffix(".log").write_text(trace, encoding="utf-8")
    return trace


def find_sprite(shot, png):
    """Best share of the sprite's visible pixels that match, over nearby positions."""
    screen = Image.open(shot).convert("RGB").load()
    art = Image.open(png)
    palette = art.getpalette()
    pixels = [
        (x, y, tuple(c >> 3 for c in palette[3 * art.getpixel((x, y)) :][:3]))
        for y in range(art.height)
        for x in range(art.width)
        if art.getpixel((x, y))
    ]
    # Rare colors first: most wrong positions fail within a few pixels.
    counts = Counter(c for _, _, c in pixels)
    probes = sorted(pixels, key=lambda p: (counts[p[2]], p[1]))[:200:5]

    def share(points, left, top):
        hits = total = 0
        for x, y, c in points:
            x, y = x + left, y + top
            if y < MENU_TOP and not (y < 56 and 80 <= x < 248):  # the battle menu
                total += 1
                hits += 0 <= x < 400 and y >= 0 and tuple(v >> 3 for v in screen[x, y]) == c
                if total >= 6 and hits * 2 < total:
                    return 0.0, total
        return hits / max(total, 1), total

    best = 0.0
    for left in range(200 - art.width // 2 - 64, 200 - art.width // 2 + 65):
        for top in range(MENU_TOP - art.height - 24, MENU_TOP - art.height + 41):
            if share(probes, left, top)[0] < 0.8:
                continue
            found, visible = share(pixels, left, top)
            if visible >= len(pixels) // 2:
                best = max(best, found)
    return best


def ness_stands(shot, png):
    """Ness, alone in the party, stands behind his HP/PP box on his turn."""
    screen = Image.open(shot).convert("RGB")
    art = Image.open(png)
    palette = art.getpalette()
    for y in range(16):  # the box hides the feet
        for x in range(16):
            index = art.getpixel((x, 24 + y))
            if index and tuple(c >> 3 for c in palette[3 * index :][:3]) != tuple(
                c >> 3 for c in screen.getpixel((197 + x, 136 + y))
            ):
                return False
    return True


def main():
    project = Path(sys.argv[1])
    enemies = load_yaml(project / "enemy_configuration_table.yml")
    groups = {
        group: [entry["Enemy"] for entry in row["Enemies"]]
        for group, row in load_yaml(project / "enemy_groups.yml").items()
    }
    arts = project / "BattleSprites"
    drawn = {e for e in enemies if (arts / f"{e:03d}.png").exists()}
    # Who joins the first fight is random. Groups with fewer kinds come first.
    listed = {e: sorted((g for g in groups if e in groups[g]), key=lambda g: len(set(groups[g]))) for e in drawn}

    folder = Path(tempfile.mkdtemp(dir=EXE.parent, prefix="battle-art-"))
    info = subprocess.check_output([EXE, "--game", "redux", "--profile-info"], cwd=folder, text=True)  # noqa: S603
    save = Path(dict(line.split("=", 1) for line in info.splitlines())["save"])
    if "SaturnValleyQA" not in str(save):
        sys.exit("not the isolated QA profile")
    before = save.read_bytes() if save.exists() else None

    hidden = []

    def check(group):
        found = re.search(r"^ENEMIES (.*)", fight(folder, group), re.M)
        if not found:
            return [(group, None, "no battle", 0)]
        names = {name.replace("_", " ") for name in re.findall(r"\[\d+\] (.*?) hp=", found[1])}
        # Four kinds of enemies take the fourth palette, so the colors differ there.
        # Group 422 opens a debug menu, and Ness is a robot against Giygas (475).
        if (
            len(set(groups[group])) < 4
            and group not in (422, 475)
            and not ness_stands(folder / f"ness{group}.png", project / "SpriteGroups/001.png")
        ):
            hidden.append(group)
        members = [e for e in dict.fromkeys(groups[group]) if enemies[e]["Name"].replace("`", " ") in names]
        shot = folder / f"group{group}.png"
        return [
            (group, e, enemies[e]["Name"], find_sprite(shot, arts / f"{e:03d}.png")) for e in members if e in drawn
        ] or [(group, None, f"unexpected {names}", 0)]

    try:
        save.write_bytes((playtest_saves() / "earthbsave01-Start/earthbound.srm").read_bytes())
        with ThreadPoolExecutor(6) as pool:
            results, fought = [], set()
            for turn in range(ROUNDS):
                missing = drawn - {row[1] for row in results}
                cases = sorted({listed[e][turn] for e in missing if turn < len(listed[e])} - fought)
                fought.update(cases)
                results += [row for rows in pool.map(check, cases) for row in rows]
    finally:
        if before is None:
            save.unlink(missing_ok=True)
        else:
            save.write_bytes(before)
    results = [row for row in results if row[1] is not None]
    bad = [row for row in results if row[3] < 1]
    for group, enemy, name, share in bad:
        print(f"group {group}: enemy {enemy} {name}, {share:.1%} of the art found")
    seen = {enemy for _, enemy, _, share in results if share == 1}
    print(f"{len(seen)} of {len(drawn)} enemies with art fought and matched ({folder})")
    unmet = sorted(drawn - {enemy for _, enemy, _, _ in results})
    print(f"Ness stood behind his HP/PP box in all but {len(hidden)} of {len(fought)} fights {sorted(hidden)}")
    print("not met:", ", ".join(f"{e} {enemies[e]['Name']}{'' if listed[e] else ' (no group)'}" for e in unmet))
    if bad or hidden:
        sys.exit(1)


if __name__ == "__main__":
    main()
