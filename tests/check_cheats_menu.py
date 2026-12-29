"""Drive F1 > Cheats in both games, by keyboard, controller and mouse.

    python tests/check_cheats_menu.py [SHOT_DIR]

Runs without a window, like check_selector.py. Needs the isolated build,
REDUX_PACK and SV_PLAYTEST_SAVES. With SHOT_DIR it also saves pictures.
"""

import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import SAVE, scratch_save
from check_redux_dialogue import EXE, LOAD, PACK, playtest_saves

CASEY_BAT = 27
CHEATS_TAB = 4


def tap(button, times=1):
    return [f"vpad {button} 1", "wait 3", f"vpad {button} 0", "wait 3"] * times


def key(name, times=1):
    return [f"key {name}", "wait 3"] * times


def click(x, y):
    return [f"winclick {x} {y}", "wait 5"]


def tab(number):
    """Down the list of tabs, then into the page."""
    return [*key("Down", number), *key("Right")]


def pad_tab(number):
    return [*tap("rightshoulder", number), *tap("dpright")]


def shot(name):
    return [f"winshot {name}.bmp", "wait 3"]


ROOM = ["flag 11 1", "teleport 2024 1488 4", "wait 60", "until idle 600", "goods", "money 100"]
# The rows are Heal party, Add $1,000, Give item, Set level and then the switches.
# Keyboard: the tab, the money row, then find an item by typing its name.
KEYBOARD = [
    *ROOM,
    *key("F1"),
    "wait 10",
    *tab(CHEATS_TAB),
    *shot("cheats"),
    *key("Down"),
    *key("Return", 2),
    *shot("money"),
    *key("Down"),
    *key("Return"),
    *shot("items"),
    *(line for c in "CASEY" for line in key(c)),
    *shot("search"),
    *key("Down"),
    *key("Return"),
    *shot("given"),
    *key("Escape"),
    *shot("back"),
    *key("Escape", 2),
    "wait 10",
    "money",
    "goods",
    "state end",
]
# Controller: Right on an item turns the page to the next group. Back returns to the cheats, then the tabs, then closes.
PAD = [
    *ROOM,
    "vpad add xbox",
    "wait 5",
    *tap("guide"),
    "wait 10",
    *pad_tab(CHEATS_TAB),
    *tap("dpdown", 2),
    *tap("a"),
    *tap("dpright", 2),
    *shot("food"),
    *tap("dpdown", 3),
    *shot("food-row"),
    *tap("a"),
    *shot("food-given"),
    *tap("dpright", 5),
    *shot("other"),
    *tap("b", 3),
    "wait 10",
    "goods",
    "state end",
]
# In a battle, items wait and money does not.
BATTLE = [
    "flag 11 0",
    "heal",
    "teleport 864 8480 4",
    "wait 30",
    "egroup 369",
    "until battle 90 LEFT",
    "wait 20",
    "until input 1500",
    "goods",
    "money 100",
    *key("F1"),
    "wait 10",
    *tab(CHEATS_TAB),
    *shot("battle"),
    # Heal party, Give item and Set level are greyed out, so the cursor starts on the money
    *key("Return"),
    *key("Escape", 2),
    "wait 5",
    "money",
    "goods",
]
# Mouse, in the default 1200x672 window: tab, money, the item list, the next group, its first item.
# The runs share one settings.ini, so SMALL's window can reach the others: ask for the size.
MOUSE = [
    "setting video.aspect 3",
    "setting video.window_scale 3",
    *ROOM,
    *key("F1"),
    "wait 10",
    *(line for x, y in ((220, 236), (500, 110), (500, 152), (1018, 110), (440, 152)) for line in click(x, y)),
    *shot("mouse"),
    *key("Escape", 3),
    "wait 10",
    "money",
    "goods",
    "state end",
]
# The smallest window
SMALL = ["setting video.aspect 1", "setting video.window_scale 1", *KEYBOARD]
# Heal party, then Set level: Paula, ten levels up with the keyboard and three back, and Esc out again.
LEVEL = [
    *ROOM,
    "status 1 1 5",
    "hp 1 9",
    "wait 5",
    *key("F1"),
    "wait 10",
    *tab(CHEATS_TAB),
    *key("Return"),
    *shot("healed"),
    *key("Down", 3),
    *key("Return"),
    *key("Right"),
    *key("Down"),
    *key("Right", 10),
    *key("Left", 3),
    *key("Down"),
    "party",
    *key("Return"),
    *shot("level"),
    *key("Escape", 3),
    "wait 10",
    "party",
    "state end",
]
CASES = {"keyboard": KEYBOARD, "pad": PAD, "battle": BATTLE, "mouse": MOUSE, "small": SMALL, "level": LEVEL}


def run(folder, game, name):
    work = folder / f"{game}-{name}"
    work.mkdir()
    (work / "earthbound.srm").write_bytes((playtest_saves() / SAVE / "earthbound.srm").read_bytes())
    script = work / "test.play"
    script.write_text("\n".join([*LOAD, *CASES[name], "quit", ""]), encoding="ascii")
    pack = PACK if game == "redux" else os.environ.get("EB_PACK")
    env = {
        **os.environ,
        "SDL_VIDEODRIVER": "dummy",
        "SDL_AUDIODRIVER": "dummy",
        "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS": "1",
    }
    proc = subprocess.run(  # noqa: S603
        [EXE, "--game", game, "--no-mods", *(["--pack", pack] if pack else []), "--input", script],
        cwd=work,
        env=env,
        capture_output=True,
        text=True,
        timeout=120,
    )
    trace = proc.stdout + proc.stderr
    (work / "test.log").write_text(trace, encoding="utf-8")
    assert not proc.returncode and not re.search(r"ERR |TIMEOUT|WARNING|FATAL", trace), (game, name, trace[-3000:])
    return trace


def main():
    folder = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(tempfile.mkdtemp(prefix="cheats-menu-"))
    folder.mkdir(parents=True, exist_ok=True)
    print("logs in", folder)
    games = ("earthbound", "redux")
    with scratch_save(), ThreadPoolExecutor(6) as pool:
        jobs = {(g, n): pool.submit(run, folder, g, n) for g in games for n in CASES}
        traces = {key: job.result() for key, job in jobs.items()}
    failed = 0
    for (game, name), trace in traces.items():
        money = [int(m) for m in re.findall(r"^MONEY (\d+)", trace, re.M)]
        lists = re.findall(r"^GOODS 1:(.*)", trace, re.M)
        gained = [x for x in lists[-1].split() if x not in lists[0].split()] if lists else []
        if name in ("keyboard", "small"):
            good = (
                money == [100, 2100]
                and lists[1].split().count(str(CASEY_BAT)) == lists[0].split().count(str(CASEY_BAT)) + 1
                and "idle=yes" in trace.split("STATE end")[1]
            )
        elif name == "pad":
            good = len(gained) == 1 and "idle=yes" in trace.split("STATE end")[1]
        elif name == "level":
            levels = [int(x) for x in re.findall(r"^PARTY 2 in=1 level (\d+)", trace, re.M)]
            hp, most, sick = re.findall(r"^PARTY 1 .* hp (\d+)/(\d+) .* afflictions (\d+)", trace, re.M)[-1]
            good = (
                levels[1] == levels[0] + 7 and hp == most and sick == "0" and "idle=yes" in trace.split("STATE end")[1]
            )
        elif name == "mouse":
            good = money == [100, 1100] and len(lists[1].split()) == 14 and lists[1].split().count("0") == 1
        else:
            good = money == [100, 1100] and lists[0] == lists[1]
        failed += not good
        print("ok  " if good else "FAIL", game, name, money, "gained", gained)
    if failed:
        raise SystemExit(f"{failed} failed")
    print("cheats menu check passed")


if __name__ == "__main__":
    main()
