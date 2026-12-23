# SaturnValley

**EarthBound, running natively on Windows and Android.**

SaturnValley uses a native C engine. First launch builds game data offline
from your own unmodified US EarthBound ROM. No ROM or save is included.

## [Android v0.5.1 release notes](https://github.com/flyingpengz/saturnvalley/releases/tag/v0.5.1)

**New in 0.5.1** — Android now has MaternalBound Redux, the main menu,
Museum, Cheats and Change Game, with redrawn touch controls for foldables.
A second screen shows party HP and PP, the Town Map once acquired, and
shortcuts for Goods, States, Run, fast-forward and settings. Set it under
**F1 > Video > Dual screen**. It is meant to turn on by itself for a new
install on the AYN Thor and is Off elsewhere.

This version has not been run on an Android device yet.
[Display requirements and controls](port/android/README.md)

### Android preview

Install [SaturnValley-Android.apk](https://github.com/flyingpengz/saturnvalley/releases/download/v0.5.1/SaturnValley-Android.apk)
on Android 9 or newer (ARM64 or x86_64) with an up-to-date Android System WebView.
Tap **Select EarthBound ROM**, choose your US EarthBound `.sfc` or `.smc`, and keep the app
open for a few minutes. Setup runs directly on the device and prepares both
games. Saves live inside the app. Install updates over the existing app since
uninstalling or clearing app data removes your saves. Going back to an older
version means uninstalling.

Play in landscape. On near-square foldable displays the controls sit below
the game. Tap **Menu** for settings. Connect an Android-compatible controller
over USB or Bluetooth and press a button to hide touch controls. Click the
right stick for settings. Tap the screen or disconnect to restore touch controls.

[Android build instructions](port/android/README.md)

### Windows v0.5.0

Extract [SaturnValley-Windows-x64.zip](https://github.com/flyingpengz/saturnvalley/releases/download/v0.5.0/SaturnValley-Windows-x64.zip)
and launch `SaturnValley.exe`. Windows includes MaternalBound Redux.

**Upgrading on Windows?** Save in game, close SaturnValley and back up
`earthbound.srm` from your launch folder. Extract the ZIP into a new folder
and copy your save there. On Windows, the first in-game save of each session
keeps the previous save as `earthbound.srm.bak`. Manual and quick states can be
incompatible across versions.

### Setup and repair

Choose **Select EarthBound ROM** to browse for your unmodified US .sfc or
.smc file. On Windows you can also drop the file onto the setup window.
Keep the app open while it prepares the game locally. Setup runs automatically
when required and skips future launches once the data is ready.

To rebuild game data manually, save in game first. Open **F1 > States >
Setup & Repair** and confirm leaving the game. If your existing data is
usable, press Esc on Windows or choose Continue on Android to keep it.
Setup leaves your ROM and saves unchanged.

### Windows features

- **Native Windows build** with first-launch setup that extracts game data from your own ROM.
- **In-game F1 menu** with video, audio, controls, enhancements, cheats, save states and mod settings.
- **Mouse, keyboard and gamepad support** with rebindable controls and Xbox, PlayStation and Switch prompts.
- **Drop-in asset mods** loaded from folders.
- **Optional [enhancements](#settings)**: Run button, Faster text, Context
  action and Skip reminder calls are off by default, so EarthBound plays like
  the original. Start pauses is on, since the game has no other use for Start.

Widescreen support is available and still in progress. The MaternalBound Redux
port runs on Windows and awaits a full playthrough.

## Choose your game at startup on Windows

On Windows, choose **EarthBound** or **MaternalBound Redux**. MaternalBound Redux is a built-in game: setup prepares both games
automatically from your original EarthBound ROM, with no Redux download or
patch import. Move with the arrow keys and press
Enter, use the controller D-pad or stick and A, or click an entry.

**What's the difference?** under the two games compares them. **Museum** shows the
characters, objects and battle art of both games and plays their music.

Open **Options** on the selector to reduce motion, enable high contrast,
or turn menu music and navigation sounds on or off. These settings
save immediately. The selector uses the theme from Ness's house and sound effects
from your game data. F1 > Audio also controls these sounds and master volume.

**Remember my choice** skips the selector on future launches. Save your game
before using **F1 > Video > Change Game**. Confirm Restart to return to the
selector once, even with a remembered choice. Cancel keeps the game running.
To see the selector on every launch, turn off Skip game selector in F1 > Video.

### Built-in Redux setup

This native port of [MaternalBound Redux](https://github.com/ShadowOne333/MaternalBound-Redux)
has its story, maps, graphics, music and gameplay changes. It was checked scene
by scene. A full playthrough is still to come.

Versions before 0.4.0 had a preview with EarthBound's story and maps. An
installed preview keeps working and says (Preview) on the selector. **F1 >
States > Setup & Repair** in EarthBound replaces it with the new version and keeps
the old data and save as `assets-preview.svpack` and `redux-preview.srm`. After
upgrading from 0.4.0, run it once to add the Redux art new in 0.4.1.

Player setup prepares both EarthBound and Redux from the original EarthBound
ROM and the bundled upstream Redux patch. Windows
players upgrading an existing installation can select the same ROM to repair
missing or outdated Redux data. Cancel to continue with EarthBound.
No separate download or patch selection is needed. The internal builder
(`ebtools.redux_preview`) remains for development and accuracy tests only.

Each game has independent settings, mods, saves, snapshots, quick states and
game data. Only the launch destination is shared. Start normally to use the
selector, or use `--game redux` for direct testing. Custom save, mod, pack and
ROM paths disable switching to Redux. Headless runs still default to
EarthBound.

## Development roadmap

> **Goal: polished, authentic EarthBound.** The finish line is a complete Windows
> playthrough from a new game through the credits, with stable widescreen scenes
> and saves that survive a restart. The optional [F1 enhancements](#settings) stay
> off by default (Start pauses is the one exception). MaternalBound Redux has its own compatibility checks.

### Done so far

- [x] Menus and windows no longer shift the picture, with Smooth Camera on or off
- [x] Optional extras cut to four: run button, faster text, overworld action button, skip Dad's calls
- [x] Mouse support in menus, shops, battles and targeting (right-click backs out, pointer hides when idle)
- [x] Menu and camera alignment tested at all six screen sizes, including shops, phone calls, Escargo Express, bike dismount and Teleport
- [x] PSI clicks show and charge the right PP cost
- [x] Optional Reduce flashing setting (F1 > Video)
- [x] Safer Windows saves with a backup, quick save notices, start-up error messages, window stays on its monitor
- [x] Mute in background (F1 > Audio)
- [x] Controllers listed in the Controls tab, 8-way stick, Switch 2 Pro detected with a custom SDL build
- [x] Start pauses the game, Quit Game in F1 and the game selector, WASD movement by default

### Polish, in order

| | Step | What it covers | Status |
| :-: | --- | --- | :-: |
| 1 | **Widescreen and effects** | Screen edges, cutscenes, battle effects, teleport transitions, the ending and credits checked at all six sizes with the 36 story saves. Reduce flashing setting done. | ✅ Done |
| 2 | **Story playthrough** | Story scripts from every save run at all six sizes without crashes. Left: a hands-on Windows playthrough to the credits. | 🔨 In progress |
| 3 | **Windows usability** | Startup error boxes, window stays on its monitor, 60 FPS on high refresh rates. Checked on a real PC: display scaling at 125% and 150%, a second monitor and waking from sleep. | ✅ Done |
| 4 | **Saves** | Safer Windows saves with a per-session backup, quick save notices, quick saves load at any screen size. | ✅ Done |
| 5 | **Audio** | Original music and its original balance. Master volume (100% is the SNES level +6 dB) and Mute in background. | ✅ Done |
| 6 | **Release checks** | Long sessions, performance, mods, clean setup, repair and upgrades checked for v0.2.8. | ✅ Done |
| 7 | **Controllers** | Switch 2 Pro tested wired and over Bluetooth: game selector, F1 menu (D-pad and stick, Nintendo A/B), gameplay, Start pause. Software pads cover Xbox, PlayStation and Switch prompts, remapping and reconnecting. Left, optional: profiles and vibration. | ✅ Done |

### Phase 2 — Native MaternalBound Redux

Stages A to E are done on Windows, apart from optional soundtrack packs. A full
playthrough is the main check left. The port shares the startup selector and
native engine and has separate saves. EarthBound keeps its own settings
and gameplay. Android support for Redux will follow Windows validation.

| Stage | Planned work |
| --- | --- |
| A. Foundation | Pin a reference build, compare the preview and expand the asset importer. |
| B. World and story | Connect dialogue, NPCs, maps, shops and story progression. |
| C. Graphics | Restore title screens, sprites, menus and battle effects. |
| D. Gameplay | Match movement, stamina, inventory, PSI, combat and teleportation. |
| E. Audio | Verify music and sound effects, then support optional soundtrack packs. |
| F. Validation | Test a full playthrough, save compatibility, setup, repair and upgrades. |

See the [Redux development plan](redux.md) for milestones and test coverage.

### Other plans

- **Randomizer** - planned
- **Multiplayer** - probably not, but we'll try

## Playing

You need a ROM of **EarthBound (USA)** dumped from your own cartridge. It must be
the unmodified US release (SHA-1 `D67A8EF36EF616BC39306AA1B486E1BD3047815A`).
A copier header is fine.

On Windows, launch `SaturnValley.exe` (`earthbound.exe` in a development build)
and select your .sfc or .smc file in the first-launch dialog. Cancel to quit
without setting up the game. For automated setup, pass `--rom FILE`.
On Linux, put the ROM beside the executable before starting the game.

The first launch takes about a minute while `saturnvalley-setup.exe` builds the
game data for both EarthBound and MaternalBound Redux from your ROM. It saves
the EarthBound data to `%APPDATA%\SaturnValley\SaturnValley\assets.svpack` and
the Redux data to `%APPDATA%\SaturnValley\MaternalBoundRedux\assets.svpack`
(on Linux, under `~/.local/share/SaturnValley/`). After that the game starts
straight away. To rebuild the data, delete those files.

### Controls

| Key | Button | What it does |
|---|---|---|
| Arrow keys or WASD | D-Pad | Move, navigate menus |
| X | A | Confirm, talk, open the command menu |
| Z | B | Cancel, show HP/PP |
| C | X | Town map |
| V | Y | Open commands when Context action is enabled. Run in Redux |
| Q | L | Check / talk |
| E | R | Bicycle bell |
| Enter | Start | Start (title screen); pauses and resumes while playing |
| Right Shift | Select | Same as B |
| Tab | Right trigger | Toggle fast-forward. Android also has an FF button. |
| Left Shift | Run | Walk faster on the overworld (turn on Run button in F1 > Enhancements) |

These are the default keys and controller buttons. Rebind them in the Controls tab of the F1 menu, and pick the button prompt style there (keyboard, Xbox, PlayStation, Switch, or auto). The game menus, battle target selection, text prompts and the naming keyboard also take the mouse: left-click picks, and right-click works as B to back out. On the naming keyboard, type names with the PC keyboard. F1 opens the settings menu and pauses the game (F1 or Esc closes it). F11 or Alt+Enter
switches fullscreen. F1 > States offers four manual slots with local save times.
Choose Save or Load on a slot. Confirm before overwriting a state or loading
over your current session. F6 and F7 use a separate quick state. F5 turns on debug
mode, F3 shows an FPS overlay, and F8/F9 dump screenshots and video memory to
`debug/`.

### Settings

The settings menu has video options (fullscreen, window size, scaling, aspect ratio, VSync, smooth camera, reduce flashing). **Reduce flashing** (off by default) softens sudden full-screen flashes, such as the title screen, battles and PSI, by limiting how fast the overall brightness can change. It only changes what is drawn, not the game. The Audio tab has the master volume and **Mute in background** (off by default), which silences the game while another window has focus. The Controls tab rebinds keys and controller buttons, and sets the button prompt style (keyboard, Xbox, PlayStation, Switch, or auto).

**F1 > Enhancements** has optional conveniences for EarthBound. All but Start
pauses are off by default, which plays like the original. Changes apply immediately and
persist under `[gameplay]` in `settings.ini`.

MaternalBound Redux leaves out Run button and Context action, because it has its
own: hold Y (keyboard V) to run, and A talks and checks.

- **Run button** defaults to Off. Choose Hold or Toggle in F1 > Enhancements.
  Use Left Shift, the left trigger, or RUN on Android. Toggle keeps you running
  until the next press. The game remembers the setting between sessions.
- **Fast Forward** appears in the upper right while fast-forward is active.
- **Faster text** shows dialogue at once.
- **Context action** makes the overworld A action (keyboard X) talk to a
  person or check an object. With no target it opens the command menu.
  Y (keyboard V) opens commands directly. L still does a quick check.
- **Skip reminder calls** skips Dad's periodic two-hour break reminder.
  Story calls and calls you make are unaffected. A call already in progress
  finishes normally.
- **Start pauses** (on by default) freezes the game with a Paused banner;
  Start again resumes. The SNES game has no use for Start once you are
  playing, so this changes nothing else.

**F1 > Cheats** works in EarthBound and MaternalBound Redux. Everything there is
off by default.

- **Infinite HP** and **Infinite PP** keep the party topped up, in and out of battle.
  Someone already unconscious still needs reviving.
- **Walk through walls** lets you cross walls, water and people. Doors still work.
  Step back onto open ground before you turn it off, or you will be stuck in the wall.
- **No wild enemies** stops roaming enemies from appearing or starting a fight.
  Story battles still happen.
- **Battle EXP** gives 2x, 4x or 8x experience.
- **Add $1,000** puts money in your wallet.
- **Give item** lists every item in groups such as Weapons, Food and Key items.
  Left and Right change the group, and typing a name searches them all.

The aspect ratio sets how
much of the world you see: Original (256x224, the SNES picture), 4:3 (320x240),
16:10 (384x240), 16:9 (400x224, the default) Ultrawide (496x224) or Wide (432x240). A new
aspect ratio takes effect at the next door or map change. Changes apply at once and are saved to
`settings.ini` in the same folder as the asset pack
(`%APPDATA%\SaturnValley\SaturnValley` on Windows). Delete that file to go back
to the defaults. The menu works with the keyboard (arrows, Enter or Space, Esc),
the mouse, or a controller (Guide, or Back+Start, opens it).

### Mods

Open F1 and choose Mods. Select a name to view details, then choose Move
earlier or Move later to change priority. Click On or Off, or use Left and
Right on a focused row. Choose Restart Game to apply. Save your progress first. The game reopens
with the same launch options and save path. A ! marks conflicts or skipped files.

Put mod folders in the `mods` folder next to `settings.ini`
(`%APPDATA%\SaturnValley\SaturnValley\mods` on Windows,
`~/.local/share/SaturnValley/SaturnValley/mods` on Linux). Each folder is one mod.
Inside a mod, put an asset file under the same path it has in
`src/data/runtime/asset_list.txt`. For example,
`mods/my-mod/US/data/file_select_text_start_new_game.bin` replaces the
"Start New Game" text. The game uses the mod's file instead of the one from the
pack. If two mods replace the same file, the mod whose folder name comes later
in the saved load order wins. New folders load last in case-insensitive
alphabetical order. Use --no-mods to skip all mods for one launch.
See [the modding guide](docs/modding.md) for manifests and an example. A file whose path is not an asset path is skipped
with a message in the console. The files are the compiled files the game loads
(what `ebtools pack` writes), not the JSON or YAML sources. Use `--mods DIR` to
use another mods folder. Mods need the runtime asset build (the desktop
default); a build with embedded assets ignores them.

## Building from source

The build doesn't need the ROM. You only need it to play.

### Windows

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

### Developer inputs for building the setup tool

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

### Linux

Install a C compiler, CMake, Ninja, pkg-config and the SDL2 development package,
then run the same `cmake` commands. If there's no `saturnvalley-setup` next to
the game, it runs `ebtools build-pack` from your `PATH` instead (install it with
`uv pip install -e .`).

### Useful options

- The frame size is chosen at runtime (the aspect-ratio setting), up to
496x240. `-DEB_VIEWPORT_WIDTH` and `-DEB_VIEWPORT_HEIGHT` set the size a
headless run uses (default 400x224, 16:9: the original 256x224 picture with
side gutters), and `--viewport WxH` overrides it for one run. Any size works
that is a multiple of 16 px beyond 256x224, up to 496x240.
`-DEB_RUNTIME_VIEWPORT=OFF` fixes the size at compile time instead.
- `--rom FILE` and `--pack FILE` choose the ROM and the game-data file.
- `--mods DIR` uses DIR for mod folders instead of `mods` in the settings folder.
- `--headless --input FILE` plays a scripted input file without a window and
  saves screenshots, for automated testing (see `playtest/README.md`).
- `-DEB_RUNTIME_ASSETS=OFF` builds the game data into the executable instead.
  That needs the assets extracted first (`uv run ebtools extract`).

For how the code is laid out, how assets flow from the ROM into the game, and
the rules for changing game logic, read the guides in [docs/](docs/).

## How it works

- `src/` is the whole game, rewritten in portable C: battle, overworld, text,
  menus, and a software version of the SNES graphics and sound chips.
- `port/unix/` is the desktop front end, built on SDL.
- `ebtools/` reads the ROM and turns its data into the files the game loads.
- `asm/` is a full disassembly of the original game, used as the reference the C
  code is checked against.

## Credits

SaturnValley is built on the work of others:

- [BrianPugh/earthbound](https://github.com/BrianPugh/earthbound), the C
  reimplementation of EarthBound that SaturnValley started from.
- [Herringway/ebsrc](https://github.com/Herringway/ebsrc), the EarthBound
  disassembly it grew out of, and its contributors.
- [LakeSnes](https://github.com/angelo-wf/LakeSnes) (MIT) for SNES audio
  emulation, and [tamp](https://github.com/BrianPugh/tamp) (Apache-2.0) for
  save-state compression.

EarthBound is © Nintendo, APE and HAL Laboratory. SaturnValley isn't affiliated
with or endorsed by Nintendo. Please buy the game.

## License

SaturnValley is licensed under the GNU General Public License v3. See
[LICENSE](LICENSE). Bundled third-party components keep their own licenses,
including MaternalBound Redux under the GPLv3 (credits and license are in
`third_party/MaternalBound-Redux`), ImGui (MIT), LakeSnes (MIT) and tamp
(Apache-2.0). Full credits for MaternalBound Redux and its contributors will
be listed in this README for the 1.0 release.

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
Keep these builds private pending the [distribution review](DISTRIBUTION.md).
Never re-zip a played folder containing saves or game data.
