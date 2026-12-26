"""The edges of the wide view: scenery, not a flat strip, where an area of the map ends.

    python tests/check_edge_scenery.py [SHOT_DIR]

Needs the same isolated build, REDUX_PACK, EB_PACK and SV_PLAYTEST_SAVES as
check_cheats.py. Stands at places where the wide view reaches past the end of an
area and looks at the outer columns of the picture.
"""

import shutil
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import FIELD, run, scratch_save
from PIL import Image

# name: x, y, the side that was flat
PLACES = {
    "valley-cave": (4236, 2285, 0),
    "valley-east": (6056, 1456, 1),
    "onett-woods": (896, 960, 0),
    "threed-cave": (160, 5440, 0),
    "saturn-valley": (160, 7700, 0),
    "winters": (160, 2700, 0),
    "fourside": (3936, 4000, 1),
    "summers": (7520, 2800, 1),
    "desert-tunnel": (420, 10050, 0),
    "scaraba": (1180, 5300, 0),
}
VIEWS = ["400x224", "496x240"]


def check(folder, game, view):
    steps = [f"viewport {view}", *FIELD, "flag 11 1", "setting cheats.walk_through_walls 1"]
    for name, (x, y, _) in PLACES.items():
        steps += [f"teleport {x} {y} 4", "wait 60", f"shot {name}.png"]
    run(folder, game, view, steps)
    bad = []
    for name, (_, _, side) in PLACES.items():
        image = Image.open(folder / f"{game}-{view}" / f"{name}.png").convert("RGB")
        left = image.width - 32 if side else 0
        if len(image.crop((left, 0, left + 32, image.height)).getcolors(10000)) == 1:
            bad.append(f"{name}: a flat strip at the {'right' if side else 'left'}")
    return f"{game} {view}", bad


def main():
    folder = Path(tempfile.mkdtemp(prefix="edge-scenery-"))
    jobs = [(game, view) for game in ("redux", "earthbound") for view in VIEWS]
    failed = False
    with scratch_save(), ThreadPoolExecutor(4) as pool:
        for name, bad in pool.map(lambda job: check(folder, *job), jobs):
            print(f"{'FAIL' if bad else 'ok  '} {name}", *bad, sep="\n     " if bad else "")
            failed |= bool(bad)
    if len(sys.argv) > 1:
        shutil.copytree(folder, sys.argv[1], dirs_exist_ok=True)
    if failed:
        sys.exit(f"pictures in {folder}")
    print("edge scenery check passed")


if __name__ == "__main__":
    main()
