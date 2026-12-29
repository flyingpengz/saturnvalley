# Playing SaturnValley

The full guide to setup, saves, controls, settings and mods. For the short version, see the [README](../README.md).

## Upgrading

Save in game and close SaturnValley first. Save states often don't load in another
version. Those from before 0.8.0 don't load in 0.8.0, so use an in-game save.

- **Windows, to 0.7.0 or later:** extract the ZIP into a new folder beside
  the old one and start it. Your EarthBound save is copied from the old folder to
  the settings folder, where it stays from then on. If your save isn't there, close
  the game, copy `earthbound.srm` from the old folder next to `SaturnValley.exe`
  and start it again. The old folder is left as it was.
- **Windows, to 0.6.1 or earlier:** copy `earthbound.srm` from the old folder to
  the new one yourself.
- **Mac and Linux:** replace the old app or AppImage. Nothing else moves.

Your Redux save, settings and mods are always kept.

Since 0.7.0, SaturnValley tells you when there is a new version, on the main menu
and in **F1 > More**. Choosing it opens the download page. It asks GitHub at most
once a day, sends nothing about you and installs nothing. Turn off **Check for
updates** in **F1 > More** to stop it. Copies built from the source don't check.

## Where your saves are

| | EarthBound and settings | Redux |
|---|---|---|
| Windows | `%APPDATA%\SaturnValley\SaturnValley` | `%APPDATA%\SaturnValley\MaternalBoundRedux` |
| Mac | `~/Library/Application Support/SaturnValley/SaturnValley` | `~/Library/Application Support/SaturnValley/MaternalBoundRedux` |
| Linux | `~/.local/share/SaturnValley/SaturnValley` | `~/.local/share/SaturnValley/MaternalBoundRedux` |

The saves are `earthbound.srm` and `redux.srm`. Windows versions up to 0.6.1, and
copies built from the source, keep `earthbound.srm` in the folder they start from.

With [RecompLauncher](#recomplauncher), or with `--data DIR`, all of it is in that one folder instead.

## RecompLauncher

[RecompLauncher](https://recomplauncher.com) can install SaturnValley, set it up from your
ROM and update it. EarthBound and MaternalBound Redux each get their own page there, with
the most used settings, and Play starts that game straight away. **F1 > More > Change game** still opens the
main menu, with the Randomizer, Boss rush and the Museum.

Everything SaturnValley writes then stays in `recompdata` in the game's own folder: saves,
settings, mods, screenshots, and a copy of your ROM so that an update can build the game
data again. Saves you made without the launcher stay where they are. To bring one along, use
**F1 > Saves > Export save** in the old copy and **Import save** in the new one.

## New Game Plus

Once you have finished the story, choose your file on the file select screen and then
**New Game Plus**. It starts the story again in an empty file, so your finished file
stays as it is. If all three are taken, delete one first or export your save.

You choose what to keep:

- **Levels and items**: enemies are almost as strong as your party from the start.
- **Only levels**: you buy your gear again, and enemies start about half as strong.
- **Only items**: you start at level 1 with your best gear.

Enemies are stronger the whole way through and give more EXP. After finishing New Game
Plus you can start over again, and the late enemies get a little stronger each time.
Your names, favorite food and favorite thing come along. What you wear stays on, and
the rest of your goods wait at Escargo Express, up to 32 of them. Money, story items,
Teleport and Starstorm don't come along. A plus sign after Ness's name marks the file.

The game knows you finished when you see the credits, or when you save after them. If
you finished before 0.9.3 and never saved afterwards, beat the last battle once more.
RetroAchievements are paused in New Game Plus. It is not in the Ancient Cave.

## Save backups

Each time you save in the game, the save before it goes into a `backups` folder
beside it, with its date. The last five are kept, and the last one of each of the
ten latest days you saved.

To go back to one, open **F1 > Saves > Save backups** and pick it. This brings back
all three files from the file select screen and restarts the game. Your current save
joins the list first, so you can undo it. **Open folder** shows the files, to copy
them somewhere safe.

With `--save FILE` there is one copy instead, `FILE.bak`, from before the first save
of each session.

## Autosave

Turn on **F1 > Saves > Autosave** to keep a save state each time you go through a door or
travel somewhere, at most every 30 seconds. **Auto** under the four slots loads it.
It is separate from your in-game save, your quick save and the slots, and there is only
one, so keep saving in the game as well. Like other save states, it may not load in
another version of SaturnValley.

## Move a save to another device

**F1 > Saves > Export save** copies your last in-game save, with all three files, to a
place you choose. Its name says the game and the day. Take that file to your other
computer or Android device, open the same game there and choose **Import save**. It
shows what is in the file and asks before it replaces anything. Your current save goes
to **Save backups** first, and the game restarts.

Save in the game before you export. Save states and quick saves are not in the file.
A randomizer adventure's save belongs to its code, so these two are hidden there. On
Linux without a file window, such as a Steam Deck in Game Mode, both use your Downloads
folder.

## Setup and repair

Choose **Select EarthBound ROM** to browse for your unmodified US .sfc or
.smc file, or a .zip with one in it.
You can also drop the file onto the setup window.
Keep the app open while it prepares the game locally. Setup runs automatically
when required and skips future launches once the data is ready.

To rebuild game data manually, save in game first. Open **F1 > More >
Setup & Repair** and confirm leaving the game. If your existing data is
usable, press Esc to keep it.
Setup leaves your ROM and saves unchanged.

On Linux the setup window lists your folders. Pick the ROM with the keyboard,
mouse or a controller, or drop the file onto the window. On a Mac, **Select
EarthBound ROM** opens the usual file dialog.

## Linux and Steam Deck

Download the AppImage, allow it to run (right-click, **Properties >
Permissions**, or `chmod +x`) and open it. It needs a 64-bit PC with glibc 2.35
or later, such as Ubuntu 22.04. Without FUSE it unpacks
itself to a temporary folder each time, which starts a little slower.

On a Steam Deck, do this in Desktop Mode, then right-click the file and choose
**Add to Steam** to play in Game Mode, where it runs full screen.

Saves are in `~/.local/share/SaturnValley/` with the settings, so you can
replace the AppImage with a newer one.

## Mac

There are two downloads: one for Macs with Apple silicon (M1 and later) and one
for Macs with an Intel processor. **Apple menu > About This Mac** says which you
have. Both need macOS 11 or later. The app isn't registered with Apple, so macOS
blocks it the first time:

1. Drag SaturnValley to Applications and open it. Click **Done**.
2. Open **System Settings > Privacy & Security**, scroll to **Security** and
   click **Open Anyway** next to SaturnValley.

A Mac managed by a work or school may not offer **Open Anyway**. The F keys need
**Fn** on most Mac keyboards, so settings are **Fn+F1**. Saves, settings and mods
are in `~/Library/Application Support/SaturnValley/`.

## Choose your game at startup

Choose **EarthBound** or **MaternalBound Redux**. MaternalBound Redux is a built-in game: setup prepares both games
automatically from your original EarthBound ROM, with no Redux download or
patch import. Move with the arrow keys and press
Enter, use the controller D-pad or stick and A, or click an entry.

The two games sit side by side with **Extra Modes**, and one bar under them has everything
else. Extra Modes holds the [Randomizer](#randomizer), which shuffles either game, and
[Boss rush](#boss-rush), where you fight the bosses back to back.
**Compare** shows how the games differ. **Museum** shows the characters, objects and battle art of
both games and plays their music.

The Museum's **Enemy book** starts out full of shadows. Beat an enemy and its page opens, with
its picture, stats, weak spots, what it drops and how often you beat it. EarthBound and Redux
each have a book, shared by all of that game's save files and randomizer adventures. It counts
from the version that added it: enemies you beat before that have to be beaten once more.
The numbers are the game's own, also when the randomizer or a mod changes them.

Open **Options** on the selector to remember your choice, reduce motion, enable high contrast,
or turn menu music and navigation sounds on or off. These settings
save immediately. The selector uses the theme from Ness's house and sound effects
from your game data. F1 > Audio also controls these sounds and master volume.

**Remember my choice** in Options skips the selector on future launches. Save your game
before using **F1 > More > Change game**. Confirm Restart to return to the
selector once, even with a remembered choice. Cancel keeps the game running.
To see the selector on every launch, turn off Skip main menu in F1 > More.

### Randomizer

**Randomizer > New adventure** starts EarthBound or Redux from the beginning with
things moved around. The tabs on the left hold the settings:

- **Adventure**: the game, the mode (the story or the [Ancient Cave](#ancient-cave)) and the
  setup, which changes all the other tabs at once. **Save as my setup** keeps your own mix as
  one more setup.
- To play the usual game with nothing shuffled and only new [characters](#characters), set
  **Setup** to **Characters only**. Pick them under **Characters** one row down, then **Start**.
- **Items**, **Enemies**, **Party** and **World**: what is shuffled. **All of these** changes
  every setting on the tab.
- **Surprise me** picks every setting by chance, and a random character for each of the four
  you haven't picked one for. The game and the mode stay. Press it again for another mix.
- **Start** begins the adventure.

The question mark at the bottom left opens a guide to all of this.

Left and right change a setting, and the lines at the bottom say what it does. Each can be
**Off** or one of these:

| Setting | Light | Fair | Chaos |
| --- | --- | --- | --- |
| **Presents**, **Shops**, **Enemy drops** | Like Fair, for one in three | Trade things of similar worth | Anything can turn up anywhere |
| **Shop prices** | 85% to 120% | 70% to 140% | A third to three times as much |
| **Starting items** | One cheap thing and $20 to $100 | Three cheap things and $20 to $200 | Three of anything and $0 to $999 |
| **Wild enemies** | Like Fair, for one group in three | Trade places with enemies of similar strength | The strength can differ more |
| **Enemy stats** | 90% to 110%, bosses too | 80% to 125% | Half to double. The first enemies stay beatable |
| **EXP and money** | 85% to 120% | 70% to 140% | A third to three times as much |
| **Level-ups** | 88% to 115% | 75% to 135% | Everyone's stats trade places |
| **PSI levels** | Like Fair, for one in three | Similar levels trade, and alpha comes before beta | Any of their own PSI at any of their levels |
| **Party looks** | Two of the four look like other people | All four do | They may look like enemies |
| **Townspeople** | One in three trades looks | People trade looks | Enemies on the map join in |
| **Enemy colors**, **Backgrounds** | Like Fair, for one in three | Trade places in battles without a boss | Boss battles join in |
| **Music** | Like Fair, for one song in three | Places trade songs, and so do battles | Battle songs in towns too |

**Party > Characters** makes the four look like people you add, see [below](#characters).

The items the story asks for never move, bosses stay in their places, and the last battle
is not touched, so the story can always be finished.

#### Ancient Cave

**Mode** in **Randomizer > New adventure** has a second way to play, instead of the story.
**Short cave**, **Medium cave** and **Long cave** turn the whole map into one maze of 3, 6 or 9 floors. Every door
leads somewhere else. All four friends are together from the start, enemies get stronger
on each floor, and a sanctuary boss guards the way to the next one. Giygas waits at the end.

- Going back through a door takes you back to where you came from.
- Shops, hotels, doctors, cash machines and phones work. Call Dad to save.
- Hotels put you back in the lobby. PSI Teleport is off.
- Everything in the table above can be shuffled as well.
- Stuck? The file under **F1 > More > Spoilers** lists the way through, room by room.

#### Characters

Ness, Paula, Jeff and Poo can look like one of hundreds of other characters, drawn by the
community of [eb-randomizer](https://github.com/stochaztic/eb-randomizer). Open **Randomizer >
New adventure > Party > Characters**, pick one of the four, and then who they look like.
**Random** picks somebody for you, and **No change** leaves them alone. A letter key jumps to
that part of the list, and Page Up and Page Down or the shoulder buttons turn a page.

The picks are for new adventures. One you have saved in keeps its own, in `characters.txt` in its
folder. They are not part of the code, so a friend with the same code sees their own picks.

To add your own, pick **Add your own** there. In the folder that opens, make a folder with a
name and a `001.png` in it, 64 by 96 pixels: four rows of four 16 by 24 frames, two each for
walking up, right, down, left, up right, down right, down left and up left. The first color of
its palette is clear, and all others become the nearest ones of one of the game's sprite
palettes. Other sheets, such as `017.png` for climbing, are optional. Yours comes before one of
ours with the same name.

#### Codes, saves and spoilers

Every adventure has a code such as `0000-G000-0017`. A friend can type or paste it in
**Randomizer > Enter a code** to play the same one. The code holds the choices too.
F1 > More shows the code of the adventure you are playing. Mods load before
the shuffle, so use the same mods to get the same adventure.

**F1 > More > Spoilers** opens a text file with everything the randomizer changed:
what every present holds, what shops sell, who looks like whom and so on. It is
`spoilers.txt` in the adventure's folder.

Each adventure has its own saves, quick saves and backups, and your normal game is never
touched. Settings and mods are shared with it. After your first in-game save, the
adventure is listed under **Randomizer**, last played first. Its files are in `random`
in that game's settings folder. Delete the folder named after a code to remove
that adventure. To leave one, use **F1 > More > Change game**.

### Boss rush

**Extra Modes > Boss rush** on the main menu skips the story and goes from one boss straight to the next.
Five rushes are in the list:

| Rush | Fights |
| --- | --- |
| Early bosses | 9, from Frank to Master Belch |
| Middle bosses | 8, from the Sprout to Thunder and Storm |
| Late bosses | 8, from the Kraken to Giygas |
| Sanctuary guardians | The 8 guardians of Your Sanctuary |
| Every boss | All 25, in the order of the story |

The tabs above them set the rules. Left and right, a click or the shoulder buttons change the tab:

- **Normal**: full HP and PP, and fresh items, for each fight. If you lose, you can try the
  same boss again, but the time you spent still counts.
- **Survival**: no healing between fights, and one set of items for the whole rush. HP, PP,
  knocked out friends and most ailments stay as the last fight left them. The first fight you lose ends it.
- **Hard**: a normal rush against the stronger enemies of **Hard mode** in F1 > Enhancements. Giygas stays the same.
- **Shuffled**: a normal rush in a new order every time. Giygas always comes last.

**Pick one boss** lets you practice any of the 25 on its own, with the normal rules. The name beside it
is the game, EarthBound or Redux: select it to change it.

For each fight you get the party, levels and equipment that fit that point of the
story. They are the same for everybody, so times compare. If a boss
can only be beaten with something special, somebody carries it: look through the Goods.

The clock runs only while you fight, so take a break between two bosses whenever you like.
After each boss you see how far you are ahead of your best run or behind it, counting the same bosses.

Finishing a rush earns a bronze medal. Losing no fight or staying within the gold time makes it silver, and doing both makes it
gold. The gold time is below the list. The best time and medal are kept for each rush,
each tab and each game, and don't have to come from the same run. F1's own Hard mode setting changes nothing here.

A rush never touches your own games: it doesn't save, and the bosses you beat don't count
in the Museum's enemy book. There are no save files, quick saves, rewind, cheats or
achievements in it, and closing the game ends it.

### Built-in Redux setup

This native port of [MaternalBound Redux](https://github.com/ShadowOne333/MaternalBound-Redux)
has its story, maps, graphics, music and gameplay changes. It was checked scene
by scene. A full playthrough is still to come.

Versions before 0.4.0 had a preview with EarthBound's story and maps. An
installed preview keeps working and says (Preview) on the selector. **F1 >
More > Setup & Repair** in EarthBound replaces it with the new version and keeps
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

## First launch and game data

You need a ROM of **EarthBound (USA)** dumped from your own cartridge. It must be
the unmodified US release (SHA-1 `D67A8EF36EF616BC39306AA1B486E1BD3047815A`).
A copier header is fine.

On Windows, launch `SaturnValley.exe` (`earthbound.exe` in a development build)
and select your .sfc, .smc or .zip file in the first-launch dialog. Cancel to quit
without setting up the game. For automated setup, pass `--rom FILE`.
On Linux and macOS the setup window asks for it. A ROM beside the executable is
used without asking.

The first launch takes about a minute while `saturnvalley-setup.exe` builds the
game data for both EarthBound and MaternalBound Redux from your ROM. It saves
the EarthBound data to `%APPDATA%\SaturnValley\SaturnValley\assets.svpack` and
the Redux data to `%APPDATA%\SaturnValley\MaternalBoundRedux\assets.svpack`
(on Linux, under `~/.local/share/SaturnValley/`, and on a Mac, under
`~/Library/Application Support/SaturnValley/`). After that the game starts
straight away. To rebuild the data, delete those files.

## Controls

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
| Tab | Right trigger | Toggle fast-forward (speed, and hold instead, in F1 > Controls) |
| Left Shift | Run | Walk faster on the overworld (turn on Run button in F1 > Controls) |
| F12 | None | Save a screenshot |
| F1 | Left stick (press), Guide, or Back + Start | Open or close the settings menu |
| R | Right stick (press) | Hold to rewind |

These are the default keys and controller buttons. Rebind them in F1 > Controls > Change buttons, and pick the button prompt style in Controls (keyboard, Xbox, PlayStation, Switch, or auto). The game menus, battle target selection, text prompts and the naming keyboard also take the mouse: left-click picks, and right-click works as B to back out. On the naming keyboard, type names with the PC keyboard. F1 opens the settings menu and pauses the game (F1 or Esc closes it). F11 or Alt+Enter
switches fullscreen. F1 > Saves offers four manual slots with local save times.
Choose Save or Load on a slot. Confirm before overwriting a state or loading
over your current session. F6 and F7 use a separate quick state. F5 turns on debug
mode, F3 shows an FPS overlay, and F8/F9 dump the plain game picture and video
memory to `debug/` for bug reports.

To rewind, **hold R** (or press and hold the right stick). The game runs backward at
twice normal speed, and faster after three seconds. Let go to play on from there. It
works while walking, talking and fighting, and after losing a battle. The corner shows
how much is left to go back to, up to about 18 minutes. The history starts when you load
a game. It is lost when you quit, go back to the title or change the aspect ratio. Rewinding never
changes a save you made in the game. Turn it off in **F1 > Saves > Rewind**.

**F12** saves a screenshot of the picture as you see it, at full size and with any
screen effects, but without the F1 menu. To take one from a controller, pick a
button for Screenshot in **F1 > Controls > Change buttons**. **F1 > More >
Screenshots** opens the folder. If you already use F12 for something else, it keeps doing that.

## Settings

Every page has a line at the bottom that explains the option you are on. **F1 > More >
Reset all settings** puts every tab back to how it started, and asks first. Your saves
and buttons are kept.

The Video tab has the picture options (fullscreen, window size, scaling, aspect ratio, VSync, smooth camera, reduce flashing). **Auto**, the default for scaling and aspect ratio, picks what suits your screen. **Reduce flashing** (off by default) softens sudden full-screen flashes, such as the title screen, battles and PSI, by limiting how fast the overall brightness can change. It only changes what is drawn, not the game. The Audio tab has the master volume and **Mute in background** (off by default), which silences the game while another window has focus. The Controls tab rebinds keys and controller buttons (**Change buttons**), and sets the button prompt style (keyboard, Xbox, PlayStation, Switch, or auto). **Rumble** there makes a controller shake for big hits and earthquakes: Off, Light, Medium or Strong.

**F1 > Controls > Stick sensitivity** sets how far the left stick has to move. Lower
it if the party walks by itself, and raise it if the stick feels stiff.

**F1 > Video > Screen effects** changes how the picture looks. Everything there is
off by default, and the page sits at the side so you can watch the game while you
choose. Effects can be combined, and each game remembers its own.

- **Screen** is **Old TV** (soft lines and a glow), **Arcade** (sharp, dark lines)
  or **Handheld** (a fine grid). **Strength** sets how much it shows. The lines need
  a window of 3x or more and look best in fullscreen.
- **Curved glass** bends the picture and rounds its corners.
- **Colors** is Original, Vivid, Warm, Muted, Black and white or Green.
- **Miniature** blurs the top and bottom while you walk, so towns look like models.
  It waits while text, a menu or a battle is on screen.

**F1 > Enhancements** has optional extras. Run button, Run speed, Context action and
Start pauses are in **F1 > Controls**. All but Start pauses are off by default, which plays like the original. Changes apply immediately and
persist under `[gameplay]` in `settings.ini`.

MaternalBound Redux has a run of its own, on Y (keyboard V), Left Shift or the left
trigger. There, Run button can't be turned off and starts on Hold. Context action is
left out, because A already talks and checks.

- **Hard mode** gives enemies 40% more HP, 20% more offense and 15% more defense and
  speed, and half the money. EXP stays the same. It starts with the next battle, and you
  can turn it on or off whenever you like. The last battle stays as it is, and
  [Boss rush](#boss-rush) has a tab of its own for it.
- **Run button** defaults to Off in EarthBound. Choose Hold or Toggle in F1 > Controls.
  Use Left Shift or the left trigger. Toggle keeps you running
  until the next press. The game remembers the setting between sessions.
- **Run speed**, in F1 > Controls, sets how fast running is, from 1.25x to 3x walking speed.
  Normal is 2x in EarthBound and 1.5x in Redux. In EarthBound it needs Run button to be on.
- **Fast-forward speed**, in F1 > Controls, is 2x, 3x (the default), 4x or 6x. Set
  **Fast-forward button** to Hold to have it only while you hold the button.
- **Fast Forward** appears in the upper right while fast-forward is active.
- **Faster text** shows dialogue at once.
- **Finish text** lets you press A or B while text is appearing to show the rest
  of it. Press again to go on.
- **Endless running** (Redux only) lets you run without getting tired.
- **Faster doors** shortens the fades when you go in and out of buildings.
- **Hide cutscene bars** (Redux only) shows the whole picture in cutscenes, without
  the black bars.
- **Original title screen** (Redux only) shows EarthBound's title screen. It needs
  EarthBound to be set up too, and changes the next time the title appears.
- **Context action** makes the overworld A action (keyboard X) talk to a
  person or check an object. With no target it opens the command menu.
  Y (keyboard V) opens commands directly. L still does a quick check.
- **Skip reminder calls** skips Dad's periodic two-hour break reminder.
  Story calls and calls you make are unaffected. A call already in progress
  finishes normally.
- **No homesickness** keeps Ness from getting homesick, so he never loses a turn to it.
  If he is homesick already, it goes away.
- **Start pauses** (on by default) freezes the game with a Paused banner;
  Start again resumes. The SNES game has no use for Start once you are
  playing, so this changes nothing else.
- **Pause when away** pauses while you use another window and goes on when you
  come back.

**F1 > Audio > Fast-forward music** keeps music and sounds playing at their normal
speed during fast-forward. It is off by default, which makes fast-forward silent.
Some sound effects are left out, because the game makes them faster than they play.

**F1 > Cheats** works in EarthBound and MaternalBound Redux. Everything there is
off by default.

- **Infinite HP** and **Infinite PP** keep the party topped up, in and out of battle.
  Someone already unconscious still needs reviving.
- **Walk through walls** lets you cross walls, water and people. Doors still work.
  Step back onto open ground before you turn it off, or you will be stuck in the wall.
- **No wild enemies** stops roaming enemies from appearing or starting a fight.
  Story battles still happen.
- **Win on touch** beats wild enemies the moment you touch them. You still get the EXP,
  money and items. Bosses and story battles are fought as usual.
- **Battle EXP** gives 2x, 4x or 8x experience.
- **Always drop items** makes sure the enemy picked to leave an item does. The game picks
  one enemy per battle, and some carry nothing.
- **Heal party** fills everyone's HP and PP, cures them and wakes up whoever is down.
- **Add $1,000** puts money in your wallet.
- **Set level** gives someone any level from 1 to 99, with the stats, PSI and EXP that go
  with it. Save in the game first if you may want the old stats back.
- **Give item** lists every item in groups such as Weapons, Food and Key items.
  Left and Right change the group, and typing a name searches them all.

### Achievements

**F1 > More > Achievements** connects original EarthBound to
[RetroAchievements](https://retroachievements.org), a free website that keeps the
achievements you earn. Pick **Make a free account** if you don't have one, then type
your name and password. A message in the corner tells you when you unlock something.
Open the page again to see the whole list.

- They count in RetroAchievements' Casual mode, so quick saves, rewind and
  fast-forward are fine. Loading a quick save or rewinding never unlocks anything itself.
- Using a cheat pauses them until you turn cheats off and start the game again.
  They are also paused while mods are on.
- They don't work in MaternalBound Redux or with the randomizer.
- **Not yet** marks an achievement that SaturnValley can't check.
- Your password is sent to RetroAchievements once and is not kept. A sign-in key is
  kept in `achievements.ini` in the SaturnValley folder, and **Sign out** deletes it.
- If the connection drops, keep the game open. It keeps trying to send what you earned.
- Mac and Linux need `curl`, which nearly all of them already have.

If an achievement doesn't unlock when it should, report it to SaturnValley and not to
RetroAchievements.

### Picture shape and menu keys

The aspect ratio (Auto by default) sets how
much of the world you see: Original (256x224, the SNES picture), 4:3 (320x240),
16:10 (384x240), 16:9 (400x224), Ultrawide (496x224) or Wide (432x240). A new
aspect ratio takes effect at the next door or map change. Changes apply at once and are saved to
`settings.ini` in the same folder as the asset pack
(`%APPDATA%\SaturnValley\SaturnValley` on Windows). Delete that file to go back
to the defaults. The menu works with the keyboard (arrows, Enter or Space, Esc),
the mouse, or a controller (press the left stick, Guide, or Back+Start to open it). Up and Down
pick a tab on the left, and Right or A goes into its page. Esc or B goes back to the
tabs, and once more closes the menu. L and R change the tab from anywhere.

## If the game crashes

SaturnValley adds the details to `crash-log.txt` in the settings folder of the game
you were playing (`recompdata/logs/crash.log` with RecompLauncher). On Windows it also shows a message with the file's location.
Please attach the file when you
[report the problem](https://github.com/flyingpengz/saturnvalley/issues/new).

| | EarthBound | MaternalBound Redux |
|---|---|---|
| Windows | `%APPDATA%\SaturnValley\SaturnValley` | `%APPDATA%\SaturnValley\MaternalBoundRedux` |
| Linux | `~/.local/share/SaturnValley/SaturnValley` | `~/.local/share/SaturnValley/MaternalBoundRedux` |
| Mac | `~/Library/Application Support/SaturnValley/SaturnValley` | `~/Library/Application Support/SaturnValley/MaternalBoundRedux` |

The file says what went wrong, where you were in the game, and which settings and
mods you had on. It stays on your computer unless you send it.

## Mods

Open F1 and choose Mods. Select a name to view details, then choose Move
earlier or Move later to change priority. Click On or Off, or use Left and
Right on a focused row. Choose Restart Game to apply. Save your progress first. The game reopens
with the same launch options and save path. A ! marks conflicts or skipped files.

Put mod folders in the `mods` folder next to `settings.ini`
(`%APPDATA%\SaturnValley\SaturnValley\mods` on Windows,
`~/.local/share/SaturnValley/SaturnValley/mods` on Linux,
`~/Library/Application Support/SaturnValley/SaturnValley/mods` on a Mac). Each folder is one mod.
Inside a mod, put an asset file under the same path it has in
`src/data/runtime/asset_list.txt`. For example,
`mods/my-mod/US/data/file_select_text_start_new_game.bin` replaces the
"Start New Game" text. The game uses the mod's file instead of the one from the
pack. If two mods replace the same file, the mod whose folder name comes later
in the saved load order wins. New folders load last in case-insensitive
alphabetical order. Use --no-mods to skip all mods for one launch.
See [the modding guide](modding.md) for manifests and an example. A file whose path is not an asset path is skipped
with a message in the console. The files are the compiled files the game loads
(what `ebtools pack` writes), not the JSON or YAML sources. Use `--mods DIR` to
use another mods folder. Mods need the runtime asset build (the desktop
default); a build with embedded assets ignores them.
