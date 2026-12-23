"""Run with the same EB_BIN and EB_PACK as check_earthbound_views.

Bubble Monkey's date must not load before the cave rope is down. In a wide view
she used to appear across the cliff, and he left Jeff before the rope.
"""

import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_earthbound_views import BOOT, run

SIZES = ("256x224", "320x240", "384x240", "400x224", "496x224")
MONKEY_WITH_JEFF = 22
ROPE_DOWN = 311
DATE = "npc=632 "


def check(root, viewport):
    folder = root / viewport
    folder.mkdir()
    steps = list(BOOT) + ["wait 12", "flag 11 1", f"flag {MONKEY_WITH_JEFF} 1"]
    for label, down in (("before", 0), ("after", 1)):
        steps += [f"flag {ROPE_DOWN} {down}", "teleport 800 4336 6", "wait 25", f"state {label}"]
        for _ in range(12):
            steps += ["10 LEFT", "ents"]
    before, after = run(folder, viewport, steps).split("STATE before ", 1)[1].split("STATE after ", 1)
    assert DATE not in before, (viewport, "the date loaded before the rope")
    return DATE in after


def main():
    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(4) as pool:
        seen = dict(zip(SIZES, pool.map(lambda size: check(Path(folder), size), SIZES)))
    # The wide views do reach her, so the check above means something.
    assert seen["400x224"] and seen["496x224"], seen
    print("Bubble Monkey stays with Jeff at", ", ".join(SIZES))


if __name__ == "__main__":
    main()
