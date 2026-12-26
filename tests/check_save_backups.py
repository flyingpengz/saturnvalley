"""Dated save backups, going back to one, and saves carried over from an older release.

    python tests/check_save_backups.py

Needs gcc and SDL2 on PATH, no ROM and no built game.
"""

import os
import shlex
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLATFORM = ROOT / "port/unix/platform"

with tempfile.TemporaryDirectory(prefix="save-backups-") as tmp:
    test = Path(tmp) / ("backups.exe" if os.name == "nt" else "backups")
    work = Path(tmp) / "work"
    work.mkdir()
    flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "sdl2"], text=True))  # noqa: S607
    sources = [PLATFORM / f"sdl2_{part}.c" for part in ("backups", "profile", "save", "update")]
    subprocess.run(  # noqa: S603
        [
            os.environ.get("CC", "gcc"),
            "-std=gnu11",
            "-g",
            "-Wall",
            "-Isrc",
            "-Isrc/include",
            "-Isrc/data/runtime",
            f"-I{PLATFORM}",
            *shlex.split(os.environ.get("CFLAGS", "")),
            "tests/save_backups.c",
            *sources,
            "-o",
            test,
            *flags,
            *(["-lwinhttp"] if os.name == "nt" else []),
        ],
        cwd=ROOT,
        check=True,
    )
    subprocess.run([test], cwd=work, check=True)  # noqa: S603
    subprocess.run([test, "unreadable"], cwd=work, check=True)  # noqa: S603
