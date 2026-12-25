"""The enemy book: what a battle writes into it, and its pages in the Museum.

    python tests/check_enemy_book.py [SHOT_DIR]

Needs the isolated Linux build, EB_PACK, REDUX_PACK and SV_PLAYTEST_SAVES, like
check_rewind.py. Every run gets its own data folder. With SHOT_DIR it also saves
pictures of the pages.
"""

import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import FIGHT, SAVE, WIN
from check_redux_dialogue import EXE, LOAD, playtest_saves
from check_selector import key

HEAD = "SaturnValley enemy book 1\n"
GAMES = {"earthbound": "EB_PACK", "redux": "REDUX_PACK"}
FOBBY, CARBON_DOG = 99, 27
DIAMOND_DOG = {"earthbound": 190, "redux": 83}  # EarthBound's battle turns the dog into its copy
MASH = ["press A", "wait 12"]


def fight(group, *steps):
    return [*FIGHT[:-3], f"egroup {group}", "until battle 90 LEFT", "wait 20", "until input 1500", *steps]


# What to do in the game, and the enemies that should be in its book afterwards
SCENES = {
    "win": ([*FIGHT, "state battle", *WIN], lambda game: {FOBBY: 2}),
    "win-again": ([*FIGHT, *WIN], lambda game: {5: 7, 171: 2, FOBBY: 2}),
    "walk": (["flag 11 1", "wait 60"], lambda game: None),
    "quit": ([*FIGHT, "state battle"], lambda game: None),
    # One of the two goes down, and then the game closes
    "half": ([*FIGHT, "ehp 0 1", "ehp 1 9999 9999", *MASH * 45, "state battle"], lambda game: {FOBBY: 1}),
    "dogs": (
        fight(471, "ehp 0 1", *MASH * 60, "state battle", "ehp 0 1", "until idle 9000 A*|-"),
        lambda game: {CARBON_DOG: 1, DIAMOND_DOG[game]: 1},
    ),
}
OLD_BOOK = HEAD + "5 7\n171 2\nrubbish\n900 3\n"


def home(folder, name, book=None):
    """A data folder with both packs and, if given, the text of each game's book."""
    data = folder / name
    env = {**os.environ, "XDG_DATA_HOME": str(data)}
    books = {}
    for game, pack in GAMES.items():
        info = subprocess.check_output([EXE, "--game", game, "--profile-info"], env=env, text=True)  # noqa: S603
        ours = Path(re.search(r"^pack=(.*)", info, re.M)[1])
        ours.parent.mkdir(parents=True, exist_ok=True)
        ours.symlink_to(Path(os.environ[pack]).resolve())
        books[game] = ours.parent / "enemies.txt"
        if book is not None:
            books[game].write_text(book)
    return env, books


def play(folder, game, scene, book=None):
    env, books = home(folder, f"{game}-{scene}", book)
    work = folder / f"{game}-{scene}"
    save = (playtest_saves() / SAVE / "earthbound.srm").read_bytes()
    for place in (work / "earthbound.srm", books["redux"].parent / "redux.srm"):
        place.write_bytes(save)
    script = work / "test.play"
    script.write_text("\n".join([*LOAD, *SCENES[scene][0], "quit", ""]))
    proc = subprocess.run(  # noqa: S603
        [EXE, "--game", game, "--headless", "--no-mods", "--input", script],
        cwd=work, env=env, capture_output=True, text=True, timeout=60,
    )  # fmt: skip
    trace = proc.stdout + proc.stderr
    (work / "test.log").write_text(trace)
    assert not proc.returncode, (game, scene, trace[-2000:])
    text = books[game].read_text() if books[game].exists() else None
    got = text and {int(a): int(b) for a, b in (line.split() for line in text.removeprefix(HEAD).splitlines())}
    want = SCENES[scene][1](game)
    battle = re.findall(r"^(?:STATE|ENEMIES|UNTIL TIMEOUT|ERR).*", trace, re.M)[-3:]
    assert got == want, f"{game} {scene}: want {want}, got {got}; {battle}"


def pages(folder, game, shots):
    """The Museum's pages for a book with three enemies in it, one of them the boss that ends the game."""
    env, _ = home(folder, f"{game}-pages", HEAD + "5 7\n7 1\n218 1\n")
    work = folder / f"{game}-pages"
    script = work / "test.txt"
    env |= {
        "EB_SELECTOR_SCRIPT": str(script),
        "EB_SELECTOR_REDUX": "native",
        "SDL_VIDEODRIVER": "dummy",
        "SDL_AUDIODRIVER": "dummy",
    }

    def shot(name):
        return ["wait 40", f"shot {shots}/{game}-{name}.bmp", "wait 3"] if shots else []

    steps = ["wait 3", "size 1024 896", *key("Down"), *key("Right") * 2, *key("Return")]
    if game == "redux":
        steps += [*key("Up"), *key("Up"), *key("Return"), *key("Down"), *key("Down")]
    steps += [*shot("museum"), *key("Down") * 5, *key("Return"), "state", *key("Return"), "state"]  # 0 is not beaten
    steps += [*key("Down"), *shot("book"), *key("Return"), "state", *shot("page")]  # 4, Black Antoid
    steps += [*key("Right"), "state", *key("Right"), "state", *shot("boss"), *key("Right"), "state"]
    steps += [*key("Left"), "state", *key("Escape"), "state", *key("Escape"), "state", "quit"]
    script.write_text("\n".join(steps) + "\n")
    proc = subprocess.run([EXE], cwd=work, env=env, capture_output=True, text=True, timeout=60)  # noqa: S603
    got = re.findall(r"^SELECTOR (\S+ row=\d+)", proc.stdout, re.M)
    boss = {"earthbound": 158, "redux": 161}[game]
    want = ["sprites row=0", "sprites row=0", "enemy row=4", "enemy row=6", f"enemy row={boss}", "enemy row=4"]
    want += [f"enemy row={boss}", f"sprites row={boss}", "museum row=5"]
    assert got == want, f"{game} pages: want {want}, got {got}; {proc.stderr[-500:]}"


def swipe(x0, y0, x1, y1):
    """A finger that crosses the screen and rests before it lifts, so the list doesn't roll on."""
    path = [f"drag {x0 + (x1 - x0) * i // 6} {y0 + (y1 - y0) * i // 6}" for i in range(1, 7)]
    return [f"touch {x0} {y0}", "wait 1", *path, "wait 60", f"lift {x1} {y1}", "wait 3"]


def tap(x, y):
    return [f"touch {x} {y}", "wait 2", f"lift {x} {y}", "wait 3"]


def fingers(folder, game, shots):
    """The Museum's lists and the enemy pages by touch, without a key or button."""
    env, _ = home(folder, f"{game}-touch", HEAD + "".join(f"{i} 1\n" for i in range(1, 230)))
    work = folder / f"{game}-touch"
    script = work / "test.txt"
    env |= {
        "EB_SELECTOR_SCRIPT": str(script),
        "EB_SELECTOR_REDUX": "native",
        "SDL_VIDEODRIVER": "dummy",
        "SDL_AUDIODRIVER": "dummy",
    }
    # Pixels at this size: a list row is 120 for enemies, 90 for sprites and 48 for songs
    steps = ["wait 3", "size 1024 896", *key("Down"), *key("Right") * 2, *key("Return")]
    if game == "redux":
        steps += [*key("Up"), *key("Up"), *key("Return"), *key("Down"), *key("Down")]
    steps += [*key("Down") * 5, *key("Return")]
    up, down = swipe(300, 560, 300, 320), swipe(300, 320, 300, 560)
    steps += [*up, "top", *up, "top", *down, "top", "state", *down, *down, "top"]  # moves, picks nothing
    steps += ["touch 300 560", "wait 1", "drag 300 480", "wait 1", "drag 300 400", "lift 300 400", "wait 200", "top"]
    steps += [*down * 9, "top", *tap(220, 300), "state"]  # opens the first
    steps += [*tap(674, 742), "state", *tap(350, 742), "state"]  # its arrows
    steps += [*swipe(700, 400, 400, 410), "state", *swipe(400, 400, 700, 410), "state"]
    if shots:
        steps += ["wait 40", f"shot {shots}/{game}-touch.bmp", "wait 3"]
    steps += [*tap(512, 742), "state", *tap(512, 742), "state"]  # Back, twice
    steps += [*key("Down"), *key("Return"), *swipe(300, 560, 300, 416), "top", "state"]  # songs
    script.write_text("\n".join([*steps, "quit"]) + "\n")
    proc = subprocess.run([EXE], cwd=work, env=env, capture_output=True, text=True, timeout=60)  # noqa: S603
    got = re.findall(r"^SELECTOR (top \d+|\S+ row=\d+)", proc.stdout, re.M)
    rolled = got.pop(5) if len(got) > 5 else "top 0"
    want = ["top 2", "top 4", "top 2", "sprites row=0", "top 0", "top 0", "enemy row=0", "enemy row=1", "enemy row=0"]
    want += ["enemy row=1", "enemy row=0", "sprites row=0", "museum row=5", "top 3", "music row=0"]
    assert got == want, f"{game} touch: want {want}, got {got}; {proc.stderr[-500:]}"
    assert int(rolled.split()[1]) > 1, f"{game} touch: a flick only moved the list to {rolled}"


def main():
    shots = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else None
    if shots:
        shots.mkdir(parents=True, exist_ok=True)
    folder = Path(tempfile.mkdtemp(prefix="book-"))
    print("logs in", folder)
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        jobs = [
            pool.submit(play, folder, game, scene, OLD_BOOK if scene == "win-again" else None)
            for game in GAMES
            for scene in SCENES
        ]
        jobs += [pool.submit(check, folder, game, shots) for game in GAMES for check in (pages, fingers)]
    failed = [str(job.exception()) for job in jobs if job.exception()]
    assert not failed, "\n".join(failed)
    print(len(jobs), "runs passed")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as e:
        print("FAIL:", e)
        sys.exit(1)
