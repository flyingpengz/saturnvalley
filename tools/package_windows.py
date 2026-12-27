"""Package an existing UCRT64 Release build and frozen setup helper for Windows."""

import argparse
import subprocess
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "port/unix/build"
GUIDE = r"""SATURNVALLEY   /   Windows x64

1. Extract the entire ZIP to a writable folder.
2. Double-click SaturnValley.exe.
   If Windows says it protected your PC, click More info, then Run anyway.
3. Select your own unmodified US EarthBound ROM (.sfc, .smc or .zip) when
   prompted. Leave the ROM where it is. First setup takes about a minute.
   Leave the other files in place.

Use arrows or WASD to move, X to confirm, Z to cancel, Enter to pause and
F1 for settings and mods. Controllers work too.
Save in game before restarting. To update, extract the new version to a
new folder beside the old one. It finds your EarthBound save there. If
it doesn't, copy earthbound.srm from the old folder next to
SaturnValley.exe. Keep your original ROM backup.

Setup prepares both games. Existing players can reselect their original
ROM to repair missing Redux data or cancel to continue with EarthBound.
Under %APPDATA%\SaturnValley, EarthBound uses SaturnValley and Redux uses
MaternalBoundRedux. Each has its own save, settings, assets and mods.
F1, Saves, Save backups goes back to an earlier save. No ROM or save is
included.
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path, help="New output ZIP path")
    parser.add_argument("--play", type=Path, help="Also extract to a new player folder")
    parser.add_argument("--ucrt", type=Path, default=Path("C:/msys64/ucrt64"))
    parser.add_argument(
        "--sdl3",
        type=Path,
        help="SDL3.dll built by tools/build-sdl3.sh (adds Switch 2 controller support and libusb)",
    )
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
        "recomplauncher.json": ROOT / "recomplauncher.json",
        "licenses/GPL-3.0.txt": ROOT / "LICENSE",
        "licenses/MaternalBound-Redux.txt": ROOT / "third_party/MaternalBound-Redux/LICENSE",
        "licenses/MaternalBound-Redux-credits.md": ROOT / "third_party/MaternalBound-Redux/README.md",
        "characters.zip": BUILD / "characters.zip",
        "licenses/eb-randomizer.txt": ROOT / "third_party/eb-randomizer/LICENSE",
        "licenses/eb-randomizer-credits.md": ROOT / "third_party/eb-randomizer/README.md",
        "licenses/tamp.txt": ROOT / "src/vendor/tamp/LICENSE",
        "licenses/ImGui.txt": ROOT / "port/unix/vendor/imgui/LICENSE.txt",
        "licenses/rcheevos.txt": ROOT / "port/unix/vendor/rcheevos/LICENSE",
        "licenses/LakeSnes.txt": ROOT / "src/vendor/lakesnes/LICENSE.txt",
    }
    # Use one toolchain for both the DLLs and their notices. A build tree
    # can still contain an older standalone SDL2 after an MSYS2 upgrade.
    runtime = args.ucrt / "bin"
    notices = args.ucrt / "share/licenses"
    dlls = ["SDL2.dll", "libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"]
    licenses = ["libgcc/COPYING3", "libgcc/COPYING.RUNTIME", "libwinpthread/COPYING"]
    if (notices / "sdl2-compat/LICENSE.txt").is_file():
        # sdl2-compat loads SDL3 dynamically, so inspecting the executable's
        # import table alone misses both SDL3 and its iconv dependency.
        dlls.extend(["SDL3.dll", "libiconv-2.dll"])
        licenses.extend(["sdl2-compat/LICENSE.txt", "SDL3/LICENSE.txt", "libiconv/COPYING.LIB"])
    else:
        licenses.append("SDL2/LICENSE.txt")
    for dll in dlls:
        files[dll] = runtime / dll
    if args.sdl3:
        # MSYS2's SDL3 is built without libusb, which SDL needs for its
        # Switch 2 controller driver. Ship our own build and libusb with it.
        if "SDL3.dll" not in files:
            parser.error("--sdl3 needs the sdl2-compat runtime")
        files["SDL3.dll"] = args.sdl3
        files["libusb-1.0.dll"] = runtime / "libusb-1.0.dll"
        licenses.append("libusb/COPYING")
    for name in licenses:
        files["licenses/" + name] = notices / name
    for source in files.values():
        if not source.is_file() or source.is_symlink():
            parser.error(f"Missing or linked release input: {source}")
    # An older one-profile helper has the same filename and passes ZIP
    # integrity checks, but rejects the launcher's two output paths.
    helper = files["saturnvalley-setup.exe"]
    try:
        probe = subprocess.run(  # noqa: S603
            [helper, "--help"], capture_output=True, timeout=60, check=False
        )
    except (OSError, subprocess.TimeoutExpired) as exc:
        parser.error(f"Cannot start setup helper {helper}: {exc}")
    if probe.returncode != 2 or b"ROM OUT [REDUX_OUT [--redux-only]]" not in probe.stderr:
        parser.error(
            f"Setup helper lacks dual-profile setup or repair support. Rebuild {helper} with tools/setup_tool/build.py"
        )
    if b"Redux patch: bundled" not in probe.stderr:
        parser.error(f"Setup helper has no Redux patch. Rebuild {helper} with tools/setup_tool/build.py --redux-bps")
    # The game compares this with the latest release, so a forgotten change
    # would tell every player to update to what they have.
    header = (ROOT / "port/unix/platform/sdl2_version.h").read_text()
    version = header.split('SV_VERSION "')[1].split('"')[0]
    if version.encode() not in files["SaturnValley.exe"].read_bytes():
        parser.error(f"The game was not built from this source: it is not version {version}")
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
    print(f"Verified {args.zip}, version {version} ({args.zip.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
