"""Compare Redux's title screens and town maps with their PNGs, and name a party.

    python tests/check_redux_screens.py UPSTREAM_PROJECT_FOLDER

Needs REDUX_PACK (RDX2 revision 16 or later), SV_PLAYTEST_SAVES and the
isolated build, like check_redux_dialogue.py. The scripts never save, so they
run side by side on one scratch copy of save 36.
"""

import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves  # noqa: E402

SAVE = "earthbsave36-CavePast"
TOWNS = {  # a place in each town, as its sector's town map
    "Onett": (7552, 1088),
    "Twoson": (7808, 7232),
    "Threed": (6016, 9152),
    "Fourside": (3712, 5056),
    "Scaraba": (1152, 5056),
    "Summers": (4736, 3136),
}
# The town map icons and the player's face cover at most this many pixels.
ICON_PIXELS = 2200
# The letters are sprites over the finished title picture.
LETTER_PIXELS = 4500

INTRO = [
    "wait 1850",
    "shot gas.png",
    "until in:TITLE_SCREEN 600",
    "wait 350",
    "shot letters.png",
    # A press during the letters shows the finished title without a dark frame.
    "2 A",
    "shot snap0.png",
    *[line for i in range(1, 9) for line in ("wait 1", f"shot snap{i}.png")],
    "wait 80",
    "shot title.png",
    "press A",
    "until in:SELECTION_MENU 300",
    "state menu",
]
REVEAL = [
    "until in:TITLE_SCREEN 3000",
    "wait 750",
    "shot reveal.png",
    "until out:TITLE_SCREEN 1500",
    "state attract",
]
MAPS = ["flag 11 0", "give 202 1"]
for _name, (_x, _y) in TOWNS.items():
    MAPS += [f"teleport {_x} {_y} 0", "wait 30", "until idle 300", "press SELECT", "until in:TOWN_MAP 60", "wait 90"]
    MAPS += [f"shot {_name}.png", "press B", "until idle 300"]
MAPS.append("state maps")
# Status, then the page of Ness's attacks: they are called PK.
MAPS += ["press X", "wait 20", "press DOWN", "wait 10", "press RIGHT", "wait 10"]
MAPS += ["press A", "wait 40", "press A", "wait 30", "press A", "wait 30", "text"]


# The naming keyboard: Select switches the letters, row 3 has the accents,
# and Don't Care cycles through Redux's names. File 2 is empty.
NEXT = ["press START", "until in:TEXT_INPUT 3000 A|-", "wait 20", "press DOWN 6"]
NAMING = ["until in:SELECTION_MENU 3000 START|-", "wait 20", "press DOWN", "wait 10"]
NAMING += ["press A", "wait 40"] * 4
NAMING += ["until in:TEXT_INPUT 3000 A|-", "wait 20", "state upper", "press SELECT", "wait 10", "state lower"]
NAMING += ["press DOWN 3", "press A", "wait 10", "press RIGHT 6", "press A", "wait 10"]
NAMING += ["press DOWN", "press A", "wait 10", "shot keyboard.png"]
for _presses in (2, 7, 4, 2, 7, 3):
    NAMING += NEXT + ["press A", "wait 60"] * _presses
NAMING += ["press START"]
NAMING += ["wait 300", "state named"]


def run(folder, name, steps):
    script = folder / f"{name}.play"
    script.write_text("\n".join(steps) + "\n", encoding="ascii")
    proc = subprocess.run(  # noqa: S603
        [EXE, "--game", "redux", "--headless", "--no-mods", "--pack", PACK, "--input", script],
        cwd=folder,
        capture_output=True,
        text=True,
        timeout=90,
    )
    trace = proc.stdout + proc.stderr
    if proc.returncode or "ERR" in trace or "TIMEOUT" in trace:
        raise AssertionError(f"{name}: exit {proc.returncode}\n{trace[-1500:]}")
    return trace


def picture(path):
    """The middle 256x224 pixels, five bits per color channel."""
    image = Image.open(path).convert("RGB")
    left = (image.width - 256) // 2 if image.height == 224 else 0
    return image.crop((left, 0, left + 256, 224)).point(lambda v: v & 0xF8).tobytes()


def differing(a, b):
    a, b = picture(a), picture(b)
    return sum(a[i : i + 3] != b[i : i + 3] for i in range(0, len(a), 3))


def check(folder, project):
    with ThreadPoolExecutor(4) as pool:
        jobs = [
            pool.submit(run, folder, "intro", INTRO),
            pool.submit(run, folder, "reveal", REVEAL),
            pool.submit(run, folder, "maps", [*LOAD, *MAPS]),
            pool.submit(run, folder, "naming", NAMING),
        ]
        intro, reveal, maps, naming = (job.result() for job in jobs)

    # The gas station blinks between palettes, one PNG for each.
    gas = min(differing(folder / "gas.png", project / f"Logos/GasStation{i}.png") for i in (1, 2, 3))
    assert gas == 0, f"gas station: {gas} pixels differ"
    background = project / "TitleScreen/Background/Reference.png"
    for shot in ("title", "reveal"):
        count = differing(folder / f"{shot}.png", background)
        assert count <= LETTER_PIXELS, f"{shot}: {count} pixels differ from the title picture"
    letters = picture(folder / "letters.png")
    assert any(letters), "no letters during the reveal"
    for i in range(9):
        shot = picture(folder / f"snap{i}.png")
        assert any(shot), f"dark frame {i} after the press"
    count = differing(folder / "snap8.png", background)
    assert count <= LETTER_PIXELS, f"title after the press: {count} pixels differ"
    assert "STATE menu" in intro and "SELECTION_MENU" in intro.split("STATE menu", 1)[1]
    assert "TITLE_SCREEN" not in reveal.split("STATE attract", 1)[1].splitlines()[0]
    print("gas station, title screen and its reveal match")

    assert "STATE maps" in maps
    for name in TOWNS:
        count = differing(folder / f"{name}.png", project / f"TownMaps/{name}.png")
        assert 0 < count <= ICON_PIXELS, f"{name}: {count} pixels differ"
    print(f"{len(TOWNS)} town maps match outside their icons")

    page = maps.split("STATE maps", 1)[1]
    assert re.search(r"^WIN .*\| PK Rockin ", page, re.M) and re.search(r"^WIN .*\| PK Flash ", page, re.M)
    assert "PSI Rockin" not in maps and "PSI Flash" not in maps
    print("Ness's attacks are called PK")

    upper, rest = naming.split("STATE lower", 1)[0].split("STATE upper", 1)
    assert "ABCDEFGHI" in upper and "abcdefghi" in rest, "Select did not switch the letters"
    assert upper.index("STUVWXYZ") < upper.index("0123456789"), "the digits are not below the accents"
    named = re.findall(r"^TEXT w(?:29|3[0-5])\| (.*)$", naming.split("STATE lower", 1)[1], re.M)
    # Three characters typed in one name.
    assert named == ["??6", "Nancy", "Rob", "George", "Ponky", "Favorite food:", "Salmon", "Coolest thing:", "Love"], (
        named
    )
    print("the naming keyboard and Don't Care names match")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    info = subprocess.check_output([EXE, "--game", "redux", "--profile-info"], text=True)  # noqa: S603
    save = Path(dict(line.split("=", 1) for line in info.splitlines())["save"])
    if "SaturnValleyQA" not in str(save):
        sys.exit("refusing to touch a save outside the isolated build")
    original = save.read_bytes() if save.exists() else None
    try:
        save.parent.mkdir(parents=True, exist_ok=True)
        save.write_bytes((playtest_saves() / SAVE / "earthbound.srm").read_bytes())
        with tempfile.TemporaryDirectory(dir=EXE.parent, prefix="screens-") as tmp:
            check(Path(tmp), Path(sys.argv[1]))
    finally:
        if original is None:
            save.unlink(missing_ok=True)
        else:
            save.write_bytes(original)
    print("Redux screens passed")


if __name__ == "__main__":
    main()
