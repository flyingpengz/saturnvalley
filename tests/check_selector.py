"""Game selector regression: keyboard, mouse and controller navigation.

Needs the QA build (-DSV_ISOLATED_TEST) with its game data set up:

    python tests/check_selector.py [SHOT_DIR]

Expects no randomizer adventures yet (on Linux every run gets its own data folder).
Runs without a window. Every step goes through real SDL events, and the
selector prints the row it lands on. Nothing is launched, and only a setup of
the randomizer is saved. With SHOT_DIR it also saves a picture at several window sizes.
"""

import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXE = Path(os.environ.get("EB_BIN") or ROOT / "port/unix/build/isolated/earthbound.exe")
EARTHBOUND, REDUX, EXTRA, COMPARE, MUSEUM, OPTIONS, QUIT, UPDATE = range(8)
SIZES = ["256 224", "800 448", "768 672", "1280 720", "1920 1080", "2340 1080", "1080 1920"]
# No change and Random come before the characters, which are in alphabetical order
CHARACTERS = {path.stem for path in (ROOT / "third_party/eb-randomizer/sprites").iterdir()}
FIRST_C = 2 + sum(name.lower() < "c" for name in CHARACTERS)


def tap(button):
    return [f"vpad {button} 1", "wait 3", f"vpad {button} 0", "wait 3"]


def pad(kind, confirm, back):
    """Every pad family: d-pad, stick, confirm and back by label."""
    return [
        ([f"vpad {kind}", "wait 5", *tap("dpright")], "main", REDUX),
        (tap("dpright"), "main", EXTRA),
        (tap(confirm), "extra", 0),
        (tap("dpright"), "extra", 1),
        (tap(confirm), "rush", 0),
        ([*tap("rightshoulder"), *tap("dpright"), "rush"], "times", "earthbound,2,0,0:0,0:0,0:0,0:0,0:0"),
        ([*tap("dpup"), *tap("dpright"), *tap("dpright")], "rush", 7),
        ([*tap("dpleft"), *tap("dpleft"), *tap(confirm)], "rush-one", 0),
        (["vpad dpdown 1", "wait 90", "vpad dpdown 0", "wait 3"], "rush-one", None),
        (tap(back), "rush", 5),
        ([*tap("dpright"), *tap("dpright"), *tap(confirm)], "extra", 1),
        (tap("dpdown"), "extra", 2),
        (tap(confirm), "main", EXTRA),
        (tap("dpleft"), "main", REDUX),
        (tap("dpdown"), "main", MUSEUM),
        (tap("dpleft"), "main", COMPARE),
        (tap(confirm), "compare", 0),
        (tap("dpdown"), "compare", 0),
        (tap(back), "main", COMPARE),
        (tap(confirm), "compare", 0),
        (tap(confirm), "main", COMPARE),
        (tap("dpup"), "main", EARTHBOUND),
        (tap("dpdown"), "main", COMPARE),
        ([*tap("dpup"), *tap("dpright"), *tap("dpright"), *tap(confirm)], "extra", 0),
        (tap(confirm), "random", 0),
        ([*tap("dpdown"), *tap(confirm)], "random-code", 0),
        ([*tap("dpup"), *tap("dpright"), *tap("dpdown"), *tap(confirm)], "random-code", 2),
        (["random"], "random", "0Z          ,none"),
        (["vpad dpup 1", "wait 60", "vpad dpup 0", "wait 3"], "random-code", 2),
        (tap(back), "random", 1),
        ([*tap("dpdown"), *tap("dpdown"), *tap(confirm)], "random-guide", 0),
        ([*tap("rightshoulder"), "guide"], "guide", "0,1"),
        ([*tap(back), *tap("dpup"), *tap("dpup")], "random", 1),
        (tap(back), "extra", 0),
        (tap(back), "main", EXTRA),
        ([*tap("dpleft"), *tap("dpdown")], "main", MUSEUM),
        (["vpad leftx 30000", "wait 5", "vpad leftx 0", "wait 3"], "main", OPTIONS),
        (tap(confirm), "options", 0),
        (["vpad lefty 30000", "wait 5", "vpad lefty 0", "wait 3"], "options", 1),
        (tap(back), "main", OPTIONS),
        (tap(back), "main", QUIT),
        (tap("dpup"), "main", EXTRA),
        (tap("dpdown"), "main", OPTIONS),
        (tap("dpleft"), "main", MUSEUM),
        (tap(confirm), "museum", 0),
        (tap(confirm), "sprites", 0),
        (tap("dpright"), "sprites", 1),
        ([*tap("dpright"), "vpad dpright 1", "wait 60", "vpad dpright 0", "wait 3", *tap("dpleft")], "sprites", None),
        (tap(back), "museum", 0),
        (tap(back), "main", MUSEUM),
    ]


def pointer(width, height):
    """Points in the 256x224 layout, scaled the way the selector scales it."""
    scale = max(1, min(width // 256, height // 224))
    left, top = width // 2 - 128 * scale, height // 2 - 112 * scale

    def at(x, y):
        return f"{left + x * scale} {top + y * scale}"

    def museum(x, y):
        """The Museum's pages are a step smaller from scale 3."""
        small = scale - 1 if scale >= 3 else scale
        return f"{width // 2 + (x - 128) * small} {height // 2 + (y - 112) * small}"

    return [
        ([f"size {width} {height}", "wait 3", f"mouse {at(128, 90)}", "wait 3"], "main", REDUX),
        ([f"mouse {at(210, 90)}", "wait 3"], "main", EXTRA),
        ([f"mouse {at(46, 90)}", "wait 3"], "main", EARTHBOUND),
        ([f"mouse {at(87, 90)}", "wait 3"], "main", EARTHBOUND),  # the gap keeps the choice
        ([f"mouse {at(215, 154)}", "wait 3"], "main", QUIT),
        ([f"click {at(157, 154)}", "wait 3"], "options", 0),
        ([f"mouse {at(120, 107)}", "wait 3"], "options", 2),
        ([f"click {at(120, 71)}", "wait 3"], "options", 0),
        ([f"click {at(120, 161)}", "wait 3"], "main", OPTIONS),
        ([f"click {at(41, 154)}", "wait 3"], "compare", 0),
        ([f"click {at(128, 100)}", "wait 3"], "compare", 0),  # only Back closes it
        ([f"click {at(128, 202)}", "wait 3"], "main", COMPARE),
        ([f"click {at(210, 90)}", "wait 3"], "extra", 0),
        ([f"click {at(190, 100)}", "wait 3"], "rush", 0),
        ([f"mouse {at(128, 123)}", "wait 3"], "rush", 3),
        ([f"mouse {at(200, 52)}", "wait 3", "rush"], "times", "earthbound,0,0,0:0,0:0,0:0,0:0,0:0"),
        ([f"click {at(200, 52)}", "wait 3", "rush"], "times", "earthbound,3,0,0:0,0:0,0:0,0:0,0:0"),
        ([f"click {at(145, 161)}", "wait 3"], "rush", 6),  # no other game without native Redux
        ([f"click {at(70, 161)}", "wait 3"], "rush-one", 0),
        (
            [f"mouse {at(70, 100)}", "wait 3", "wheel -2", "wait 3", "rush"],
            "times",
            "earthbound,3,5,0:0,0:0,0:0,0:0,0:0",
        ),
        # A finger moves the list too, and starts no fight on the way
        (
            [f"touch {at(70, 150)}", f"drag {at(70, 102)}", "wait 30", f"lift {at(70, 102)}", "wait 3", "rush"],
            "times",
            "earthbound,3,8,0:0,0:0,0:0,0:0,0:0",
        ),
        (["wait 1"], "rush-one", 3),
        ([f"click {at(128, 188)}", "wait 3"], "rush", 5),
        ([f"click {at(202, 161)}", "wait 3"], "extra", 1),
        ([f"click {at(128, 164)}", "wait 3"], "main", EXTRA),
        ([f"click {at(99, 154)}", "wait 3"], "museum", 0),
        ([f"click {museum(128, 62)}", "wait 3"], "sprites", 0),
        ([f"mouse {museum(83, 90)}", "wait 3"], "sprites", 8),
        ([f"click {museum(210, 100)}", "wait 3"], "sprites", 8),  # the big picture does nothing
        ([f"click {museum(128, 209)}", "wait 3"], "museum", 1),
        ([f"click {museum(128, 147)}", "wait 3"], "music", 0),
        ([f"click {museum(100, 54)}", "wait 3", "song"], "song", 23),  # a heading does not play
        (["wait 1"], "music", 0),
        ([f"click {museum(100, 86)}", "wait 3"], "music", 1),
        ([f"click {museum(128, 209)}", "wait 3"], "museum", 6),
        ([f"click {museum(128, 168)}", "wait 3"], "main", MUSEUM),
        ([f"click {at(210, 90)}", "wait 3", f"click {at(66, 100)}", "wait 3"], "random", 0),
        ([f"click {at(128, 54)}", "wait 3"], "random-new", 0),
        (["styles"], "styles", "220202000000000,0,earthbound"),
        ([f"click {at(40, 63)}", "wait 3"], "random-new", 1),  # Items
        ([f"mouse {at(40, 79)}", "wait 3"], "random-new", 1),  # only a click opens another tab
        ([f"click {at(100, 70)}", "wait 3"], "random-new", 10),  # presents, one further
        (["styles"], "styles", "320202000000000,0,earthbound"),
        ([f"click {at(158, 108)}", "wait 3"], "random-new", 12),  # shop prices, one back
        (["styles"], "styles", "323202000000000,0,earthbound"),
        ([f"click {at(100, 162)}", "wait 3"], "random-new", 12),  # nothing there
        ([f"mouse {at(40, 147)}", "wait 3"], "random-new", 6),
        ([f"click {at(18, 210)}", "wait 3"], "random-guide", 0),
        ([f"mouse {at(40, 95)}", "wait 3"], "random-guide", 0),  # only a click opens another topic
        ([f"click {at(40, 95)}", "wait 3"], "random-guide", 3),
        ([f"click {at(230, 189)}", "wait 3", "guide"], "guide", "3,1"),
        ([f"click {at(97, 189)}", "wait 3", f"click {at(97, 189)}", "wait 3", "guide"], "guide", "3,4"),
        ([f"click {at(40, 193)}", "wait 3"], "random-new", 8),
        ([f"click {at(40, 163)}", "wait 3"], "random", 0),
        ([f"click {at(128, 70)}", "wait 3"], "random-code", 0),
        ([f"click {at(64, 84)}", "wait 3"], "random-code", 2),  # the arrow above the third letter
        ([f"click {at(32, 120)}", "wait 3"], "random-code", 0),  # and the one below the first
        ([f"click {at(32, 100)}", "wait 3"], "random-code", 0),  # the letter itself changes nothing
        (["random"], "random", "Z 0         ,none"),
        ([f"click {at(166, 154)}", "wait 3"], "random", 1),
        ([f"click {at(128, 91)}", "wait 3"], "extra", 0),
    ]


def key(name):
    return [f"key {name}", "wait 3"]


EXTRAS = [*key("Right") * 2, *key("Return")]  # opens Extra Modes


# Codes of the original game, seeds 0 to 5, last played first
ADVENTURES = [
    "0000-0000-0011",
    "0000-G000-0017",
    "0001-0000-0013",
    "0001-G000-001E",
    "0002-0000-0018",
    "0000-FZZZ-ZZHE",  # everything in chaos
]


CASES = {
    "keyboard": [
        ([], "main", EARTHBOUND),
        (key("Left"), "main", EARTHBOUND),
        (key("Right"), "main", REDUX),
        (key("Down"), "main", MUSEUM),
        (key("Up"), "main", REDUX),
        (key("Right"), "main", EXTRA),
        (key("Right"), "main", EXTRA),
        (key("Down"), "main", OPTIONS),
        (key("Up"), "main", EXTRA),
        (key("Left") * 2, "main", EARTHBOUND),
        (key("Down"), "main", COMPARE),
        (key("Left"), "main", COMPARE),
        (key("Return"), "compare", 0),
        (key("Escape"), "main", COMPARE),
        (key("Down"), "main", EARTHBOUND),
        (key("Up"), "main", COMPARE),
        (key("Right") * 3, "main", QUIT),
        (key("Right"), "main", QUIT),
        (key("Up"), "main", EXTRA),
        (key("Escape"), "main", QUIT),
        (key("Left"), "main", OPTIONS),
        (key("Return"), "options", 0),
        (key("Return"), "options", 0),  # Remember my choice stays on the page
        (key("Up"), "options", 5),
        (key("Return"), "main", OPTIONS),
        (key("Space"), "options", 0),
        (key("Escape"), "main", OPTIONS),
    ],
    # Two cards and Back; then five courses, and a line with one boss, the game and Back
    "rush": [
        ([*EXTRAS], "extra", 0),
        (key("Left"), "extra", 0),
        (key("Up"), "extra", 2),
        (key("Right"), "extra", 2),
        (key("Down"), "extra", 0),
        (key("Escape"), "main", EXTRA),
        ([*key("Return"), *key("Right"), *key("Return")], "rush", 0),
        (key("Down") * 4, "rush", 4),
        (key("Down"), "rush", 5),
        (key("Down"), "rush", 0),
        (key("Up"), "rush", 5),
        (key("Left"), "rush", 5),
        (key("Right") * 3, "rush", 7),
        (key("Up"), "rush", 4),
        ([*key("Left"), "rush"], "times", "earthbound,3,0,0:0,0:0,0:0,0:0,0:0"),
        ([*key("Down"), *key("Return")], "rush-one", 0),
        (key("Up"), "rush-one", 8),
        ([*key("Up"), "rush"], "times", "earthbound,3,24,0:0,0:0,0:0,0:0,0:0"),
        (key("Down"), "rush-one", 8),
        (key("Down"), "rush-one", 0),
        ([*key("Right"), *key("Down"), "rush"], "times", "earthbound,3,9,0:0,0:0,0:0,0:0,0:0"),
        (key("Escape"), "rush", 5),
        ([*key("Right"), *key("Return"), "rush"], "times", "earthbound,3,9,0:0,0:0,0:0,0:0,0:0"),  # no native Redux
        ([*key("Right"), *key("Return")], "extra", 1),
        ([*key("Return"), *key("Escape")], "extra", 1),
    ],
    "rush-redux": [
        ([*EXTRAS, *key("Right"), *key("Return"), "rush"], "times", "earthbound,0,0,0:0,754:3,0:0,0:0,90000:1"),
        ([*key("Up"), *key("Right"), *key("Return"), "rush"], "times", "redux,0,0,1200:2,0:0,0:0,0:0,0:0"),
        ([*key("Up"), *key("Right"), "rush"], "times", "redux,1,0,0:0,0:0,800:2,0:0,0:0"),
        ([*key("Down"), *key("Right"), *key("Return"), "rush"], "times", "earthbound,1,0,0:0,0:0,0:0,0:0,0:0"),
    ],
    "museum": [
        ([*key("Right"), *key("Down"), *key("Return")], "museum", 0),
        (key("Up"), "museum", 7),  # Back; no Game row without native Redux
        (key("Up"), "museum", 6),
        (key("Return"), "music", 0),
        (key("Down"), "music", 1),
        (key("Return"), "music", 1),
        (["song"], "song", 17),
        (key("Return"), "music", 1),
        (["song"], "song", 65535),
        (key("Left"), "music", 0),
        (key("Up"), "music", 188),
        (key("Right"), "music", 188),  # the last group
        (key("Down"), "music", 0),
        (key("Right"), "music", 52),  # the next group
        (key("Up"), "music", 51),
        (key("Right"), "music", 52),
        (key("Down"), "music", 53),
        (key("Left"), "music", 52),  # the start of this one, then the one before
        (key("Left"), "music", 0),
        (key("Escape"), "museum", 6),
        ([*key("Up"), *key("Return")], "sprites", 0),  # the enemy book; the last one is not beaten
        (key("Left"), "sprites", 164),
        (key("Return"), "sprites", 164),
        (key("Escape"), "museum", 5),
        ([*key("Up"), *key("Return")], "sprites", 0),
        (key("Left"), "sprites", 169),
        (key("Up"), "sprites", 165),
        (key("Down"), "sprites", 169),
        (key("Down"), "sprites", 169),
        (key("Return"), "sprites", 169),
        (key("Escape"), "museum", 4),
        ([*key("Up"), *key("Return"), *key("Down")], "sprites", 6),
        (key("Up"), "sprites", 0),
        (key("Up"), "sprites", 0),
        (key("Escape"), "museum", 3),
        (key("Escape"), "main", MUSEUM),
        (key("Return"), "museum", 0),
        ([*key("Up"), *key("Return")], "main", MUSEUM),
    ],
    "random": [
        ([*EXTRAS, *key("Return")], "random", 0),
        (key("Up"), "random", 3),  # the guide, under Back; no adventures yet
        (key("Return"), "random-guide", 0),
        (["guide"], "guide", "0,0"),
        ([*key("Left"), "guide"], "guide", "0,2"),
        ([*key("Return"), "guide"], "guide", "0,0"),
        ([*key("Down") * 3, *key("Right"), "guide"], "guide", "3,1"),  # Items, Shops
        ([*key("PageUp"), *key("PageUp"), "guide"], "guide", "3,4"),
        (key("Up") * 4, "random-guide", 9),  # Back keeps the topic that is open
        (["guide"], "guide", "0,0"),
        (key("Return"), "random", 3),
        ([*key("Down"), *key("Return")], "random-new", 0),
        # Tabs: Adventure, Items, Enemies, Party, World, Surprise me, Start, Back and the guide. Their rows come after them.
        (key("Up"), "random-new", 8),  # the guide
        (key("Down"), "random-new", 0),
        (key("Left"), "random-new", 0),
        (key("Right"), "random-new", 9),
        (key("Return"), "random-new", 9),  # no other game without native Redux
        (["styles"], "styles", "220202000000000,0,earthbound"),
        ([*key("Down"), *key("Right"), "styles"], "styles", "220202000000000,1,earthbound"),
        ([*key("Left"), *key("Left"), "styles"], "styles", "220202000000000,3,earthbound"),
        ([*key("Return"), "styles"], "styles", "220202000000000,0,earthbound"),
        # Setups: Characters only, Light, Fair, Chaos, Items only, Looks only and around to Classic
        ([*key("Down"), *key("Right"), "styles"], "styles", "000000000000000,0,earthbound"),
        ([*key("Down"), *key("Return")], "random-party", 0),  # in place of Save as my setup
        (key("Escape"), "random-new", 12),
        ([*key("Escape"), *key("Up") * 3, *key("Return")], "random-party", 0),  # nobody is picked yet
        (key("Escape"), "random-new", 6),
        ([*key("Down") * 3, *key("Return"), *key("Up"), *key("Up")], "random-new", 11),
        ([*key("Right"), "styles"], "styles", "111111111111111,0,earthbound"),
        ([*key("Right"), "styles"], "styles", "222222222222222,0,earthbound"),
        ([*key("Right"), "styles"], "styles", "333333333333333,0,earthbound"),
        ([*key("Right"), "styles"], "styles", "222220000000000,0,earthbound"),
        ([*key("Right"), "styles"], "styles", "000000000022222,0,earthbound"),
        ([*key("Right"), "styles"], "styles", "220202000000000,0,earthbound"),
        # The kinds of a tab: off, light, fair, chaos and off again, or all of them
        ([*key("Escape"), *key("Down"), *key("Down"), *key("Return")], "random-new", 9),
        ([*key("Up"), *key("Return")], "random-new", 12),
        (["styles"], "styles", "220202010000000,0,earthbound"),
        ([*key("Left"), *key("Left"), "styles"], "styles", "220202030000000,0,earthbound"),
        ([*key("Down"), *key("Right"), "styles"], "styles", "220202220000000,0,earthbound"),
        ([*key("Right"), "styles"], "styles", "220203330000000,0,earthbound"),
        # That mix has no name: it is saved, comes back after the others, and is there next time
        ([*key("Escape"), *key("Up"), *key("Up"), *key("Right"), *key("Up")], "random-new", 12),
        ([*key("Left"), *key("Right"), *key("Return")], "random-new", 12),
        ([*key("Up"), *key("Right"), "styles"], "styles", "220202000000000,0,earthbound"),
        ([*key("Left"), "styles"], "styles", "220203330000000,0,earthbound"),
        ([*key("Left"), "styles"], "styles", "000000000022222,0,earthbound"),
        (key("Escape"), "random-new", 0),
        # A surprise is a mix without a name, so Classic comes after it, and it is there again before Classic
        ([*key("Up") * 4, *key("Return")], "random-new", 5),
        ([*key("Down") * 4, *key("Right"), *key("Down"), *key("Down")], "random-new", 11),
        ([*key("Right"), "styles"], "styles", "220202000000000,0,earthbound"),
        ([*key("Escape"), *key("Escape")], "random", 0),
        ([*key("Down"), *key("Return")], "random-code", 0),
        ([*key("k"), *key("3"), *key("o"), *key("l")], "random-code", 4),  # o is 0 and l is 1
        (["random"], "random", "K301        ,none"),
        (key("u"), "random-code", 4),  # never part of a code
        ([*key("Backspace"), *key("Backspace")], "random-code", 2),
        (["random"], "random", "K3          ,none"),
        (key("Down"), "random-code", 2),
        (key("Return"), "random-code", 3),
        (["random"], "random", "K3Z         ,none"),
        (["copy K3F7-0000-1234", *key("Ctrl+V")], "random-code", 12),
        (["random"], "random", "K3F700001234,none"),
        (key("Return"), "random-code", 12),  # a typo does not start
        (key("Up"), "random-code", 11),
        ([*key("Right"), *key("Right")], "random-code", 13),
        (key("Right"), "random-code", 0),
        (key("Left"), "random-code", 13),
        (key("Return"), "random", 1),
        (key("Escape"), "extra", 0),
    ],
    # With Redux the game can be changed, and its codes are fine too
    "random-redux": [
        ([*EXTRAS, *key("Return"), *key("Return")], "random-new", 0),
        ([*key("Return"), *key("Return"), "styles"], "styles", "220202000000000,0,redux"),
        ([*key("Left"), "styles"], "styles", "220202000000000,0,earthbound"),
        ([*key("Escape"), *key("Escape")], "random", 0),
        ([*key("Down"), *key("Return"), "copy 0000-g000-001y", *key("Ctrl+V")], "random-code", 12),
        (["random"], "random", "0000G000001Y,none"),
    ],
    # One of the four can look like any of the characters that come with the game
    "characters": [
        ([*EXTRAS, *key("Return"), *key("Return"), *key("Up") * 6], "random-new", 3),
        ([*key("Return"), *key("Up"), *key("Right")], "random-new", 13),  # opens with Enter only
        (key("Return"), "random-party", 0),
        (key("Up"), "random-party", 4),
        (key("Left"), "random-party", 5),
        (key("Up"), "random-party", 3),
        (key("Up"), "random-party", 2),
        (key("Return"), "sprites", 0),  # no change
        ([*key("Right"), *key("Down")], "sprites", 7),
        (key("PageDown"), "sprites", 31),
        (key("PageUp"), "sprites", 7),
        (key("c"), "sprites", FIRST_C),
        (key("Escape"), "random-party", 2),
        ([*key("Return"), *key("c"), *key("Return")], "random-party", 2),
        (key("Return"), "sprites", FIRST_C),  # picked before
        ([*key("2"), *key("Left"), *key("Return")], "random-party", 2),
        (key("Return"), "sprites", 1),  # random
        (key("Escape"), "random-party", 2),
        ([*key("Up"), *key("Return"), *key("c"), *key("Return")], "random-party", 1),
        # A surprise leaves that one alone and makes the others random
        ([*key("Escape"), *key("Escape"), *key("Down"), *key("Down"), *key("Return")], "random-new", 5),
        ([*key("Up"), *key("Up"), *key("Return"), *key("Up"), *key("Return"), *key("Return")], "sprites", 1),
        ([*key("Escape"), *key("Down"), *key("Return")], "sprites", FIRST_C),
        ([*key("Escape"), *key("Down"), *key("Down"), *key("Return")], "sprites", 1),
        (key("Escape"), "random-party", 3),
        (key("Escape"), "random-new", 13),
        ([*key("Escape"), *key("Escape")], "random", 0),
    ],
    # Six adventures: four in view, the last one played on top
    "random-saved": [
        ([*EXTRAS, *key("Return")], "random", 2),
        (["random"], "random", f"            ,{ADVENTURES[0]}"),
        (key("Down") * 3, "random", 5),
        (key("Down"), "random", 5),
        (["random"], "random", f"            ,{ADVENTURES[1]}"),
        (key("Down"), "random", 5),
        (key("Down"), "random", 6),
        (["random"], "random", f"            ,{ADVENTURES[2]}"),
        (key("Up") * 4, "random", 2),
        (key("Up"), "random", 2),
        (["random"], "random", f"            ,{ADVENTURES[1]}"),
        (["wheel -5", "wait 3", "random"], "random", f"            ,{ADVENTURES[2]}"),
        (["wheel 5", "wait 3", "random"], "random", f"            ,{ADVENTURES[0]}"),
        # A finger does the same, and picks nothing on the way
        (
            ["touch 300 250", "drag 300 150", "wait 30", "lift 300 150", "wait 3", "random"],
            "random",
            f"            ,{ADVENTURES[2]}",
        ),
        (
            ["touch 300 150", "drag 300 250", "wait 30", "lift 300 250", "wait 3", "random"],
            "random",
            f"            ,{ADVENTURES[0]}",
        ),
        ([*key("Up"), *key("Up"), *key("Up")], "random", 7),
        (key("Up"), "random", 6),
        (key("Return"), "extra", 0),
    ],
    # A new version adds a row under the others
    "update": [
        (["wait 30", *key("Down")], "main", COMPARE),
        (key("Down"), "main", UPDATE),
        (key("Down"), "main", UPDATE),
        (key("Right"), "main", UPDATE),
        (key("Up"), "main", COMPARE),
        (key("Up"), "main", EARTHBOUND),
        (["size 768 672", "wait 3", f"mouse {3 * 128} {3 * 195}", "wait 3"], "main", UPDATE),
        ([f"mouse {3 * 215} {3 * 154}", "wait 3"], "main", QUIT),
        (key("Down"), "main", UPDATE),
        (key("Escape"), "main", QUIT),
        ([*key("Left"), *key("Return")], "options", 0),
        (key("Up"), "options", 5),
    ],
    "pad-xbox": pad("xbox", "a", "b"),
    "pad-ps5": pad("ps5", "a", "b"),
    "pad-switch2": pad("switch2", "b", "a"),
    **{f"mouse-{w}x{h}": pointer(w, h) for w, h in [(800, 448), (1920, 1080), (768, 672), (1080, 1920)]},
}


if sys.platform != "linux":
    del CASES["random-saved"], CASES["characters"], CASES["rush-redux"]  # these need a data folder of their own


def forget_setup():
    """Away with the setup and characters that the last run saved in the QA build's own data folder."""
    info = subprocess.check_output([EXE, "--profile-info"], text=True)  # noqa: S603
    pack = Path(dict(line.split("=", 1) for line in info.splitlines())["pack"])
    for name in ("randomizer-setup.txt", "characters.txt"):
        (pack.parents[1] / "Launcher" / name).unlink(missing_ok=True)


def stop_started_game(menu):
    """On Windows a game that the menu starts is a process of its own, and outlives it."""
    if sys.platform != "win32":
        return
    find = f"Get-CimInstance Win32_Process -Filter 'ParentProcessId={menu}'"
    path = str(EXE.resolve()).replace("'", "''")
    ours = f"Where-Object {{ $_.ExecutablePath -eq '{path}' }}"  # Windows gives old ids to new programs
    stop = f"{find} | {ours} | ForEach-Object {{ Stop-Process -Id $_.ProcessId -Force }}"
    subprocess.run(["powershell", "-NoProfile", "-Command", stop], check=False, capture_output=True)  # noqa: S603, S607


def data_folder(home, adventures):
    """A data folder with the same game data and a save in each of adventures."""
    for game in ("earthbound", "redux"):
        info = [
            subprocess.check_output([EXE, "--game", game, "--profile-info"], env=env, text=True)  # noqa: S603
            for env in (os.environ, {**os.environ, "XDG_DATA_HOME": str(home)})
        ]
        real, ours = (Path(dict(line.split("=", 1) for line in i.splitlines())["pack"]) for i in info)
        ours.parent.mkdir(parents=True, exist_ok=True)
        if real.exists():
            ours.symlink_to(real)
        if game == "earthbound":
            for age, code in enumerate(adventures):
                save = ours.parent / "random" / code / "earthbound.srm"
                save.parent.mkdir(parents=True)
                save.write_bytes(b"")
                os.utime(save, (1_800_000_000 - age * 100,) * 2)


def run(name, lines, folder):
    script = folder / f"{name}.txt"
    script.write_text("\n".join(["wait 3", *lines, "quit"]) + "\n")
    env = {
        **os.environ,
        "EB_SELECTOR_SCRIPT": str(script),
        "SDL_VIDEODRIVER": "dummy",
        "SDL_AUDIODRIVER": "dummy",
        "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS": "1",
    }
    env["EB_SELECTOR_REDUX"] = "native" if name.endswith("redux") else "preview"
    env.pop("SATURNVALLEY_ACTIVE", None)
    env.pop("SATURNVALLEY_UPDATE_REPLY", None)
    if sys.platform == "linux":
        env["XDG_DATA_HOME"] = str(folder / f"{name}-data")
        data_folder(folder / f"{name}-data", ADVENTURES if name == "random-saved" else [])
        if name == "rush-redux":
            info = subprocess.check_output([EXE, "--profile-info"], env=env, text=True)  # noqa: S603
            pack = Path(dict(line.split("=", 1) for line in info.splitlines())["pack"])
            times = pack.parents[1] / "Launcher/boss-rush.txt"
            times.parent.mkdir(parents=True, exist_ok=True)
            times.write_text(
                "earthbound normal 2 754 3 9:700 10:54\nnonsense\nredux normal 1 1200 2\nearthbound normal 9 5 1\n"
                "earthbound normal 5 90000 1\nearthbound slow 1 5 1\nredux survival 3 800 2\nredux one 30 9 0\n"
            )
    if name.startswith("update"):
        reply = folder / "reply.json"
        reply.write_text('{"tag_name": "v99.0.0"}')
        env["SATURNVALLEY_UPDATE_REPLY"] = str(reply)
    out = folder / f"{name}.out"
    with out.open("w") as f:
        proc = subprocess.Popen([str(EXE)], cwd=folder, env=env, stdout=f, stderr=subprocess.STDOUT)  # noqa: S603
        try:
            code = proc.wait(45)
        except subprocess.TimeoutExpired:  # a wrong press can start a game: show where it went wrong
            proc.kill()
            proc.wait()
            code = 0
        stop_started_game(proc.pid)
    text = out.read_text(errors="replace")
    assert code == 0, f"{name}: exit {code}\n{text[-1000:]}"
    return [line for line in text.splitlines() if line.startswith("SELECTOR")]


def check(name, folder):
    lines, want = [], []
    for steps, screen, row in CASES[name]:
        asks = screen == "song" or isinstance(row, str)  # the steps print it themselves
        lines += [*steps] if asks else [*steps, "state"]
        want.append(f"SELECTOR {screen} {row}" if asks else f"SELECTOR {screen} row={row}")
    got = run(name, lines, folder)
    for i, expected in enumerate(want):
        actual = got[i] if i < len(got) else "nothing"
        if CASES[name][i][2] is None:  # held: only that it moved on
            assert int(actual.rpartition("=")[2]) > 3, f"{name}, step {i}: got {actual}"
            continue
        assert actual == expected, f"{name}, step {i} {CASES[name][i][0]}: want {expected}, got {actual}"
    return len(want)


def main():
    with tempfile.TemporaryDirectory(prefix="selector-", ignore_cleanup_errors=True) as scratch:
        folder = Path(scratch)
        if sys.platform != "linux":
            forget_setup()
        with ThreadPoolExecutor(os.cpu_count()) as pool:
            runs = [pool.submit(check, name, folder) for name in CASES]
        failed = [str(r.exception()) for r in runs if r.exception()]
        assert not failed, "\n".join(failed)
        total = sum(r.result() for r in runs)
        if len(sys.argv) > 1:
            out = Path(sys.argv[1]).resolve()
            out.mkdir(parents=True, exist_ok=True)
            lines = []
            for size in SIZES:
                lines += [f"size {size}", "wait 5", f"shot {out.as_posix()}/{size.replace(' ', 'x')}.bmp", "wait 2"]
            shots = run("shots", lines, folder)
            assert sum(" shot ok " in line for line in shots) == len(SIZES), shots
            run("update-shot", ["size 768 672", "wait 30", f"shot {out.as_posix()}/update.bmp", "wait 2"], folder)
    print(f"{total} navigation checks in {len(CASES)} runs")
    print("selector check passed")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as e:
        print(f"FAIL: {e}")
        sys.exit(1)
