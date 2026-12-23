"""Screen effects (F1 > Video > Screen effects) in both games, by keyboard, controller and mouse.

    python tests/check_screen_effects.py [SHOT_DIR]

Runs without a window, like check_cheats_menu.py, and needs the same isolated
build, REDUX_PACK and SV_PLAYTEST_SAVES. Every effect must change the picture,
"All off" must bring back exactly the picture from before, and neither may
touch the game. With SHOT_DIR it keeps the pictures.
"""

import re
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import check_cheats_menu as menu
from check_cheats import scratch_save
from check_cheats_menu import click, key, pad_tab, shot, tab, tap
from PIL import Image, ImageChops

VIDEO_ROWS = 8  # Screen effects is the last
PLAIN = [f"setting effects.{name} {value}" for name, value in
         (("screen", 0), ("strength", 1), ("curve", 0), ("colors", 0), ("miniature", 0))]  # fmt: skip
# The runs share one settings.ini, so each asks for its own window.
ROOM = [
    "setting ui.menu_hint_shown 1",
    "setting video.aspect 3",
    "setting video.window_scale 3",
    *PLAIN,
    "flag 11 1",
    "teleport 2024 1488 4",
    "wait 60",
    "until idle 600",
]
PAGE = [*key("F1"), "wait 10", *tab(0), *key("Down", VIDEO_ROWS - 1), *key("Return"), "wait 5"]
LOOKS = {
    "old-tv": ("screen", 1),
    "arcade": ("screen", 2),
    "handheld": ("screen", 3),
    "curve": ("curve", 1),
    **{name: ("colors", i) for i, name in enumerate(("vivid", "warm", "muted", "grey", "green"), 1)},
    "miniature": ("miniature", 1),
}
CASES = {
    "looks": [
        *ROOM,
        *shot("before"),
        *(
            line
            for name, (setting, value) in LOOKS.items()
            for line in (f"setting effects.{setting} {value}", *shot(name), *PLAIN)
        ),
        # The blur of Miniature waits while a window is open (look at the pictures)
        "press B",
        "wait 40",
        "setting effects.miniature 1",
        "wait 20",
        *shot("window"),
        "press B",
        "wait 30",
        "state end",
    ],
    # Right on Screen, Curved glass and Miniature, then All off
    "keyboard": [
        *ROOM,
        *PAGE,
        *shot("before"),
        *key("Right"),
        *key("Down", 2),
        *key("Left"),
        *key("Down", 2),
        *key("Left"),
        *shot("changed"),
        *key("Down"),
        *key("Right"),
        *key("Return"),
        *key("Up", 6),
        *shot("after"),
        *key("Escape", 3),
        "wait 5",
        "state end",
    ],
    "pad": [
        *ROOM,
        "vpad add xbox",
        "wait 5",
        *tap("guide"),
        "wait 10",
        *pad_tab(0),
        *tap("dpdown", VIDEO_ROWS - 1),
        *tap("a"),
        "wait 5",
        *shot("before"),
        *tap("dpright"),
        *shot("changed"),
        *tap("dpleft"),
        *shot("after"),
        *tap("b", 3),
        "wait 5",
        "state end",
    ],
    # More > Change game opened by mouse: Enter means Cancel
    "popup": [
        *ROOM,
        *key("F1"),
        "wait 10",
        *click(220, 362),
        *click(500, 68),
        *shot("changed"),
        *key("Return"),
        "wait 5",
        *key("Escape", 2),
        "wait 5",
        "state end",
    ],
}
menu.CASES = CASES


def same(folder, a, b):
    # The menu's arrow is animated and sits left of the rows
    pictures = [Image.open(folder / f"{name}.bmp").convert("RGB") for name in (a, b)]
    if folder.name.endswith(("keyboard", "pad")):
        pictures = [p.crop((p.width // 2, 0, p.width, p.height)) for p in pictures]
    return ImageChops.difference(*pictures).getbbox() is None


def main():
    folder = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix="screen-effects-"))
    folder.mkdir(parents=True, exist_ok=True)
    print("logs in", folder)
    with scratch_save(), ThreadPoolExecutor(4) as pool:
        jobs = {(g, n): pool.submit(menu.run, folder, g, n) for g in ("earthbound", "redux") for n in CASES}
        traces = {job: result.result() for job, result in jobs.items()}
    failed = []
    for (game, name), trace in traces.items():
        work = folder / f"{game}-{name}"
        problems = []
        if not re.search(r"^STATE end .*idle=yes", trace, re.M):
            problems.append("the game did not go on")
        if name in ("keyboard", "pad") and not same(work, "before", "after"):
            problems.append("turning effects off did not bring the picture back")
        if name == "looks":
            problems += [f"{look} changed nothing" for look in LOOKS if same(work, "before", look)]
        elif name != "popup" and same(work, "before", "changed"):
            problems.append("the menu changed nothing")
        print("FAIL" if problems else "ok  ", game, name, *problems)
        failed += problems
    if failed:
        raise SystemExit(f"{len(failed)} failed")
    print("screen effects check passed")


if __name__ == "__main__":
    main()
