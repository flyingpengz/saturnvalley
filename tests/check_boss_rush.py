"""Boss rushes: from the first boss to the results, with every kind of rules, and the records kept.

    python tests/check_boss_rush.py [RUSH...]

A RUSH is what --boss-rush takes: 3, survival-3, hard-3, shuffled-3 or one-17. "lose-1" is a
survival rush of course 1 that ends at its second boss.

Linux only, because every run gets its own XDG_DATA_HOME. Runs without a window and needs
the isolated build, EB_PACK, REDUX_PACK and SV_PLAYTEST_SAVES. Enemies go down in one hit,
except Master Belch, who gets his honey first, and Giygas: Paula prays until he is gone. So
this tells nothing about how hard a fight is.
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
RUSHES = ["5", "3", "4", "2", "1", "hard-3", "survival-3", "shuffled-3", "hard-1", "survival-1", "shuffled-1",
          "lose-1", "one-1", "one-9", "one-25"]  # fmt: skip
SAVE = "earthbsave32-LumineHall"
BOOK = "SaturnValley enemy book 1\n5 7\n"


class Rush:
    """One program run, driven a few script commands at a time."""

    def __init__(self, folder, game, code):
        self.name = f"{game} {code}"
        self.game = game
        self.loses = code.startswith("lose-")
        code = code.replace("lose", "survival")
        self.kind, _, number = ("normal-" + code if code.isdigit() else code).partition("-")
        self.course = int(number)
        self.fights = 1 if self.kind == "one" else FIGHTS[self.course]
        self.work = folder / self.name.replace(" ", "-")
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
        self.times.write_text(OTHERS + f"{game} {RECORDS.get(code, '')}\n")
        os.mkfifo(self.work / "fifo")
        self.log, self.steps, self.prayed = [], 0, False
        self.proc = subprocess.Popen(  # noqa: S603
            [*args, "--boss-rush", code, "--headless", "--no-mods", "--session", "fifo"],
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
                    if self.kind == "survival":  # something to take along
                        most = re.search(r"1:Ness L\d+ HP \d+/(\d+) PP \d+/(\d+)", shown)
                        self.do(f"hp 1 {int(most[1]) // 2}", f"pp 1 {int(most[2]) // 4}")
                    else:
                        self.do("heal")
                    self.do(*(f"ehp {i} 1" for i in range(len(enemies))), "press A", "wait 12", "press A")
                self.do("wait 14", "until input 4000 advance")
            else:
                waits = waits + 1 if modes[-1] == "ACTIONSCRIPT_WAIT" else 0
                assert waits < 6, f"{self.name}: stuck in {modes}\n{''.join(self.log[-20:])}"
                self.do("press A", "until input 900 advance")
        raise AssertionError(f"{self.name}: the fight does not end\n{shown}")

    def play(self, shown, until=99):
        """Every fight of the course. Returns the results."""
        for number in range(1, self.fights + 1):
            title = r"\[One boss\]" if self.kind == "one" else rf"\[Boss {number} of {self.fights}\]"
            asked = re.search(title + r"\| (.*)", shown)
            assert asked, f"{self.name}, fight {number}: {shown}"
            assert "[Fight]" in shown, shown
            self.bosses.append(asked[1].split("  ")[0])
            if self.name.endswith((" 1", "hard-1")) and number > 1:
                pace = "behind" if self.kind == "hard" else "ahead"
                assert re.search(rf"\d:\d\d {pace}", shown), f"{self.name}: no {pace} in {shown}"
            else:
                assert "ahead" not in shown and "behind" not in shown, shown
            hurt = re.search(r"1:Ness L\d+ HP (\d+)/(\d+) PP (\d+)/(\d+)", shown)
            if self.kind == "survival" and number > 1:
                # Every fight leaves Ness with half his HP and a quarter of his PP, or less
                parts = int(hurt[1]) / int(hurt[2]), int(hurt[3]) / int(hurt[4])
                assert parts[0] < 0.6 and parts[1] < 0.3, f"{self.name}, fight {number}: healed\n{shown}"
            else:
                assert hurt[1] == hurt[2] and hurt[3] == hurt[4], f"{self.name}: not healed\n{shown}"
            shown = self.fight(number >= until)
            if number >= until:
                break
        return shown

    def records(self):
        lines = [line.split() for line in self.times.read_text().splitlines()]
        return {tuple(line[:3]): line[3:] for line in lines if len(line) > 3}

    def check(self):
        self.bosses = []
        before = self.records()
        me = (self.game, self.kind, str(self.course))
        shown, _ = self.start()
        # The player's own hard mode is not for a rush, or best times would not compare
        look = [f"enemy {enemy}" for enemy in (1, 37, 55)]
        found, same = self.do(*look), self.do("setting gameplay.hard_mode 1", "wait 5", *look)
        assert found.count("ENEMY") == 3 and found in same, f"{self.name}: {found}, with hard mode {same}"
        self.enemies = found
        loses = self.name.endswith(" 1")
        if loses:
            again = self.fight(lose=True)
            assert "[Boss 1 of 9]" in again and "[Try again]" in again, f"{self.name}: lost, then {again}"
            shown = again.replace("[Try again]", "[Fight]")
        results = self.play(shown, 2 if self.loses else 99)
        after = self.records()
        mine = after.pop(me, None)
        old = before.pop(me, None)
        assert before == after, f"{self.name}: other records changed: {after}"
        assert "[Play again]" in results, f"{self.name}: {results}"
        if self.loses:
            assert "Boss 2 of 9 was too strong" in results and "medal" not in results, results
            assert not mine, f"{self.name}: lost, but kept {mine}"
        elif self.kind == "hard" and self.course == 1:  # its record is out of reach, but not its medal
            assert "Best time  0:09.0" in results and "Gold medal" in results, results
            assert mine[:2] == ["540", "3"] and mine[2:] == old[2:], f"{self.name}: {mine}"
        else:
            assert "New best time!" in results, f"{self.name}: {results}"
            medal = "0" if self.kind == "one" else "2" if loses else "3"
            assert mine[1] == medal, f"{self.name}: medal {mine}"
            assert sum(int(part.split(":")[1]) for part in mine[2:]) == int(mine[0]), f"{self.name}: {mine}"
            assert len(mine) == 2 + self.fights and int(mine[0]) > 400 * self.fights, f"{self.name}: {mine}"
            text = {"0": "[Play again]", "2": "Silver medal", "3": "Gold medal"}[medal]
            assert text in results and ("Fights lost: 1" in results) == loses, results
        if self.course == 1:
            again = self.do("wait 40", "press A", "wait 60", "until input 900", "state", "text")
            first = "[One boss]" if self.kind == "one" else "[Boss 1 of 9]"
            assert first in again and "0:00.0" in again, f"{self.name}: play again shows {again}"
            health = re.search(r"1:Ness L\d+ HP (\d+)/(\d+)", again)
            assert health[1] == health[2], f"{self.name}: play again shows {again}"
        self.fifo.write("end\n")
        self.fifo.close()
        self.proc.stdout.read()
        assert self.proc.wait(20) == 0, f"{self.name}: exit {self.proc.returncode}"
        for place in self.own:
            assert place.read_bytes() == self.save, f"{self.name}: {place} changed"
        assert self.book.read_text() == BOOK, f"{self.name}: the enemy book changed"
        new = [p for p in self.work.rglob("*") if p.suffix in (".srm", ".state") and p not in self.own]
        assert not new, f"{self.name}: new files {new}"
        return self

    def start(self):
        self.do("until input 900")
        return self.look()


OTHERS = "earthbound survival 5 999999 2 3:4000 5:300\nredux normal 2 999999 1\nearthbound one 7 5000 0 6:5000\n"
# Records from before: one too slow and one too fast to beat, with what each boss took
RECORDS = {
    "1": "normal 1 270000 1 " + " ".join(f"{boss}:30000" for boss in range(9)),
    "hard-1": "hard 1 540 1 " + " ".join(f"{boss}:60" for boss in range(9)),
}


def main():
    rushes = sys.argv[1:] or RUSHES
    folder = Path(tempfile.mkdtemp(prefix="rush-"))
    print("logs in", folder)

    def run(job):
        rush = Rush(folder, *job)
        try:
            return rush.check(), None
        except AssertionError as e:
            return None, str(e)
        finally:
            rush.proc.kill()
            (rush.work / "test.log").write_text("".join(rush.log))

    # The long ones first
    jobs = [(game, code) for code in rushes for game in GAMES]
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        done = list(pool.map(run, jobs))
    good = {rush.name: rush for rush, _ in done if rush}
    for rush in good.values():
        print(f"{rush.name}: {', '.join(rush.bosses)}")
        normal = good.get(f"{rush.game} {rush.course}")
        if not normal:
            continue
        if rush.kind == "shuffled":
            assert sorted(rush.bosses) == sorted(normal.bosses) and rush.bosses != normal.bosses, rush.name
            assert rush.course != 3 or rush.bosses[-1] == "Giygas", rush.name
        elif not rush.loses and rush.kind != "one":
            assert rush.bosses == normal.bosses, rush.name
        hp, usual = (re.findall(r"hp=(\d+)", r.enemies) for r in (rush, normal))
        more = 1.4 if rush.kind == "hard" else 1
        assert all(abs(int(a) - int(b) * more) <= 1 for a, b in zip(hp, usual, strict=True)), (rush.name, hp, usual)
    failed = [bad for _, bad in done if bad]
    assert not failed, "\n".join(failed)
    print(len(jobs), "rushes passed")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as e:
        print("FAIL:", e)
        sys.exit(1)
