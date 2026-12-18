"""Smooth camera regression: opening windows must not move the scenery.

From the repo root with a built runtime executable and game data set up:

    python tests/check_smooth_camera.py

With Smooth camera on, the scenery is drawn shifted by the leader's sub-pixel
position. Opening a menu, the HP/PP display or a Check text used to fall back
to the whole-pixel camera, so everything but the party jumped by up to one
game pixel (a tester saw the character "shift" when opening the menu). This
starts a new game, walks diagonally to a sub-pixel position in Onett, opens
each window and compares the final scaled output (EB_SMOOTH_CAMERA_CAPTURE)
before, during and after, including closing frames. It checks both cameras
across all six F1 sizes and verifies that empty Talk and Check preserve facing.
Set EB_BIN to test another executable and EB_PACK to pass --pack.
"""

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
EXE = Path(
    os.environ.get("EB_BIN") or ROOT / "port/unix/build" / ("earthbound.exe" if os.name == "nt" else "earthbound")
)
SCALE = 3  # EB_WINDOW_SCALE in sdl2_video.c

new_game = (ROOT / "playtest/autodiff/new-game.play").read_text(encoding="utf-8")
BOOT = ["until in:SELECTION_MENU 2000 START|-", "wait 15"] + [
    cmd.strip()
    for line in new_game.split("---", 1)[1].splitlines()
    if line.strip() and not line.startswith("#")
    for cmd in line.split(";")
]

GRAB = ["record on", "wait 1", "record off"]
# Each case: the buttons that open the window, then the ones that close it.
CASES = {
    "menu": (["press A", "wait 20"], ["press B", "wait 30"]),
    "hppp": (["press B", "wait 20"], ["press B", "wait 30"]),
    "talk": (
        ["press A", "wait 20", "press A", "wait 40"],
        ["press B", "until idle 600 advance", "wait 20"],
    ),
    "check": (
        ["press A", "wait 20", "press DOWN", "press A", "wait 40"],
        ["press B", "until idle 600 advance", "wait 20"],
    ),
}


SAMPLES = ["before", "open", *(f"closing-{i}" for i in range(6)), "closed"]


def script(viewport):
    steps = BOOT + [
        "state bedroom",
        "warp onett",
        "until idle 600",
        "40 DOWN+RIGHT",
        "wait 10",
        "frac",
        "state stopped",
    ]
    for name, (open_, close) in CASES.items():
        steps += GRAB + open_ + [f"state {name}"] + GRAB
        # A press spans six frames. Capture the window teardown itself, since
        # a one-frame camera jump disappears before the idle screenshot.
        steps += ["record on", close[0], "record off"] + close[1:] + GRAB + ["state idle"]
    return "\n".join(steps) + "\n"


def run(folder, viewport, smooth):
    w, h = (int(v) for v in viewport.split("x"))
    play = folder / f"smooth-{viewport}.play"
    play.write_text(script(viewport), encoding="ascii")
    cap = folder / f"capture-{viewport}-{int(smooth)}.rgb"
    env = dict(os.environ, EB_SMOOTH_CAMERA="1" if smooth else "0", EB_SMOOTH_CAMERA_CAPTURE=str(cap))
    args = [
        str(EXE),
        "--headless",
        "--no-mods",
        "--game",
        "earthbound",
        "--save",
        str(folder / "blank.srm"),
        "--viewport",
        viewport,
        "--record-video",
        os.devnull,
        "--record-paused",
        "--input",
        str(play),
    ]
    if os.environ.get("EB_PACK"):
        args += ["--pack", os.environ["EB_PACK"]]
    (folder / "blank.srm").unlink(missing_ok=True)
    proc = subprocess.run(args, cwd=folder, env=env, capture_output=True, text=True, timeout=300)  # noqa: S603
    trace = proc.stdout + proc.stderr
    assert proc.returncode == 0 and not re.search(r"ERR |TIMEOUT|FATAL", trace), trace[-2000:]
    frac = re.search(r"FRAC leader=([0-9A-F]{4}),([0-9A-F]{4})", trace)
    assert frac and frac.groups() != ("0000", "0000"), "the walk must end on a sub-pixel position"
    for name in CASES:
        assert re.search(rf"STATE {name} .*modes=\[OVERWORLD>", trace), (viewport, name, "window not open")
    # There are no interaction targets here. Empty searches must preserve
    # diagonal facing as well as the camera and the leader's coordinates.
    poses = re.findall(r"STATE (stopped|menu|hppp|talk|check|idle) .*?pos=(\S+) dir=(\w+)", trace)
    assert len(poses) == 1 + 2 * len(CASES), poses
    assert poses[0][2] == "DOWN_RIGHT", poses
    assert all(pose[1:] == poses[0][1:] for pose in poses), poses
    size = (w * SCALE, h * SCALE)
    data = cap.read_bytes()
    step = size[0] * size[1] * 3
    assert len(data) == len(SAMPLES) * len(CASES) * step, len(data) / step
    return [Image.frombytes("RGB", size, data[i : i + step]) for i in range(0, len(data), step)]


# The Onett burger shop counter, standing on a sub-pixel position.
SHOP = [
    "flag 469 1",
    "flag 531 1",
    "flag 304 1",
    "teleport 7560 472 0",
    "wait 30",
    "until idle 900 advance",
    "1 LEFT",
    "1 RIGHT",
    "5 UP",
    "wait 10",
]


def presses(*buttons):
    return [cmd for button in buttons for cmd in (f"press {button}", "wait 45")]


# Enable Dad, Mom and Escargo Express at the house phone. Use a scratch
# storage item so Delivery opens its list instead of hanging up.
PHONE = [
    "flag 469 1",
    "flag 531 1",
    "flag 304 1",
    "flag 199 1",
    "flag 200 1",
    "flag 201 1",
    "flag 73 0",
    "teleport 664 384 0",
    "until idle 900 advance",
    "1 LEFT",
    "1 RIGHT",
    "20 UP",
    "wait 10",
]
CALL = ["press A", "wait 30", "press A", "until in:SELECTION_MENU 900 advance", "wait 15"]
DELIVERY = (
    CALL
    + presses("DOWN", "DOWN")
    + [
        "press A",
        "until in:SELECTION_MENU 900 advance",
        "wait 15",
        "press RIGHT",
        "wait 15",
        "press A",
        "until in:ESCARGO_MENU 900 advance",
        "wait 30",
    ]
)

# Ride diagonally in Twoson to leave the camera between whole pixels.
# Let the bicycle coast to a stop before sampling the dismount prompt.
BIKE = [
    "flag 11 1",
    "give 176 1",
    "teleport 1794 7132 2",
    "wait 10",
    "until idle 300",
    *presses("A", "RIGHT", "A", "RIGHT", "A", "A"),
    "wait 100",
    "1 DOWN+RIGHT",
    "wait 80",
    "state riding",
]

# Each scene starts a fresh game. Require the intended mode on the stack.
SCENES = {
    "shop": (SHOP, ["press A", "wait 30", "press A", "until in:STORE_MENU 900 advance", "wait 30"], "STORE_MENU"),
    "whom": (["join 2", *SHOP], presses("A", "RIGHT", "A", "RIGHT", "A", "A", "A"), "DETERMINE_TARGETING"),
    "bike": (BIKE, ["press A", "wait 100"], "BICYCLE_DISMOUNT>DISPLAY_TEXT>TEXT_PROMPT"),
    "phone": (PHONE, CALL, "TELEPHONE_MENU>SELECTION_MENU"),
    "delivery": (["store 90", *PHONE], DELIVERY, "ESCARGO_MENU>SELECTION_MENU"),
}
SCENE_SAMPLES = ["before", "open", "open-later", "closed"]


def run_scene(folder, viewport, smooth, name):
    setup, open_, mode = SCENES[name]
    w, h = (int(v) for v in viewport.split("x"))
    steps = BOOT + setup + GRAB + open_ + [f"state {name}", "text", *GRAB, "wait 60", *GRAB]
    steps += ["press B", "until idle 900 B|-", "wait 20", *GRAB]
    if name == "bike":
        steps.append("state walking")
    play = folder / f"{name}-{viewport}.play"
    play.write_text("\n".join(steps) + "\n", encoding="ascii")
    cap = folder / f"{name}-{viewport}-{int(smooth)}.rgb"
    env = dict(os.environ, EB_SMOOTH_CAMERA="1" if smooth else "0", EB_SMOOTH_CAMERA_CAPTURE=str(cap))
    args = [str(EXE), "--headless", "--no-mods", "--game", "earthbound", "--save", str(folder / "scene.srm")]
    args += ["--viewport", viewport, "--record-video", os.devnull, "--record-paused", "--input", str(play)]
    if os.environ.get("EB_PACK"):
        args += ["--pack", os.environ["EB_PACK"]]
    (folder / "scene.srm").unlink(missing_ok=True)
    proc = subprocess.run(args, cwd=folder, env=env, capture_output=True, text=True, timeout=300)  # noqa: S603
    trace = proc.stdout + proc.stderr
    assert proc.returncode == 0 and not re.search(r"ERR |TIMEOUT|FATAL", trace), trace[-2000:]
    assert re.search(rf"STATE {name} .*{mode}", trace), (viewport, name, "not open")
    if name == "bike":
        riding = re.search(r"STATE riding .*idle=yes .*pos=(\(\d+,\d+\)).*walk=3", trace)
        walking = re.search(r"STATE walking .*idle=yes .*pos=(\(\d+,\d+\)).*", trace)
        assert riding and walking and riding[1] == walking[1], trace[-1500:]
        assert "walk=3" not in walking[0] and "Ness got off the bike" in trace, trace[-1500:]
    if name == "delivery":
        assert "[Stored Goods(1)]| Hamburger" in trace, trace[-1200:]
    size = (w * SCALE, h * SCALE)
    data = cap.read_bytes()
    step = size[0] * size[1] * 3
    assert len(data) == len(SCENE_SAMPLES) * step, len(data) / step
    return [Image.frombytes("RGB", size, data[i : i + step]) for i in range(0, len(data), step)]


def exact_offset(a, b):
    """Return offset() at full resolution.

    Large windows can outweigh the scenery in the downsampled score, so count
    exactly equal pixels.
    """
    m = 4
    w, h = a.size
    ref = a.crop((m, m, w - m, h - m))
    best = None
    for dy in range(-m, m + 1):
        for dx in range(-m, m + 1):
            cand = b.crop((m + dx, m + dy, w - m + dx, h - m + dy))
            same = ImageChops.difference(ref, cand).convert("L").histogram()[0]
            if best is None or same > best[0]:
                best = (same, dx, dy)
    return best[1:]


def offset(a, b):
    """Return the (dx, dy) in output pixels that best lines b's scenery up with a's.

    Windows cover part of the frame, so score by the share of equal pixels.
    """
    # Downsample after each candidate translation, preserving single-pixel
    # offsets while avoiding a full-resolution histogram for every shift.
    m = 4
    w, h = a.size
    ref = a.crop((m, m, w - m, h - m))
    ref = ref.resize((128, 80), Image.Resampling.NEAREST)
    best = None
    for dy in range(-m, m + 1):
        for dx in range(-m, m + 1):
            box = (m + dx, m + dy, w - m + dx, h - m + dy)
            cand = b.resize(ref.size, Image.Resampling.NEAREST, box=box)
            same = ImageChops.difference(ref, cand).convert("L").histogram()[0]
            if best is None or same > best[0]:
                best = (same, dx, dy)
    return best[1:]


def main():
    failures = []
    with tempfile.TemporaryDirectory(prefix="smooth-camera-") as tmp:
        folder = Path(tmp)
        for viewport in ("256x224", "320x240", "384x240", "400x224", "432x240", "496x224"):
            for smooth in (True, False):
                frames = run(folder, viewport, smooth)
                for i, name in enumerate(CASES):
                    start = len(SAMPLES) * i
                    before = frames[start]
                    for j, label in enumerate(SAMPLES[1:], start=1):
                        frame = frames[start + j]
                        got = offset(before, frame)
                        ok = got == (0, 0)
                        print(f"{viewport} smooth={int(smooth)} {name} {label}: offset {got} {'ok' if ok else 'FAIL'}")
                        if not ok:
                            failures.append((viewport, smooth, name, label, got))
                for name in SCENES:
                    frames = run_scene(folder, viewport, smooth, name)
                    for label, frame in zip(SCENE_SAMPLES[1:], frames[1:], strict=True):
                        got = exact_offset(frames[0], frame)
                        ok = got == (0, 0)
                        print(f"{viewport} smooth={int(smooth)} {name} {label}: offset {got} {'ok' if ok else 'FAIL'}")
                        if not ok:
                            failures.append((viewport, smooth, name, label, got))
    if failures:
        print("FAILED:", failures)
        sys.exit(1)
    print("smooth camera check passed")


if __name__ == "__main__":
    main()
