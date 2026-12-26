"""People stay in sight in the wide view while a scene moves the camera.

    python tests/check_scene_people.py

Needs the same isolated build, REDUX_PACK, EB_PACK and SV_PLAYTEST_SAVES as
check_cheats.py. In the Chaos Theater a girl asks Ness to take her backstage, and
the camera follows the scene there. The band stands left of what the original
screen showed at first, and has to be in the room from the start.
"""

import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import run, scratch_save
from PIL import Image

GUTTER = 72
FLAGS = {11: 1, 43: 1, 115: 0, 119: 0}  # no enemies, the girl waits, not thanked yet, the band still in debt
SHOTS = 34


def gold(path):
    """How many pixels of the saxophone show left of the original screen."""
    data = Image.open(path).convert("RGB").crop((0, 0, GUTTER, 224)).tobytes()
    return sum(data[i] > 180 and 90 < data[i + 1] < 190 and data[i + 2] < 70 for i in range(0, len(data), 3))


def check(folder, game):
    steps = ["viewport 400x224", *(f"flag {flag} {value}" for flag, value in FLAGS.items())]
    steps += ["teleport 6800 8608 6", "wait 40", "20 LEFT", "press L", "until in:DISPLAY_TEXT 60"]
    steps += [step for i in range(SHOTS) for step in ("press A", "wait 20", f"shot {i}.png", "ents")]
    trace = run(folder, game, "people", steps)
    assert "npc=251" in trace, f"{game}: not backstage"
    return max(gold(folder / f"{game}-people" / f"{i}.png") for i in range(SHOTS))


def main():
    folder = Path(tempfile.mkdtemp(prefix="scene-people-"))
    games = ("redux", "earthbound")
    with scratch_save(), ThreadPoolExecutor(2) as pool:
        seen = dict(zip(games, pool.map(lambda game: check(folder, game), games), strict=True))
    print(seen)
    if min(seen.values()) < 40:
        sys.exit(f"the band is missing, pictures in {folder}")
    print("scene people check passed")


if __name__ == "__main__":
    main()
