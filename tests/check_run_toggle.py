"""Exercise the Run setting in both games.

Needs the same isolated build, EB_PACK, REDUX_PACK and SV_PLAYTEST_SAVES as check_run_speed.
"""

import re
import tempfile
from pathlib import Path

from check_cheats import scratch_save
from check_earthbound_views import BOOT, run
from check_run_speed import play


def check_redux():
    """Redux's own run is Y. Toggle switches it with each press, and nobody runs on the spot."""
    walk, ran = 11, 16.5  # pixels in 8 frames
    press = ["2 Y", "wait 2"]
    hold = ["8 RIGHT", "8 RIGHT+Y", "8 RIGHT"]
    toggle = [*press, "8 RIGHT", "stamina", "8 RIGHT", *press, "8 RIGHT"]
    menu = [*press, "press X", "wait 50", "press B", "wait 50", "8 RIGHT", "setting gameplay.redux_run 0", "8 RIGHT"]
    steps = [*hold, "setting gameplay.redux_run 1", "8 RIGHT", *toggle, *menu]
    want = [walk, ran, walk, walk, ran, ran, walk, ran, walk]
    marked = [part for step in steps for part in ([step, "state at"] if step.startswith("8 ") else [step])]
    places = play("redux", 0, marked)[-len(want) - 1 :]
    moved = [b[0] - a[0] for a, b in zip(places, places[1:], strict=False)]
    assert len(moved) == len(want) and all(abs(m - w) <= 1 for m, w in zip(moved, want, strict=True)), (moved, want)


def main():
    steps = list(BOOT) + ["wait 12", "flag 11 1"]
    for mode in (0, 1, 2):
        steps += [
            "teleport 416 10032 2",
            "wait 25",
            "until idle 600",
            f"setting gameplay.run_button {mode}",
            f"state run{mode}_0",
        ]
        for index, action in enumerate(("on", "off", "on", "off"), 1):
            steps += [f"run {action}", "8 RIGHT", f"state run{mode}_{index}"]
    with tempfile.TemporaryDirectory() as folder:
        trace = run(Path(folder), "496x224", steps)
    for mode, expected in enumerate(((11, 11, 11, 11), (22, 11, 22, 11), (22, 22, 11, 11))):
        positions = [int(x) for x in re.findall(rf"STATE run{mode}_\d .*?pos=\((\d+),", trace)]
        actual = tuple(b - a for a, b in zip(positions, positions[1:]))
        assert actual == expected, (mode, actual, expected)
    with scratch_save():
        check_redux()
    print("Off, Hold and Toggle passed")


if __name__ == "__main__":
    main()
