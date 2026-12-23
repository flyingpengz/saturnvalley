"""Freeze `ebtools build-pack` into a standalone saturnvalley-setup executable.

Players then need no Python: the game runs it on first launch to build its
asset pack (see port/unix/platform/sdl2_assets.c). The bundle carries the repo
files build-pack reads, a verified Redux delta for the preview and, with
--redux-bps, upstream's published MaternalBound-Redux.bps at the pinned commit
(checked by hash) for the native pack. Never bundle input packs, ROMs or IPS.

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


def preview_delta(ap: argparse.ArgumentParser, args: argparse.Namespace) -> bytes:
    """Work out the preview's update from the two reference packs and check it."""
    from ebtools.redux_preview import apply_delta
    from tools.setup_tool.redux_delta import build_delta

    if not args.base_pack.is_file() or not args.redux_pack.is_file():
        ap.error("Provide verified developer inputs with --base-pack and --redux-pack (see docs/building.md)")
    base = args.base_pack.read_bytes()
    target = args.redux_pack.read_bytes()
    delta = build_delta(base, target)
    if apply_delta(base, delta) != target:
        ap.error("Redux pack reconstruction failed")
    return delta


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dest", type=Path, default=ROOT / "port" / "unix" / "build")
    profile = Path(os.environ.get("APPDATA", Path.home() / ".local/share")) / "SaturnValley"
    ap.add_argument("--base-pack", type=Path, default=profile / "SaturnValley/assets.svpack")
    ap.add_argument("--redux-pack", type=Path, default=profile / "MaternalBoundRedux/assets.svpack")
    ap.add_argument(
        "--redux-bps",
        type=Path,
        help="Patches/MaternalBound-Redux.bps from the pinned upstream checkout (enables --native-redux)",
    )
    ap.add_argument(
        "--no-preview",
        action="store_true",
        help="Leave out the old Redux preview's delta, so no reference packs are needed (needs --redux-bps)",
    )
    args = ap.parse_args()
    sys.path.insert(0, str(ROOT))
    import hashlib

    from ebtools.redux_pack import PATCH_NAME
    from ebtools.redux_preview import DELTA_NAME
    from ebtools.redux_reference import PINNED_PATCH_SHA256

    if args.redux_bps is not None:
        if hashlib.sha256(args.redux_bps.read_bytes()).hexdigest() != PINNED_PATCH_SHA256:
            ap.error(f"{args.redux_bps} is not the pinned upstream Redux patch")
    else:
        print("note: no --redux-bps given; this setup tool can only build the Redux preview", file=sys.stderr)
    if args.no_preview and args.redux_bps is None:
        ap.error("--no-preview needs --redux-bps")
    delta = None if args.no_preview else preview_delta(ap, args)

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
        if delta is not None:
            resource = work / DELTA_NAME
            resource.write_bytes(delta)
            argv += ["--add-data", f"{resource}{os.pathsep}resources"]
        if args.redux_bps is not None:
            patch = work / PATCH_NAME
            shutil.copyfile(args.redux_bps, patch)
            argv += ["--add-data", f"{patch}{os.pathsep}resources"]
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
