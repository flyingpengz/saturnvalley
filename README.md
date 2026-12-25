# SaturnValley

**EarthBound and MaternalBound Redux, running natively on your PC.**

![SaturnValley's main menu, where you choose EarthBound or MaternalBound Redux](docs/images/main-menu.png)

SaturnValley is a native port of EarthBound, the 1995 Super Nintendo RPG. The
game code has been decompiled and rewritten in C, so it runs as a normal program
instead of inside an emulator. That makes room for widescreen, mods and other
modern extras, while the game itself still plays like the original.

You bring your own copy of EarthBound. SaturnValley builds both games from it the
first time you start. No ROM is included.

*This is an unofficial fan project. It is not affiliated with or endorsed by Nintendo.*

## Screenshots

| EarthBound | MaternalBound Redux |
| :-: | :-: |
| ![Ness and his friends in Twoson, in widescreen](docs/images/earthbound-twoson.png) | ![The party in Summers in MaternalBound Redux](docs/images/redux-summers.png) |
| ![An EarthBound battle in widescreen](docs/images/earthbound-battle.png) | ![A MaternalBound Redux battle, with Ness standing behind his HP box](docs/images/redux-battle.png) |
| **Museum** | **Cheats** |
| ![The Museum's page of party sprites](docs/images/museum.png) | ![The Cheats tab in the F1 menu](docs/images/cheats.png) |

## Features

- **Two games in one.** Choose EarthBound or MaternalBound Redux from the main
  menu. Each keeps its own saves, settings and mods.
- **Widescreen.** Play in 16:9, 16:10, 18:10, 4:3, ultrawide or the original SNES
  picture, with an optional smooth camera.
- **Screen effects.** An old TV, arcade or handheld look, curved glass, color
  looks and a miniature look. All are off by default.
- **Keyboard, mouse and controller.** Rebind everything, and see button prompts
  for Xbox, PlayStation, Switch or keyboard. Controllers rumble for big hits and
  earthquakes.
- **Save states.** Four slots and a quick save, alongside the game's own saves.
- **Rewind.** Hold a button to go back through up to about 18 minutes of play.
- **Achievements.** Earn them in original EarthBound with a free RetroAchievements account.
- **Save backups.** Dated copies of your in-game saves, and a menu to go back to one.
- **Moving saves.** Export your save and go on playing on another computer or on
  [Android](https://github.com/flyingpengz/saturnvalley-android).
- **Mods.** Drop a folder in, then turn mods on or off and set their order in the game.
- **Randomizer.** Shuffle items, enemies, stats, looks, battle backgrounds and music
  in either game, each as much as you like, and share a code so a friend can play
  the same adventure. The **Ancient Cave** turns the whole map into one maze.
  Ness and his friends can look like any of hundreds of other characters.
- **New Game Plus and hard mode.** Start over with your levels, your items or both
  against stronger enemies, or make any game harder.
- **Boss rush.** Fight the bosses of either game back to back against the clock,
  or practice one of them.
- **Museum.** Browse the characters, objects and battle art of both games, fill the
  enemy book by beating its enemies, and play the music.
- **Optional extras.** A run button, faster text, fast-forward, one-button talk
  and check, and no more reminder calls from Dad.
- **Cheats.** Infinite HP and PP, walk through walls, no wild enemies, extra EXP,
  money and any item. All are off by default.
- **Comfort settings.** Reduce flashing, mute or pause in the background, pause with
  Start and keep the music on during fast-forward.

## MaternalBound Redux

[MaternalBound Redux](https://github.com/ShadowOne333/MaternalBound-Redux) is a
fan-made overhaul of EarthBound led by ShadowOne333. It has a rewritten script,
new and restored art, running, party members shown in battle, and a long list
of bug fixes.

SaturnValley runs it natively, next to the original game. Setup prepares it for
you, so there is nothing else to download or patch. If you enjoy it, please visit
the [original project](https://github.com/ShadowOne333/MaternalBound-Redux).

## Quick start

You need your own **EarthBound (USA)** ROM, unmodified, as a `.sfc` or `.smc` file.

### Windows

1. Download [SaturnValley-Windows-x64.zip](https://github.com/flyingpengz/saturnvalley/releases/latest/download/SaturnValley-Windows-x64.zip) and extract all of it to a new folder.
2. Open `SaturnValley.exe`. If Windows says it protected your PC, click **More info**, then **Run anyway**. It says that about new apps from makers it doesn't know.
3. Select your ROM. Setup takes a few minutes, once.
4. Pick a game and play. Press **F1** at any time for settings.

Upgrading from an older version? Read [how to keep your saves](docs/playing.md#upgrading) first.

### Mac

1. Download the ZIP for your Mac: [Apple silicon](https://github.com/flyingpengz/saturnvalley/releases/latest/download/SaturnValley-Mac-AppleSilicon.zip) (M1 and later) or [Intel](https://github.com/flyingpengz/saturnvalley/releases/latest/download/SaturnValley-Mac-Intel.zip). It needs macOS 11 or later.
2. Drag SaturnValley to Applications and open it. macOS blocks it the first time. Click **Done**.
3. Open **System Settings > Privacy & Security** and click **Open Anyway** next to SaturnValley. You only do this once.
4. Select your ROM, pick a game and play. Settings are **Fn+F1** on most Mac keyboards.

### Linux

1. Download [SaturnValley-Linux-x86_64.AppImage](https://github.com/flyingpengz/saturnvalley/releases/latest/download/SaturnValley-Linux-x86_64.AppImage). It needs a 64-bit PC with a system from 2022 or later, such as Ubuntu 22.04.
2. Allow it to run: right-click it, then **Properties > Permissions**, or use `chmod +x`.
3. Open it, select your ROM, pick a game and play.

On a Steam Deck, see [how to add it to Game Mode](docs/playing.md#linux-and-steam-deck).

### Android

The Android version has its own page:
[saturnvalley-android](https://github.com/flyingpengz/saturnvalley-android).

## Controls

| | Keyboard | Controller |
| --- | --- | --- |
| Move | Arrow keys or WASD | D-pad or left stick |
| Confirm, talk, commands | X | A |
| Cancel | Z | B |
| Town map | C | X |
| Quick check or talk | Q | L |
| Pause | Enter | Start |
| Fast-forward | Tab | Right trigger |
| Rewind | Hold R | Hold right stick (press) |
| Settings | F1 | Left stick (press), Guide, or Back + Start |
| Screenshot | F12 | Choose in **F1 > Controls > Change buttons** |

These are EarthBound's defaults. The Switch 2 Pro Controller has been tested over
USB and Bluetooth. Xbox, PlayStation and other Switch controllers are supported,
but have only been tested with simulated ones.

The [player guide](docs/playing.md) covers every control, setting and cheat.
To make a mod, see the [modding guide](docs/modding.md).

## Known issues

- Neither game has been played from start to finish by hand yet. The story has been
  checked in separate scenes. Save often, and keep more than one save.
- Nobody has tried SaturnValley on a real Intel Mac or Steam Deck yet.
- Save states may not work after an update. Save in the game before upgrading.
- A Switch 2 controller only works with one program at a time. If yours isn't
  found, close Steam or start SaturnValley through Steam.

## Roadmap

- [x] EarthBound on Windows
- [x] MaternalBound Redux
- [x] Main menu, Museum and Cheats
- [x] Mac and Linux
- [x] Randomizer
- [ ] Full playthroughs of both games

## Report a bug

[Open an issue](https://github.com/flyingpengz/saturnvalley/issues/new/choose) and include:

- your SaturnValley version, and which game you were playing
- where you were and what happened
- a screenshot, and your save file if you can share it
- if the game closed by itself, `crash-log.txt` from the settings folder
  ([where to find it](docs/playing.md#if-the-game-crashes))

Please don't attach your ROM or game data.

## Building from source

See the [build guide](docs/building.md).

## Credits and thanks

SaturnValley exists because of the people below. A huge thank you to all of them
for sharing their work.

**The game**

- [BrianPugh/earthbound](https://github.com/BrianPugh/earthbound): the C version
  of EarthBound that SaturnValley is built on. Thank you to Brian Pugh, Sean
  Staggs and CJ.
- [Herringway/ebsrc](https://github.com/Herringway/ebsrc): the EarthBound
  disassembly behind that C version. Thank you to Herringway, PhoenixBound,
  Cooper Harasyn, Anonymous941 and lilliththecreative.

**MaternalBound Redux**

- [MaternalBound Redux](https://github.com/ShadowOne333/MaternalBound-Redux) by
  ShadowOne333, with work by TragicManner, D-Man, H.S, PhoenixBound, Karmageddon,
  DarkSamus993, Herringway, Howisthisaname, Conn, Miles, Vittorio, Jamsilva, Crav
  and Rickstie. The project's [full credits](third_party/MaternalBound-Redux/README.md#credits)
  say what each person did.

**Randomizer**

- [eb-randomizer](https://github.com/stochaztic/eb-randomizer) by stochaztic, and the
  artists of its characters: the randomizer's options are inspired by it, and its
  characters come with SaturnValley ([credits](third_party/eb-randomizer/README.md))

**Libraries and tools**

- [LakeSnes](https://github.com/angelo-wf/LakeSnes) by angelo_wf: SNES sound
- [SDL](https://github.com/libsdl-org/SDL): video, audio and controllers
- [Dear ImGui](https://github.com/ocornut/imgui) by Omar Cornut: menus
- [rcheevos](https://github.com/RetroAchievements/rcheevos) by RetroAchievements: achievements
- [tamp](https://github.com/BrianPugh/tamp) by Brian Pugh: save state compression
- [incbin](https://github.com/graphitemaster/incbin) by Dale Weiler: embedding data
- [libusb](https://github.com/libusb/libusb): Switch 2 controller support
- [CoilSnake](https://github.com/pk-hack/CoilSnake) and
  [Asar](https://github.com/RPGHacker/asar): used to check the Redux port against
  the original

And thank you to Shigesato Itoi, APE, HAL Laboratory and Nintendo for EarthBound.

## License

The [LICENSE](LICENSE) file (GPLv3) covers SaturnValley's own changes. Work from the
projects above belongs to its authors and stays under their terms.

EarthBound is © Nintendo, APE and HAL Laboratory. Please buy the game.
