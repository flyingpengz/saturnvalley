<h1 align="center">SaturnValley</h1>

<p align="center">
  <b>EarthBound, rebuilt to run natively on Windows, Mac, Linux and Android.</b><br>
  In widescreen, with controller support, rewind, mods, a randomizer and a second game built in.
</p>

<p align="center">
  <a href="#download">Download</a> ·
  <a href="#two-games">Two games</a> ·
  <a href="#what-it-adds">What it adds</a> ·
  <a href="#controls">Controls</a> ·
  <a href="docs/playing.md">Player guide</a> ·
  <a href="#known-issues">Known issues</a>
</p>

<p align="center">
  <a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>
</p>

![Ness and his friends in Saturn Valley, in widescreen](docs/images/saturn-valley.png)

SaturnValley is a fan-made port of EarthBound, the 1995 Super Nintendo RPG. The game's code
has been rewritten in C, so it runs like any other program on your computer instead of
inside an emulator. That makes room for things the Super Nintendo couldn't do.

Anything that changes how the game plays starts switched off, so your first adventure is
the one from 1995, in widescreen.

**You need your own copy of EarthBound.** No ROM is included. SaturnValley builds the game
from yours the first time you start it.

*SaturnValley is unofficial. It is not affiliated with or endorsed by Nintendo.*

## Download

| System | File | Needs |
| --- | --- | --- |
| **Windows** | [SaturnValley-Windows-x64.zip](https://github.com/flyingpengz/saturnvalley/releases/latest/download/SaturnValley-Windows-x64.zip) | 64-bit Windows |
| **Mac, Apple silicon** | [SaturnValley-Mac-AppleSilicon-arm64.zip](https://github.com/flyingpengz/saturnvalley/releases/latest/download/SaturnValley-Mac-AppleSilicon-arm64.zip) | M1 or later, macOS 11 or later |
| **Mac, Intel** | [SaturnValley-Mac-Intel-x64.zip](https://github.com/flyingpengz/saturnvalley/releases/latest/download/SaturnValley-Mac-Intel-x64.zip) | macOS 11 or later |
| **Linux, Steam Deck** | [SaturnValley-Linux-x86_64.AppImage](https://github.com/flyingpengz/saturnvalley/releases/latest/download/SaturnValley-Linux-x86_64.AppImage) | A 64-bit system from 2022 or later, such as Ubuntu 22.04 |
| **Android** | [saturnvalley-android](https://github.com/flyingpengz/saturnvalley-android) | See its own page |

You also need an unmodified **EarthBound (USA)** ROM, as a `.sfc`, `.smc` or `.zip` file.

### Start playing

1. **Open SaturnValley.** Your system may warn you the first time, because it doesn't
   know who made the app:
   - **Windows:** extract the whole ZIP to a new folder and open `SaturnValley.exe`. If
     Windows says it protected your PC, click **More info**, then **Run anyway**.
   - **Mac:** drag the app to Applications, open it and click **Done**. Then go to
     **System Settings > Privacy & Security** and click **Open Anyway**.
   - **Linux:** right-click the file and allow it to run under **Properties >
     Permissions**, or use `chmod +x`. For a Steam Deck, see
     [how to add it to Game Mode](docs/playing.md#linux-and-steam-deck).
2. **Select your ROM.** Setup takes a few minutes and only happens once.
3. **Pick a game.** Press **F1** while you play to change any setting. On most Mac
   keyboards that is **Fn+F1**.

Coming from an older version? Read [how to keep your saves](docs/playing.md#upgrading) first.

## Two games

![The main menu, with EarthBound, Redux and Extra Modes](docs/images/main-menu.png)

SaturnValley builds both games from the same ROM. Each has its own saves, settings and mods.

### EarthBound

The original adventure, with its own script, art and music.

| Scaraba | Thunder and Storm |
| :-: | :-: |
| ![Ness and his friends at the market in Scaraba](docs/images/earthbound-scaraba.png) | ![Ness uses PSI Rockin on Thunder and Storm](docs/images/earthbound-battle.png) |

### MaternalBound Redux

[MaternalBound Redux](https://github.com/ShadowOne333/MaternalBound-Redux) is a fan-made
overhaul of EarthBound led by ShadowOne333. It has a rewritten script that is closer to
Mother 2, new and restored art, running, party members who show up in battle, and a long
list of bug fixes. There is nothing extra to download or patch.

| Fourside | Carbon Dog |
| :-: | :-: |
| ![The party in Fourside in MaternalBound Redux](docs/images/redux-fourside.png) | ![Ness stands behind his HP box in a Redux battle with Carbon Dog](docs/images/redux-battle.png) |

## What it adds

### See more of the world

<p align="center">
  <img src="docs/images/original-view.png" height="240" alt="Threed's circus tent in the original Super Nintendo view">
  <img src="docs/images/earthbound-threed.png" height="240" alt="The same spot in 16:9 widescreen, with more of the town in view">
  <br>
  <i>The same spot in the original view and in 16:9.</i>
</p>

- **Widescreen** in 16:9, 16:10, 18:10 or ultrawide. 4:3 and the original picture are there too.
- **Smooth camera**, if you want softer scrolling.
- **Screen effects** that look like an old TV, an arcade screen or a handheld, plus color
  looks and a miniature look.
- **Reduce flashing** softens sudden full-screen flashes.

### Play it your way

- **Keyboard, mouse and controllers.** Change any button. The game shows the right button
  pictures for Xbox, PlayStation, Switch or keyboard, and controllers rumble.
- **Rewind.** Hold a button to go back, through up to about 18 minutes of play.
- **Save states and backups.** Four slots, a quick save, and dated copies of your in-game saves.
- **Take your save with you** to another computer or to Android.
- **Small helpers.** A run button, faster text, fast-forward, one button to talk and check,
  and no more reminder calls from Dad.
- **Cheats**, for when you just want to look around.

| Settings, on F1 | The old TV look |
| :-: | :-: |
| ![The settings menu open over Twoson](docs/images/settings.png) | ![Onett on a curved old TV screen](docs/images/old-tv.jpg) |

### Play it again

- **Randomizer.** Shuffle items, enemies, stats, looks and music in either game, and share
  a code so a friend gets the same adventure. **Ancient Cave** turns the whole map into one
  maze. Ness and his friends can also look like any of 481 other characters.
- **Boss rush.** Fight the bosses back to back against the clock, or practice just one.
- **New Game Plus and hard mode.** Start over with your levels, your items or both, or make
  any game harder.

| Mr. Saturn leads a randomizer party | A boss rush |
| :-: | :-: |
| ![Mr. Saturn, Tenda, Bubble Monkey and Flying Man walk through Onett](docs/images/characters.png) | ![The Kraken waits as the first boss of eight](docs/images/boss-rush.png) |

### Collect everything

<img src="docs/images/enemy-book.png" width="400" align="right" alt="The enemy book, with some enemies still in shadow">

- **Museum.** Browse the characters, objects and battle art of both games, and play the music.
- **Enemy book.** Beat an enemy to see its stats, weak spots and what it drops.
- **Achievements** in original EarthBound, with a free
  [RetroAchievements](https://retroachievements.org) account.
- **Mods.** Drop a folder in, then turn it on in the game. To make your own, see the
  [modding guide](docs/modding.md).

<br clear="right">

## Controls

These are EarthBound's defaults. Change them in **F1 > Controls > Change buttons**.

| | Keyboard | Controller |
| --- | --- | --- |
| Move | Arrow keys or WASD | D-pad or left stick |
| Confirm, open commands | X | A |
| Cancel | Z | B |
| Talk or check | Q | L |
| Town map | C | X |
| Pause | Enter | Start |
| Fast-forward | Tab | Right trigger |
| Rewind | Hold R | Press and hold the right stick |
| Settings | F1 | Press the left stick, Guide, or Back + Start |
| Fullscreen | F11 | |
| Screenshot | F12 | Pick a button for it |

The [player guide](docs/playing.md) explains every control, setting, mode and cheat.

## Known issues

- **Nobody has played either game from start to finish yet.** The story was checked scene
  by scene. Save often, and keep more than one save.
- **Save states may not load after an update.** Save in the game before you upgrade.
- **Some systems need testers.** Nobody has tried a real Intel Mac or Steam Deck. The
  Switch 2 Pro Controller works over USB and Bluetooth, but other controllers have only
  been tested with simulated ones.
- **A Switch 2 controller works with one program at a time.** If yours isn't found, close
  Steam or start SaturnValley through Steam.

## Report a bug

[Open an issue](https://github.com/flyingpengz/saturnvalley/issues/new/choose) and tell us:

- your SaturnValley version, and which game you were playing
- where you were and what happened
- anything that shows it: a screenshot, your save file, or `crash-log.txt` if the game
  closed by itself ([where to find it](docs/playing.md#if-the-game-crashes))

Please don't attach your ROM or game data.

## Build it yourself

You don't need a ROM to build SaturnValley, only to play it. See the
[build guide](docs/building.md).

## Credits and thanks

SaturnValley exists because of the people below. Thank you all for sharing your work.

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
