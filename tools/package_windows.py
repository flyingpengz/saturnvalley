"""Package an existing UCRT64 Release build and frozen setup helper for Windows."""

import argparse
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "port/unix/build"
GUIDE = r"""SATURNVALLEY   /   Windows x64

1. Extract the entire ZIP to a writable folder.
2. Place your own unmodified US EarthBound ROM (.sfc or .smc) beside
   SaturnValley.exe. Keep only one ROM in this folder.
3. Double-click SaturnValley.exe. Allow about a minute for first setup.
   Leave saturnvalley-setup.exe and the DLLs in place.

Use arrows to move, X to confirm, Z to cancel and F1 for settings and mods.
Save in game before restarting. Back up earthbound.srm in your launch
folder before updating. Extract upgrades to a new folder and copy your
save there. Keep your original ROM backup.

Settings and generated game data live in %APPDATA%\SaturnValley\SaturnValley.
Mods go in the mods subfolder there. No ROM or save is included.
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path, help="New output ZIP path")
    parser.add_argument("--play", type=Path, help="Also extract to a new player folder")
    parser.add_argument("--ucrt", type=Path, default=Path("C:/msys64/ucrt64"))
    args = parser.parse_args()
    cache = (BUILD / "CMakeCache.txt").read_text().splitlines()
    if not {"EB_RUNTIME_ASSETS:BOOL=ON", "CMAKE_BUILD_TYPE:STRING=Release"} <= set(cache):
        parser.error("Configure a Release build with EB_RUNTIME_ASSETS=ON")
    if args.play and args.play.exists():
        parser.error("Choose a new player folder to preserve existing saves")
    if args.zip.suffix.lower() != ".zip":
        parser.error("Output must be a ZIP file")
    files = {
        "SaturnValley.exe": BUILD / "earthbound.exe",
        "saturnvalley-setup.exe": BUILD / "saturnvalley-setup.exe",
        "licenses/SaturnValley-changes.txt": ROOT / "LICENSE",
        "licenses/ImGui.txt": ROOT / "port/unix/vendor/imgui/LICENSE.txt",
        "licenses/LakeSnes.txt": ROOT / "src/vendor/lakesnes/LICENSE.txt",
    }
    for dll in ("SDL2.dll", "libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"):
        files[dll] = BUILD / dll
    for name in ("SDL2/LICENSE.txt", "libgcc/COPYING3", "libgcc/COPYING.RUNTIME",
                 "libwinpthread/COPYING"):
        files["licenses/" + name] = args.ucrt / "share/licenses" / name
    for source in files.values():
        if not source.is_file() or source.is_symlink():
            parser.error(f"Missing or linked release input: {source}")
    args.zip.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(args.zip, "x", ZIP_DEFLATED) as archive:
        for name, source in files.items():
            archive.write(source, name)
        archive.writestr("START HERE.txt", GUIDE.replace("\n", "\r\n"))
    with ZipFile(args.zip) as archive:
        if archive.testzip() or set(archive.namelist()) != set(files) | {"START HERE.txt"}:
            raise ValueError("Archive verification failed")
        if args.play:
            args.play.mkdir(parents=True)
            archive.extractall(args.play)
    print(f"Verified {args.zip} ({args.zip.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
