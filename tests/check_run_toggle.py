"""Exercise the Run setting with the same EB_BIN and EB_PACK as check_earthbound_views."""

import re
import tempfile
from pathlib import Path

from check_earthbound_views import BOOT, run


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
    print("Off, Hold and Toggle passed")


if __name__ == "__main__":
    main()
