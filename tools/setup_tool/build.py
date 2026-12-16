"""Freeze `ebtools build-pack` into a standalone saturnvalley-setup executable.

Players then need no Python: the game runs it on first launch to build its
asset pack (see port/unix/platform/sdl2_assets.c). The bundle carries the repo
files build-pack reads (see ebtools.cli.build_pack.resources_root) and nothing
derived from a ROM.

Usage (from the repo root; needs PyInstaller in the venv: `uv pip install pyinstaller`):
    uv run --no-sync python tools/setup_tool/build.py --dest port/unix/build

Writes DEST/saturnvalley-setup(.exe), next to the game executable.
"""

import argparse
import os
import shutil
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# (source relative to the repo root, destination inside the bundle)
RESOURCES = [
    ("earthbound.yml", "resources"),
    ("commondefs.yml", "resources"),
    ("src/custom_assets", "resources/src/custom_assets"),
    ("src/data/text_refs.h", "resources/src/data"),
    ("src/data/runtime/asset_list.txt", "resources/src/data/runtime"),
]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dest", type=Path, default=ROOT / "port" / "unix" / "build")
    args = ap.parse_args()

    try:
        import PyInstaller.__main__ as pyinstaller
    except ImportError:
        print("PyInstaller is not installed: uv pip install pyinstaller", file=sys.stderr)
        return 1

    name = "saturnvalley-setup"
    work = Path(tempfile.mkdtemp(prefix="sv-setup-build-"))
    try:
        argv = [
            str(ROOT / "tools" / "setup_tool" / "saturnvalley_setup.py"),
            "--onefile",
            "--console",
            "--noconfirm",
            "--clean",
            "--name",
            name,
            "--distpath",
            str(work / "dist"),
            "--workpath",
            str(work / "build"),
            "--specpath",
            str(work),
            # ebtools registers and imports most modules lazily, by name.
            "--collect-submodules",
            "ebtools",
            "--exclude-module",
            "tkinter",
        ]
        for src, dst in RESOURCES:
            argv += ["--add-data", f"{ROOT / src}{os.pathsep}{dst}"]
        pyinstaller.run(argv)

        exe = name + (".exe" if sys.platform == "win32" else "")
        args.dest.mkdir(parents=True, exist_ok=True)
        shutil.copy2(work / "dist" / exe, args.dest / exe)
        size = (args.dest / exe).stat().st_size
        print(f"Wrote {args.dest / exe} ({size} bytes)")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
