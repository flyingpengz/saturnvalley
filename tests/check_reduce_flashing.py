"""Reduce flashing regression: the title screen's white flash must be softened.

From the repo root with a built runtime executable and game data set up:

    python tests/check_reduce_flashing.py

The EarthBound logo appears with a one-frame white flash. This records the
final scaled output (EB_SMOOTH_CAMERA_CAPTURE) around it with Reduce flashing
off and on. Off must keep the original flash. On must keep every frame-to-frame
brightness step small, and match the original once the flash has passed.
Set EB_BIN to test another executable and EB_PACK to pass --pack.
"""

import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXE = Path(
    os.environ.get("EB_BIN") or ROOT / "port/unix/build" / ("earthbound.exe" if os.name == "nt" else "earthbound")
)
SCALE = 3  # EB_WINDOW_SCALE in sdl2_video.c
WIDTH, HEIGHT = 256 * SCALE, 224 * SCALE
FRAME = WIDTH * HEIGHT * 3
STRIDE = 3 * 97  # sample about one pixel in a hundred


def brightness(folder, reduce):
    """Average brightness of each frame from game frame 2490 to 2570."""
    play = folder / "flash.play"
    play.write_text("wait 2490\nrecord on\nwait 80\nrecord off\nend\n", encoding="ascii")
    cap = folder / f"flash-{reduce}.rgb"
    args = [str(EXE), "--headless", "--game", "earthbound", "--no-mods", "--viewport", "256x224"]
    args += ["--record-video", os.devnull, "--record-paused", "--input", str(play)]
    if os.environ.get("EB_PACK"):
        args += ["--pack", os.environ["EB_PACK"]]
    env = dict(os.environ, EB_SMOOTH_CAMERA_CAPTURE=str(cap), EB_REDUCE_FLASHING=str(reduce))
    proc = subprocess.run(args, cwd=folder, env=env, capture_output=True, text=True, timeout=300)  # noqa: S603
    assert proc.returncode == 0, (proc.stdout + proc.stderr)[-2000:]
    data = cap.read_bytes()
    cap.unlink()
    frames = [data[i : i + FRAME] for i in range(0, len(data) - FRAME + 1, FRAME)]
    assert len(frames) == 80, len(frames)
    return [sum(f[0::STRIDE]) / len(f[0::STRIDE]) for f in frames], frames


def main():
    with tempfile.TemporaryDirectory(prefix="reduce-flashing-") as scratch:
        folder = Path(scratch)
        plain, plain_frames = brightness(folder, 0)
        soft, soft_frames = brightness(folder, 1)
    steps = [abs(b - a) for a, b in zip(plain, plain[1:])]
    assert max(steps) > 150, f"the title flash moved: largest step {max(steps):.0f}"
    soft_steps = [abs(b - a) for a, b in zip(soft, soft[1:])]
    assert max(soft_steps) < 25, f"flash not softened: largest step {max(soft_steps):.0f}"
    assert plain_frames[-1] == soft_frames[-1], "the picture differs after the flash"
    print(f"title flash: largest step {max(steps):.0f} off, {max(soft_steps):.0f} on")
    print("reduce flashing check passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
