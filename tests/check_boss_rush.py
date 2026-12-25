"""Boss rushes: every course from its first boss to its results, a lost fight, and the best times.

    python tests/check_boss_rush.py [COURSE...]

Linux only, because every run gets its own XDG_DATA_HOME. Runs without a window and needs
the isolated build, EB_PACK, REDUX_PACK and SV_PLAYTEST_SAVES. Enemies go down in one hit,
except Master Belch, who gets his honey first, and Giygas: Paula prays until he is gone. So this tells nothing about how hard a fight is.
It also checks that a rush leaves the player's saves and enemy book as they were.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_redux_dialogue import EXE, playtest_saves

GAMES = {"earthbound": "EB_PACK", "redux": "REDUX_PACK"}
FIGHTS = {1: 9, 2: 8, 3: 8, 4: 8, 5: 25}
SAVE = "earthbsave32-LumineHall"
BOOK = "SaturnValley enemy book 1\n5 7\n"


class Rush:
    """One program run, driven a few script commands at a time."""

    def __init__(self, folder, game, course, times=""):
        self.name = f"{game} course {course}"
        self.game, self.course = game, course
        self.work = folder / f"{game}-{course}"
        self.env = {**os.environ, "XDG_DATA_HOME": str(self.work)}
        args = [EXE, "--game", game]
        info = subprocess.check_output([*args, "--profile-info"], env=self.env, text=True)  # noqa: S603
        paths = dict(line.split("=", 1) for line in info.splitlines())
        pack = Path(paths["pack"])
        pack.parent.mkdir(parents=True, exist_ok=True)
        pack.symlink_to(Path(os.environ[GAMES[game]]).resolve())
        save = playtest_saves() / SAVE / "earthbound.srm"
        self.own = [
            self.work / "earthbound.srm",
            self.work / Path(paths["save"]).name,
            pack.parent / Path(paths["save"]).name,
        ]
        for place in self.own:
            shutil.copy(save, place)
        self.save = save.read_bytes()
        self.book = pack.parent / "enemies.txt"
        self.book.write_text(BOOK)
        self.times = pack.parents[1] / "Launcher/boss-rush.txt"
        self.times.parent.mkdir(parents=True, exist_ok=True)
        if times:
            self.times.write_text(times)
        os.mkfifo(self.work / "fifo")
        self.log, self.steps, self.prayed = [], 0, False
        self.proc = subprocess.Popen(  # noqa: S603
            [*args, "--boss-rush", str(course), "--headless", "--no-mods", "--session", "fifo"],
            cwd=self.work, env=self.env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace",
        )  # fmt: skip
        self.fifo = (self.work / "fifo").open("w")

    def do(self, *lines):
        self.steps += 1
        self.fifo.write("\n".join([*lines, f"sync {self.steps}", ""]))
        self.fifo.flush()
        out = []
        for line in self.proc.stdout:
            self.log.append(line)
            if line.startswith(f"SYNC {self.steps}"):
                return "".join(out)
            out.append(line)
        raise AssertionError(f"{self.name}: the game ended\n{''.join(self.log[-20:])}")

    def look(self):
        shown = self.do("state", "text")
        return shown, re.search(r"modes=\[(.*?)\]", shown)[1].split(">")

    def giygas(self, shown, enemies):
        """Wear him down to where only prayers help, then pray."""
        hero = re.search(r"WIN w1\d\*? \[(\w+)\]", shown)
        self.do(*(f"status {who} 1 0" for who in range(1, 5)), "heal")
        if len(enemies) > 1:  # Pokey is still beside him
            self.do("ehp 1 1", "press A", "wait 12", "press RIGHT", "wait 6", "press A")
        elif int(enemies[0][1]) > 300 and not self.prayed:
            self.do("ehp 0 200", "press A", "wait 12", "press A")
        else:
            self.prayed = True
            pray = ["press RIGHT"] if hero and hero[1] == "Paula" else []
            self.do("press DOWN", "press RIGHT", *pray, "press A")

    def fight(self, lose=False):
        """From the question before a fight to the next one, or to the results."""
        self.do("wait 40", "press A", "until in:BATTLE_MENU 6000 advance")
        waits, honey = 0, False
        for _ in range(600):
            shown, modes = self.look()
            if modes == ["OVERWORLD", "SELECTION_MENU"]:
                return shown
            if "BATTLE_MENU" in modes:
                enemies = re.findall(r"\[\d+\] (.*?) hp=(\d+)/", shown)
                if lose:
                    self.do(*(f"hp {who} 1" for who in range(1, 5)), "press RIGHT", "press DOWN", "press A")
                elif any("Giygas" in name for name, _ in enemies):
                    self.giygas(shown, enemies)
                elif enemies[0][0] == "Master Belch" and not honey:  # nothing hurts him before he has it
                    honey = True
                    goods = self.do("wait 30", "press RIGHT", "wait 30", "press A", "wait 30", "text")
                    assert "[Jar of Fly Honey]" in goods, f"{self.name}: {goods}"
                    self.do("press DOWN", "wait 8", "press DOWN", "wait 8", "press A", "wait 20", "press A")
                else:
                    self.do(*(f"ehp {i} 1" for i in range(len(enemies))), "press A", "wait 12", "press A")
                self.do("wait 14", "until input 4000 advance")
            else:
                waits = waits + 1 if modes[-1] == "ACTIONSCRIPT_WAIT" else 0
                assert waits < 6, f"{self.name}: stuck in {modes}\n{''.join(self.log[-20:])}"
                self.do("press A", "until input 900 advance")
        raise AssertionError(f"{self.name}: the fight does not end\n{shown}")

    def play(self, shown):
        """Every fight of the course. Returns the results."""
        fights = FIGHTS[self.course]
        for number in range(1, fights + 1):
            asked = re.search(r"\[Boss (\d+) of (\d+)\]\| (.*)", shown)
            assert asked and asked.group(1, 2) == (str(number), str(fights)), f"{self.name}, fight {number}: {shown}"
            assert "[Fight]" in shown, shown
            self.bosses.append(asked[3].split("  ")[0])
            shown = self.fight()
        return shown

    def check(self):
        self.bosses = []
        shown, _ = self.start()
        # Hard mode is not for a rush, or best times would not compare
        look = [f"enemy {enemy}" for enemy in (1, 37, 55)]
        normal, hard = self.do(*look), self.do("setting gameplay.hard_mode 1", "wait 5", *look)
        assert normal.count("ENEMY") == 3 and normal in hard, f"{self.name}: {normal}, with hard mode {hard}"
        if self.course == 1:
            again = self.fight(lose=True)
            assert "[Boss 1 of 9]" in again and "[Try again]" in again, f"{self.name}: lost, then {again}"
            shown = again.replace("[Try again]", "[Fight]")
        results = self.play(shown)
        assert "New best time!" in results and "[Play again]" in results, f"{self.name}: {results}"
        assert ("Fights lost: 1" if self.course == 1 else "Not one fight lost!") in results, results
        times = self.times.read_text().splitlines()
        mine = [line for line in times if line.startswith(f"{self.game} {self.course} ")]
        assert len(mine) == 1 and int(mine[0].split()[2]) > 600 * FIGHTS[self.course] / 9, times
        assert "redux 9" not in " ".join(times), times
        others = [line for line in OTHERS.splitlines() if not line.startswith(f"{self.game} {self.course} ")]
        assert set(others) <= set(times), times
        if self.course == 1:
            again = self.do("wait 40", "press A", "wait 60", "until input 900", "state", "text")
            assert "[Boss 1 of 9]" in again and "0:00.0" in again, f"{self.name}: play again shows {again}"
        self.fifo.write("end\n")
        self.fifo.close()
        self.proc.stdout.read()
        assert self.proc.wait(20) == 0, f"{self.name}: exit {self.proc.returncode}"
        for place in self.own:
            assert place.read_bytes() == self.save, f"{self.name}: {place} changed"
        assert self.book.read_text() == BOOK, f"{self.name}: the enemy book changed"
        new = [p for p in self.work.rglob("*") if p.suffix in (".srm", ".state") and p not in self.own]
        assert not new, f"{self.name}: new files {new}"
        return f"{self.name}: {', '.join(self.bosses)}"

    def start(self):
        self.do("until input 900")
        return self.look()


OTHERS = "earthbound 1 999999\nredux 2 999999\nearthbound 4 999999\n"  # slow times: every run beats its own


def main():
    courses = [int(arg) for arg in sys.argv[1:]] or list(FIGHTS)
    folder = Path(tempfile.mkdtemp(prefix="rush-"))
    print("logs in", folder)

    def run(job):
        rush = Rush(folder, *job, OTHERS)
        try:
            return rush.check(), None
        except AssertionError as e:
            return None, str(e)
        finally:
            rush.proc.kill()
            (rush.work / "test.log").write_text("".join(rush.log))

    # The long ones first
    jobs = [(game, course) for course in sorted(courses, reverse=True) for game in GAMES]
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        done = list(pool.map(run, jobs))
    for good, _ in done:
        if good:
            print(good)
    failed = [bad for _, bad in done if bad]
    assert not failed, "\n".join(failed)
    print(len(jobs), "rushes passed")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as e:
        print("FAIL:", e)
        sys.exit(1)
