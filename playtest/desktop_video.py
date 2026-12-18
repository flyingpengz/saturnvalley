"""Run with python playtest/desktop_video.py path/to/earthbound[.exe]."""

import os
import subprocess
import sys
import tempfile
from pathlib import Path


def check(exe, work):
    smoke = Path(__file__).resolve().parent / "scripts/smoke.play"
    base = [exe, "--headless", "--mods", work, "--save", work / "test.srm"]

    def run(*args, env=None):
        result = subprocess.run(  # noqa: S603
            base + list(args),
            cwd=work,
            env=env,
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=45,
        )
        return result.stdout.decode(errors="replace")

    for size in ("256x224", "320x240", "384x240", "400x224", "432x240", "496x224", "496x240"):
        w, h = map(int, size.split("x"))
        out = run(
            "--record-video",
            "video.rgb",
            "--viewport",
            size,
            "--frames",
            "3",
            env=dict(os.environ, EB_SMOOTH_CAMERA_CAPTURE="scaled.rgb"),
        )
        assert f"RECORD video {size} fps=" in out, out
        assert (work / "video.rgb").stat().st_size == w * h * 3 * 3, size
        scaled = out.split("CAPTURE video ")[1].split()[0]
        sw, sh = map(int, scaled.split("x"))
        assert (work / "scaled.rgb").stat().st_size == sw * sh * 3 * 3, size
        out = run("--viewport", size, "--input", smoke)
        assert "ERR " not in out and "STATE end frame=774" in out and "FILE_MENU" in out, out
        print(size, "OK")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        check(Path(sys.argv[1]).resolve(), Path(folder))
