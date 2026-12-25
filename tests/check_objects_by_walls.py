"""Objects beside buildings must look the same however the player reaches them.

    python tests/check_objects_by_walls.py

An object looks up whether scenery covers it once, when it spawns. In wide views
that happens past the loaded collision tiles, so walking around Onett drew half of
the hotel's trash can behind the wall and Frankystein in front of its tree. This
walks up to them and compares each with how it looks after arriving on the spot.

Needs EB_BIN and EB_PACK as in check_smooth_camera.py, and SV_PLAYTEST_SAVES.
"""

import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

from check_redux_dialogue import LOAD, playtest_saves
from check_smooth_camera import EXE
from PIL import Image

SIZES = ("256x224", "320x240", "384x240", "400x224", "432x240", "496x224")
CAN = (2208, 1408)
FRANKYSTEIN = (1656, 1608)
# Name, the object, where the walk starts, and the walk.
WALKS = (
    ("can_from_right", CAN, (2560, 1520), ["300 LEFT", "60 UP"]),
    ("can_from_left", CAN, (1900, 1520), ["180 RIGHT", "60 UP"]),
    ("frankystein", FRANKYSTEIN, (1896, 1600), ["100 LEFT"]),
)


def run(folder, viewport, name, steps):
    script = folder / f"{name}.play"
    script.write_text("\n".join([*LOAD, "flag 11 1", "flag 803 1", *steps, "end", ""]), encoding="ascii")
    args = [str(EXE), "--headless", "--game", "earthbound", "--no-mods", "--viewport", viewport]
    args += ["--save", "scratch.srm", "--input", str(script)]
    if os.environ.get("EB_PACK"):
        args += ["--pack", os.environ["EB_PACK"]]
    result = subprocess.run(args, cwd=folder, capture_output=True, text=True, timeout=60)  # noqa: S603
    trace = result.stdout + result.stderr
    assert result.returncode == 0 and not re.search(r"ERR |TIMEOUT|FATAL", trace), trace[-2000:]
    return trace


def crop(path, viewport, leader, target):
    width, height = map(int, viewport.split("x"))
    x = target[0] - leader[0] + width // 2
    y = target[1] - leader[1] + height // 2
    box = (x - 16, y - 24, x + 16, y + 12)
    assert box[0] >= 0 and box[1] >= 0 and box[2] <= width and box[3] <= height, (viewport, leader, "object off screen")
    with Image.open(path) as image:
        return image.convert("RGB").crop(box).tobytes()


def check(folder, viewport):
    folder.mkdir()
    shutil.copyfile(playtest_saves() / "earthbsave02-Sharks/earthbound.srm", folder / "scratch.srm")
    for name, target, (x, y), walk in WALKS:
        steps = [f"teleport {x} {y} 4", "wait 20", *walk, "state end", f"shot {name}.png"]
        trace = run(folder, viewport, name, steps)
        leader = tuple(map(int, re.search(r"STATE end .*pos=\((\d+),(\d+)\)", trace).groups()))
        fresh = [f"teleport {leader[0]} {leader[1]} 4", "wait 20", "shot fresh.png"]
        run(folder, viewport, "fresh", fresh)
        walked = crop(folder / f"{name}.png", viewport, leader, target)
        assert walked == crop(folder / "fresh.png", viewport, leader, target), (viewport, name, "drawn differently")
    print(viewport, "objects by walls passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        for size in SIZES:
            check(Path(tmp) / size, size)
