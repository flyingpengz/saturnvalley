# SaturnValley

**EarthBound, running natively on your PC.**

SaturnValley is a desktop port of EarthBound (SNES, 1995). It isn't an emulator:
the game's logic is C code compiled into a real Windows (or Linux) program, and
everything that belongs to Nintendo (graphics, music, maps, text) is read from
your own copy of the game the first time you start it. Nothing copyrighted ships
with SaturnValley.

The goal is the definitive way to play EarthBound on PC, with the original game
as the default and modern extras you can switch on.

## Planned features

| Feature | Status |
|---|---|
| Native Windows build, no emulator | ✅ Done |
| Game data built from your ROM on first launch | ✅ Done |
| Widescreen (16:9 and wider) | 🚧 In progress |
| In-game settings menu | ✅ Done |
| Mouse and keyboard, rebindable keys | ✅ Done |
| Gamepad support with matching button prompts (Xbox, PlayStation, Switch) | ✅ Done |
| Mod support (drop-in asset folders) | ✅ Done |
| Quality-of-life options, all off by default | 🚧 In progress |

## Playing

You need a ROM of **EarthBound (USA)** dumped from your own cartridge. It must be
the unmodified US release (SHA-1 `D67A8EF36EF616BC39306AA1B486E1BD3047815A`).
A copier header is fine.

On Windows, launch `SaturnValley.exe` (`earthbound.exe` in a development build)
and select your .sfc or .smc file in the first-launch dialog. Cancel to quit
without setting up the game. For automated setup, pass `--rom FILE`.
On Linux, put the ROM beside the executable before starting the game.

The first launch takes about a minute while `saturnvalley-setup.exe` builds the
game data from your ROM. It saves the result to
`%APPDATA%\SaturnValley\SaturnValley\assets.svpack` (on Linux,
`~/.local/share/SaturnValley/SaturnValley/`). After that the game starts
straight away. To rebuild the data, delete that file.

### Controls

| Key | Button | What it does |
|---|---|---|
| Arrow keys | D-Pad | Move, navigate menus |
| X | A | Confirm, talk, open the command menu |
| Z | B | Cancel, show HP/PP |
| S | X | Town map |
| A | Y | Open commands when Context action is enabled |
| Q | L | Check / talk |
| W | R | Bicycle bell |
| Enter | Start | Start (title screen) |
| Right Shift | Select | Same as B |
| Tab | | Fast-forward while held |
| Left Shift | Run | Walk faster on the overworld (turn on Run button in F1 > Enhancements) |

These are the default keys and controller buttons. Rebind them in the Controls tab of the F1 menu, and pick the button prompt style there (keyboard, Xbox, PlayStation, Switch, or auto). The game menus, battle target selection, text prompts and the naming keyboard also take the mouse. On the naming keyboard, type names with the PC keyboard. F1 opens the settings menu and pauses the game (F1 or Esc closes it). F11 or Alt+Enter
switches fullscreen. F6 and F7 save and load a quick state. F5 turns on debug
mode, F3 shows an FPS overlay, and F8/F9 dump screenshots and video memory to
`debug/`.

### Settings

The settings menu has video options (fullscreen, window size, scaling, aspect ratio, VSync, smooth camera). The Audio tab has the master volume. The Controls tab rebinds keys and controller buttons, and sets the button prompt style (keyboard, Xbox, PlayStation, Switch, or auto).

In **F1 > Enhancements**, Original (default) turns all eleven options off.
Enhanced enables Run button and Faster text. Redux-inspired enables all eleven. Older profiles keep their saved choices and start with new options off.
Other combinations show Custom. Changes apply immediately and persist under
`[gameplay]` in `settings.ini`.

- **Run button** lets you hold Left Shift or the left trigger to run.
- **Faster text** shows dialogue at once.
- **Context action** makes the overworld A action (keyboard X) talk to a
  person or check an object. With no target it opens the command menu.
  Y (keyboard A) opens commands directly. L still does a quick check.
- **Equip from Goods** lets the item holder equip compatible gear through
  Goods > Use. The previous item stays in the inventory.
- **Skip reminder calls** skips Dad's periodic two-hour break reminder.
  Story calls and calls you make are unaffected. A call already in progress
  finishes normally.
- **Expanded travel** adds Dusty Dunes to PSI Teleport once the game's
  destination flag is set. Normal PP costs and travel restrictions apply.
- **Battle party sprites** shows each playable member above their HP/PP
  box using the game's overworld graphics. Sprites follow the active box
  and hide when a menu would cover them.
- **Defender Guts** uses the defender's Guts for the chance to survive at 1 HP.
- **Enemy crying** adds 8 to the miss threshold on a 16-point roll for crying enemies and NPCs.
- **Brain Stone** protects its holder from losing concentration to distraction.
- **Speaker names** labels recognized characters in direct conversations.
  The title identifies the character you approached. It does not track
  speaker changes within a scene.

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

Build the setup tool, which needs Python through uv:

```sh
uv venv
uv pip install -e . pyinstaller
uv run --no-sync python tools/setup_tool/build.py --dest port/unix/build
```

Copy `SDL2.dll`, `SDL3.dll` and `libiconv-2.dll` from `C:\msys64\ucrt64\bin`
next to `earthbound.exe`, then add your ROM and run it.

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

See [LICENSE](LICENSE). It covers SaturnValley's own changes. The upstream
projects above keep their own terms.

## Package a Windows release

After building the UCRT64 runtime-assets Release configuration and copying the
runtime DLLs as above, run these commands from the repository root in PowerShell.
Use new paths for each release. Omit --play to produce only the ZIP.

    .\.venv\Scripts\python.exe tools/setup_tool/build.py --dest port/unix/build
    .\.venv\Scripts\python.exe tools/package_windows.py ..\SaturnValley-Windows-x64.zip --play D:\SaturnValley-Play

Test the extracted SaturnValley.exe with your own US ROM before publishing.
Upload only the generated ZIP. Never re-zip a played folder containing saves or game data.
