"""Screenshots, Stick sensitivity, Faster doors, the Redux picture options and three small fixes.

    python tests/check_small_options.py [SHOT_DIR]

Linux only, because every run gets its own XDG_DATA_HOME. Runs without a window and
needs the isolated build, EB_PACK, REDUX_PACK and SV_PLAYTEST_SAVES. With SHOT_DIR it
keeps the logs and pictures.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats_menu import key, shot
from check_redux_asmcalls import PICKUP
from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves
from PIL import Image, ImageChops

WAYS = ("LEFT", "RIGHT", "UP", "DOWN")
STREET = ["flag 11 1", "teleport 2024 1488 4", "wait 30", "until idle 600"]
BARS = PICKUP[: PICKUP.index("state pickup") + 1]
TITLE = ["until in:TITLE_SCREEN 3000 START|-", "wait 200", "shot title.png", "state end"]
TONY = 8
PAD_LEFT = 0x0200


def door(value):
    return [
        f"setting gameplay.faster_doors {value}",
        "flag 11 1",
        "teleport 2648 399 0",
        "wait 30",
        "until in:DOOR_TRANSITION 200 UP",
        "state enter",
        "until idle 600",
        "state inside",
    ]


def stick(level, push):
    return [
        f"setting controls.stick_sensitivity {level}",
        *STREET,
        "vpad add xbox",
        "wait 2",
        f"vpad leftx {-push}",
        "wait 2",
        "pads",
        "vpad leftx 0",
    ]


def pictures(effects):
    return [
        "setting ui.menu_hint_shown 1",
        "setting video.aspect 3",
        "setting video.window_scale 3",
        f"setting effects.screen {effects}",
        *STREET,
        *key("F12"),
        "wait 90",
        "vpad add xbox",
        "wait 2",
        "bindpad screenshot rightstick",
        "vpad rightstick 1",
        "wait 3",
        "vpad rightstick 0",
        *shot("notice"),
        "wait 90",
        *key("F1"),
        "wait 10",
        *key("F12"),
        "wait 30",
        *key("Down", 2),
        *shot("controls"),
        *key("Down"),
        *key("Right"),
        *key("Down", 4),
        *shot("enhancements"),
        *key("Escape", 2),
        "wait 5",
        "state end",
    ]


# (game, name): (save, viewport, window, steps)
CASES = {
    **{(g, f"door-{v}"): ("07-InHappy", "400x224", False, door(v)) for g in ("earthbound", "redux") for v in (0, 1)},
    **{
        ("earthbound", f"stick-{level}-{push}"): ("32-LumineHall", "400x224", False, stick(level, push))
        for level, push in ((5, 15000), (5, 17000), (1, 27000), (1, 30000), (9, 2500), (9, 5000))
    },
    **{
        ("redux", f"bars-{v}"): (
            "07-InHappy",
            "400x224",
            False,
            [f"setting gameplay.hide_bars {v}", *BARS, "shot bars.png"],
        )
        for v in (0, 1)
    },
    ("earthbound", "title"): (None, "400x224", False, TITLE),
    **{
        ("redux", f"title-{v}"): (None, "400x224", False, [f"setting gameplay.original_title {v}", *TITLE])
        for v in (0, 1)
    },
    # Standing on the exact spot of a man in Onett (NPC 186)
    ("earthbound", "stuck"): (
        "07-InHappy",
        "400x224",
        False,
        ["flag 11 1"]
        + [
            step
            for way in WAYS
            for step in ("teleport 2134 1496 4", "wait 10", f"state {way}_a", f"20 {way}", f"state {way}_b")
        ]
        # and walking into him from the side
        + ["teleport 2164 1496 4", "wait 10", "60 LEFT", "state blocked"],
    ),
    ("redux", "escalator"): (
        "18-DeptStore",
        "256x224",
        False,
        ["teleport 4772 6640 0", "wait 20", "flag 11 1", "80 UP+Y", "shot --crop 60 64 run.png", "state run"],
    ),
    ("redux", "escalator-walk"): (
        "18-DeptStore",
        "256x224",
        False,
        ["teleport 4772 6640 0", "wait 20", "flag 11 1", "30 UP+Y", "50 UP", "shot --crop 60 64 run.png", "state run"],
    ),
    ("redux", "tony"): (
        "02-Sharks",
        "256x224",
        False,
        [*STREET, f"join {TONY}", "90 LEFT+Y"]
        + [step for i in range(12) for step in ("3 LEFT+Y", f"shot --crop 128 64 run{i}.png")],
    ),
    **{
        (g, f"pictures-{e}"): ("32-LumineHall", "400x224", True, pictures(e))
        for g in ("earthbound", "redux")
        for e in (0, 1)
    },
}


def run(folder, job):
    game, name = job
    save, viewport, windowed, steps = CASES[job]
    work = folder / f"{game}-{name}"
    work.mkdir()
    env = {**os.environ, "XDG_DATA_HOME": str(work), "SDL_VIDEODRIVER": "dummy", "SDL_AUDIODRIVER": "dummy"}
    paths = {}
    for profile in ("earthbound", "redux"):
        info = subprocess.check_output([EXE, "--game", profile, "--profile-info"], env=env, text=True)  # noqa: S603
        paths[profile] = dict(line.split("=", 1) for line in info.splitlines())
    if save:
        source = playtest_saves() / f"earthbsave{save}" / "earthbound.srm"
        shutil.copy(source, work / "earthbound.srm")
        shutil.copy(source, work / paths["redux"]["save"])
    # The original title comes from the installed EarthBound data
    installed = Path(paths["earthbound"]["pack"])
    installed.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy(os.environ["EB_PACK"], installed)
    script = work / "test.play"
    script.write_text("\n".join([*(LOAD if save else []), *steps, "quit", ""]), encoding="ascii")
    pack = PACK if game == "redux" else os.environ["EB_PACK"]
    args = [EXE, "--game", game, "--no-mods", "--pack", pack, "--viewport", viewport, "--input", script]
    proc = subprocess.run(  # noqa: S603
        args + ([] if windowed else ["--headless"]), cwd=work, env=env, capture_output=True, text=True, timeout=150
    )
    trace = proc.stdout + proc.stderr
    (work / "test.log").write_text(trace, encoding="utf-8")
    assert not proc.returncode and not re.search(r"ERR |TIMEOUT|FATAL", trace), (job, trace[-3000:])
    return trace


def state(trace, label):
    found = re.search(rf"^STATE {label} frame=(\d+).*?pos=\((\d+),(\d+)\)", trace, re.M)
    return tuple(map(int, found.groups()))


def dark_rows(path):
    """Fully black rows at the top."""
    im = Image.open(path).convert("L").crop((0, 0, 60, 100))  # left of the text windows
    rows = 0
    while rows < im.height and im.crop((0, rows, im.width, rows + 1)).getextrema()[1] == 0:
        rows += 1
    return rows


def same(a, b):
    return ImageChops.difference(Image.open(a).convert("RGB"), Image.open(b).convert("RGB")).getbbox() is None


def main():
    folder = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix="options-"))
    folder.mkdir(parents=True, exist_ok=True)
    print("logs in", folder)
    failed = []

    def check(name, good, detail=""):
        print("ok  " if good else "FAIL", name, "" if good else detail)
        if not good:
            failed.append(name)

    with ThreadPoolExecutor(4) as pool:
        got = dict(zip(CASES, pool.map(lambda job: run(folder, job), CASES), strict=True))

    for game in ("earthbound", "redux"):
        slow, fast = (
            state(got[game, f"door-{v}"], "inside")[0] - state(got[game, f"door-{v}"], "enter")[0] for v in (0, 1)
        )
        check(f"{game} faster doors", 0 < fast < slow * 0.7, (slow, fast))

    for job in CASES:
        if job[1].startswith("stick-"):
            level, push = map(int, job[1].split("-")[1:])
            moved = bool(int(re.search(r"^PADS .*live=0x([0-9a-f]+)", got[job], re.M)[1], 16) & PAD_LEFT)
            check(f"stick sensitivity {level}, pushed {push}", moved == (push > (10 - level) * 3200), moved)

    bars = [dark_rows(folder / f"redux-bars-{v}" / "bars.png") for v in (0, 1)]
    check("cutscene bars", bars[0] > 15 and bars[1] == 0, bars)
    clocks = [state(got["redux", f"bars-{v}"], "pickup") for v in (0, 1)]
    check("the bars don't change the timing", clocks[0] == clocks[1], clocks)

    title = folder / "earthbound-title" / "title.png"
    check("Redux's own title", not same(title, folder / "redux-title-0" / "title.png"))
    check("the original title in Redux", same(title, folder / "redux-title-1" / "title.png"))

    stuck = got["earthbound", "stuck"]
    held = [way for way in WAYS if state(stuck, f"{way}_a")[1:] == state(stuck, f"{way}_b")[1:]]
    check("walks away from inside a person", not held, held)
    check("a person still blocks the way", state(stuck, "blocked")[1] > 2134 + 4, state(stuck, "blocked"))

    check(
        "no running pose on an escalator",
        same(folder / "redux-escalator" / "run.png", folder / "redux-escalator-walk" / "run.png"),
    )

    for job in CASES:
        if not job[1].startswith("pictures-"):
            continue
        work = folder / "-".join(job)
        taken = sorted(work.rglob("SaturnValley-*.png"))
        sizes = [Image.open(p).size for p in taken]
        check(f"{' '.join(job)}: three screenshots", len(taken) == 3 and set(sizes) == {(1200, 672)}, sizes)
    if failed:
        raise SystemExit(f"{len(failed)} failed")
    print("small options check passed")


if __name__ == "__main__":
    main()
