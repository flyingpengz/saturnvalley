# Building SaturnValley

The build doesn't need the ROM. You only need it to play.

## Windows

Install [MSYS2](https://www.msys2.org/), [Git](https://git-scm.com/) and
[uv](https://docs.astral.sh/uv/). Then, in an MSYS2 **UCRT64** shell:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
    mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-SDL2

git clone https://github.com/flyingpengz/saturnvalley.git
cd saturnvalley
git submodule update --init

cmake -S port/unix -B port/unix/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DEB_VIEWPORT_WIDTH=400 -DEB_VIEWPORT_HEIGHT=224
cmake --build port/unix/build
```

Or let `tools/setup-windows.ps1` do all of this: it installs the tools, clones the
repo, and builds the game and its setup tool.

## Developer inputs for building the setup tool

Players only need their original ROM. Developers freezing a new setup tool
need verified reference packs for both profiles. The build reads the default
profile locations or accepts explicit `--base-pack PATH --redux-pack PATH`.
It computes copy ranges and edits, verifies reconstruction against pinned
SHA-256 hashes and embeds only the update. Keep reference inputs private.

Pass `--redux-bps Patches/MaternalBound-Redux.bps` from the upstream checkout at
ee106660 as well. Without it the tool can only build the old preview, and
`tools/package_windows.py` refuses to package it.

For the pinned preview, use the IPS inside `MaternalBound.Redux.Backup.zip`
from the [upstream v1.1 release](https://github.com/ShadowOne333/MaternalBound-Redux/releases/tag/v1.1).
Its SHA-256 must match `BUILTIN_IPS_SHA256` in `ebtools/redux_preview.py`.
The standalone IPS on that release produces a different image. Keep both
the patch and generated packs out of Git.

To bootstrap reference packs locally with the supported developer IPS, use
`ebtools build-pack ROM BASE.svpack` followed by
`python -m ebtools.redux_preview ROM PRIVATE.ips BASE.svpack REDUX.svpack`.
Use fresh output paths. See `ebtools/redux_preview.py` for pinned hashes.
The unfrozen development fallback uses the private reference IPS under
`third_party/MaternalBound-Redux` or a local `redux.svdelta`.

Build the setup tool with Python through uv:

```sh
uv venv
uv pip install -e . pyinstaller
uv run --no-sync python tools/setup_tool/build.py --dest port/unix/build
```

For Windows builds launched outside UCRT64, copy the runtime DLLs next to
`earthbound.exe`. Run this from the repository root in the UCRT64 shell.

```sh
cp /ucrt64/bin/{SDL2,libgcc_s_seh-1,libstdc++-6,libwinpthread-1}.dll port/unix/build/
if [ -f /ucrt64/share/licenses/sdl2-compat/LICENSE.txt ]; then
    cp /ucrt64/bin/{SDL3,libiconv-2}.dll port/unix/build/
fi
```

## Linux

Install a C compiler, CMake, Ninja, pkg-config and the SDL2 development package,
then run the same `cmake` commands. If there's no `saturnvalley-setup` next to
the game, it runs `ebtools build-pack` from your `PATH` instead (install it with
`uv pip install -e .`).

## macOS

Install the Xcode command line tools and `brew install cmake ninja pkgconf sdl2`,
then run the same `cmake` commands.

## Set the version

Before packaging a release, change `SV_VERSION` and
`SV_VERSION_NAME` in
`port/unix/platform/sdl2_version.h`. The game compares it with the latest release on
GitHub to tell players about a new one, so tag the release `v` plus that number.

## RecompLauncher

`recomplauncher.json` tells [RecompLauncher](https://recomplauncher.com) how to set up and start
the game. Both packaging scripts put it in every download. When a setting, a save file or
an option it names changes, change it there too: `tests/test_recomplauncher.py` checks
them. The format is described in
[its guide](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md).
Keep the ids in `games`: players' saves and play time belong to them.

## Package for Linux or macOS

    tools/package_unix.sh 0.6.0 out

This builds SDL (with Switch 2 controller support), the game and the setup tool
from pinned sources in `build/package`, then writes an AppImage or a zipped Mac
app. It needs no ROM. It needs uv, CMake, Ninja and, on Linux, `mksquashfs` and
the development packages listed in `.github/workflows/packages.yml`. Run it on
Ubuntu 22.04 with `CC=clang CXX=clang++`, because an AppImage only runs on
systems at least as new as the one that built it.

On a Mac, `bash tools/build_mac.sh` gets those tools itself and then runs the
same script, once for Apple silicon and once for Intel. It needs an Apple silicon
Mac with Apple's command line tools and, for the Intel app, Rosetta.

The **Packages** workflow does both on GitHub. Start it by hand from the Actions
tab. The Mac app is signed without an Apple identity, so players have to allow
it once.

## Useful options

- The frame size is chosen at runtime (the aspect-ratio setting), up to
496x240. `-DEB_VIEWPORT_WIDTH` and `-DEB_VIEWPORT_HEIGHT` set the size a
headless run uses (default 400x224, 16:9: the original 256x224 picture with
side gutters), and `--viewport WxH` overrides it for one run. Any size works
that is a multiple of 16 px beyond 256x224, up to 496x240.
`-DEB_RUNTIME_VIEWPORT=OFF` fixes the size at compile time instead.
- `--rom FILE` and `--pack FILE` choose the ROM and the game-data file.
- `--data DIR` keeps everything the game writes in DIR: saves, settings, mods, game data
  and logs. RecompLauncher sets the same thing with `RECOMPLAUNCHER_DATA`.
- `--prepare --rom FILE` builds the data for both games without a window, prints
  `progress 0.4 Text` lines and exits. When the data is up to date it only says so.
- `--mods DIR` uses DIR for mod folders instead of `mods` in the settings folder.
- `--headless --input FILE` plays a scripted input file without a window and
  saves screenshots, for automated testing (see `playtest/README.md`).
- `-DEB_RUNTIME_ASSETS=OFF` builds the game data into the executable instead.
  That needs the assets extracted first (`uv run ebtools extract`).

For how the code is laid out, how assets flow from the ROM into the game, and
the rules for changing game logic, read the guides in [docs/](.).

## How it works

- `src/` is the whole game, rewritten in portable C: battle, overworld, text,
  menus, and a software version of the SNES graphics and sound chips.
- `port/unix/` is the desktop front end, built on SDL.
- `ebtools/` reads the ROM and turns its data into the files the game loads.

## Package a Windows release

After building the UCRT64 runtime-assets Release configuration, run these
commands from the repository root in PowerShell. The packager reads DLLs
and their notices from the same UCRT64 installation. Pass `--ucrt PATH`
to the packager if your installation is outside `C:\msys64\ucrt64`.
Use new paths for each release. Omit --play to produce only the ZIP.

    .\.venv\Scripts\python.exe tools/setup_tool/build.py --dest port/unix/build
    .\.venv\Scripts\python.exe tools/package_windows.py ..\SaturnValley-Windows-x64.zip --play D:\SaturnValley-Play

For Switch 2 controllers, build SDL3 with libusb first (MSYS2's SDL3 leaves
out SDL's Switch 2 driver) and pass it to the packager. From a UCRT64 shell:
`pacman -S --needed mingw-w64-ucrt-x86_64-libusb`, then `tools/build-sdl3.sh`,
then add `--sdl3 deps/SDL/build/SDL3.dll` to the packager command. Only one
program can use a Switch 2 controller at a time. If Steam is running, quit it
or launch the game through Steam, which then presents the controller as an
Xbox-style pad.

Test the extracted SaturnValley.exe with your own US ROM before publishing.
Attach the matching Redux source (the upstream checkout at `ee106660`) to any release
that includes Redux data. Its GPLv3 license requires it.
Never re-zip a played folder containing saves or game data.
