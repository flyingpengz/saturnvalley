"""Run speed in both games: python tests/check_run_speed.py.

Needs the same isolated build, EB_PACK, REDUX_PACK and SV_PLAYTEST_SAVES as
check_randomizer_play.py. The party runs over open ground at every speed, then at
random through Twoson at the fastest one, where it must never get stuck in a wall.
"""

import os
import random
import re
import shutil
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_cheats import scratch_save
from check_randomizer_play import ALL_FOUR, packs
from check_redux_dialogue import EXE, LOAD, playtest_saves

START = ["flag 11 1", "teleport 2700 3600 4", "wait 20", "run on", "state start"]
WALK = 55  # pixels in 40 frames
SPEEDS = (None, 1.25, 1.5, 1.75, 2, 2.5, 3)


def play(game, speed, steps):
    """Where the party is at each "state"."""
    steps = [f"setting gameplay.run_speed {speed}", "setting cheats.no_enemies 1", *START, *steps, "quit", ""]
    if game == "earthbound":
        steps.insert(0, "setting gameplay.run_button 1")
    else:
        steps.insert(0, "setting gameplay.endless_run 1")
    with tempfile.TemporaryDirectory(prefix="run-speed-") as folder:
        shutil.copy(playtest_saves() / ALL_FOUR / "earthbound.srm", folder)
        Path(folder, "t.play").write_text("\n".join([*LOAD, "wait 30", *steps]), encoding="ascii")
        args = [EXE, "--game", game, "--pack", packs(game), "--no-mods", "--headless", "--input", "t.play"]
        proc = subprocess.run(args, cwd=folder, capture_output=True, text=True, timeout=120)  # noqa: S603
    log = proc.stdout + proc.stderr
    assert not proc.returncode and not re.search("ERR |TIMEOUT|WARNING", log), log[-2000:]
    return [(int(x), int(y)) for x, y in re.findall(r"^STATE .*?pos=\((\d+),(\d+)", log, re.M)]


def check_speed(game, speed):
    run = "RIGHT+Y" if game == "redux" else "RIGHT"
    places = play(game, speed, [f"40 {run}", "state end"])
    moved = places[-1][0] - places[-2][0]
    want = WALK * (SPEEDS[speed] or {"earthbound": 2, "redux": 1.5}[game])
    assert abs(moved - want) <= 1, f"{game}, speed {speed}: {moved} pixels, not {want}"


def check_walls(game, seed):
    rng = random.Random(seed)  # noqa: S311
    steps = []
    for _ in range(45):
        way = rng.choice(("LEFT", "RIGHT", "UP", "DOWN", "LEFT+UP", "RIGHT+DOWN", "LEFT+DOWN", "RIGHT+UP"))
        steps += [f"{rng.randrange(10, 60)} {way}{'+Y' * (game == 'redux')}", "state run"]
    places = play(game, len(SPEEDS) - 1, steps)[-46:]
    still = longest = 0
    for a, b in zip(places, places[1:], strict=False):
        still = still + 1 if a == b else 0
        longest = max(longest, still)
    assert longest < 10, f"{game}, seed {seed}: stuck at {places[-1]}"


def main():
    with scratch_save(), ThreadPoolExecutor(os.cpu_count()) as pool:
        runs = [pool.submit(check_speed, game, n) for game in ("earthbound", "redux") for n in range(len(SPEEDS))]
        runs += [pool.submit(check_walls, game, seed) for game in ("earthbound", "redux") for seed in range(4)]
        for run in runs:
            run.result()
    print("every run speed is right in both games, and nobody gets stuck")


if __name__ == "__main__":
    main()
