"""Play whole Ancient Caves in the real game, from the name screen to the credits.

    python tests/check_ancient_cave_play.py [game,seed,length ...]

Linux only, because every run gets its own XDG_DATA_HOME. Runs without a window and
needs the isolated build, EB_PACK, REDUX_PACK and a C compiler. The caves themselves
are tested by check_ancient_cave.py. This walks through the doors with the buttons,
fights the bosses, rewinds the ending, saves at a phone, loses a battle and continues. Enemies on the
map are off and battles are won by the test buttons, so it says nothing about how
hard a cave is.
"""

import ctypes
import heapq
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from collections import defaultdict, deque
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_ancient_cave as cave  # noqa: E402
from check_ancient_cave import BOSS_FLAGS, DOOR_DATA, LAST_ROOM, W, World  # noqa: E402
from check_randomizer import FAIR, build, options, word  # noqa: E402
from check_redux_dialogue import EXE, LOAD, name_all  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
SHORT, MEDIUM, LONG = 1, 2, 3
CAVES = [("earthbound", 5, SHORT), ("redux", 11, SHORT), ("earthbound", 24, LONG), ("redux", 25, LONG)]
BOSSES = dict(zip(BOSS_FLAGS, (209, 451, 676, 705, 995, 1118, 1246, 1276), strict=True))
MONSTER_OFF = 11
GIYGAS_BEATEN = 73
PHONE = 610
DOOR, STAIRS = 2, 4
FACE_RIGHT = 2  # everyone else comes out of a door one tile further right
NEAR = (0, 1, -1, W, -W, 2, -2, 2 * W, -2 * W)
BUTTON = {1: "RIGHT", -1: "LEFT", W: "DOWN", -W: "UP"}
ALL_WAYS = ("UP", "DOWN", "LEFT", "RIGHT", "UP+LEFT", "UP+RIGHT", "DOWN+LEFT", "DOWN+RIGHT")
# The last answer of the name screens, up to the moment the game begins
LAST_ANSWER = ["press A", "wait 30", "press DOWN 5", "wait 6", "press A", "wait 30", "press RIGHT 2", "wait 6"]
LAST_ANSWER += ["press A", "wait 320", "press A", "wait 60"]


class Session:
    """A running game that is told what to do line by line."""

    def __init__(self, game, code, home=None):
        self.home = home or Path(tempfile.mkdtemp(prefix="cave-"))
        self.pipe, self.told, self.count = self.home / "in", self.home / "log", 0
        self.pipe.unlink(missing_ok=True)
        os.mkfifo(self.pipe)
        pack = os.environ["REDUX_PACK" if game == "redux" else "EB_PACK"]
        args = [str(EXE), "--random", code, "--headless", "--no-mods", "--pack", pack, "--session", str(self.pipe)]
        env = {**os.environ, "XDG_DATA_HOME": str(self.home)}
        with self.told.open("wb") as log:
            self.process = subprocess.Popen(args, cwd=self.home, env=env, stdout=log, stderr=log)  # noqa: S603
        self.input = self.pipe.open("w", encoding="ascii")
        self.output = self.told.open(encoding="utf-8", errors="replace")

    def do(self, *lines):
        """Run lines and read back where the party is."""
        self.count += 1
        self.input.write("\n".join([*lines, "state now", f"sync {self.count}", ""]))
        self.input.flush()
        self.log, until = "", time.monotonic() + 120
        while not re.search(rf"^SYNC {self.count}\b.*\n", self.log, re.M):
            self.log += self.output.read()
            assert self.process.poll() is None and time.monotonic() < until, self.log[-1500:]
            time.sleep(0.001)
        state = re.findall(r"STATE now .*?modes=\[(.*?)\] idle=(\S+).*?pos=\((\d+),(\d+)\).*?money=(\d+)", self.log)[-1]
        self.modes, self.idle = state[0], state[1] == "yes"
        self.x, self.y, self.money = map(int, state[2:])

    def close(self):
        self.process.kill()
        self.process.wait()
        self.input.close()
        self.output.close()


def new_game(game, code):
    """Answer the name screens and stand in the first room."""
    script = (ROOT / "playtest/scripts/new-game.play").read_text(encoding="utf-8").split("---", 1)[1]
    lines = [line for line in script.splitlines() if line.strip() and not line.startswith("#")]
    steps = [step.strip() for line in lines for step in line.split(";")][:-1]
    while steps[-1] != "press A":
        steps.pop()
    steps = steps[:-1] + LAST_ANSWER
    session = Session(game, code)
    session.do("300 -", "1 START", "300 -", *(name_all(steps) if game == "redux" else steps), "wait 200")
    assert session.idle and session.modes == "OVERWORLD", session.modes
    session.do(f"flag {MONSTER_OFF} 1", "debug on")
    return session


class Walk:
    """Finds the way through a cave on paper, then goes there with the buttons."""

    def __init__(self, library, game, seed, length):
        self.world = World(library, game)
        self.game, self.room = game, self.world.area
        chosen = options(seed, game == "redux", FAIR)
        chosen.cave = length
        code = ctypes.create_string_buffer(15)
        ctypes.CDLL(library).randomizer_code(ctypes.byref(chosen), code)
        self.code = code.value.decode()
        self.read_doors(self.world.build(chosen)[1])
        self.beaten, self.shut, self.used = {0}, set(), 0
        self.where = dict(self.world.people)
        self.session = new_game(game, self.code)

    def near(self, tile):
        return next((self.room[tile + step] for step in NEAR if self.room[tile + step]), 0)

    def read_doors(self, tables):
        """From each room: the door, the room behind it, its flag and whether it is one of the stairs."""
        self.ways, self.stairs, self.wary = defaultdict(list), {}, defaultdict(int)
        for at, kind, data in self.world.doors(tables):
            if kind == DOOR:
                door = tables[DOOR_DATA]
                y, x = word(door, data + 6), word(door, data + 8)
                land = self.near((y & 0x3FFF) * W + x + (y >> 14 != FACE_RIGHT))
                for room in self.world.beside(at):
                    self.ways[room].append((at, land, word(door, data + 4) & 0x7FFF))
            elif kind == STAIRS:
                self.stairs[at] = data >> 8 & 3
            if kind in (DOOR, STAIRS):
                for step in [dy * W + dx for dy in range(-2, 3) for dx in range(-1, 3)]:
                    self.wary[at + step] = 40
        for at, way in self.stairs.items():
            step = self.slope(at)
            ends = [at + n * step + side for n in range(1, 60) for side in (0, 1, -1)]
            end = next((tile for tile in ends if tile in self.stairs), None)
            for a in self.world.beside(at) if end else ():
                for b in self.world.beside(end):
                    self.ways[a].append((at, b, 0))
                    self.ways[b].append((end, a, 0))
            assert way < 4

    def slope(self, at):
        return (1 if self.stairs[at] & 1 else -1) + (W if self.stairs[at] & 2 else -W)

    def tile(self):
        return self.session.y // 8 * W + self.session.x // 8

    def here(self):
        return self.near(self.tile())

    def route(self, targets):
        """The doors to the nearest of these rooms, or None."""
        came, queue = {self.here(): None}, deque([self.here()])
        while queue:
            room = queue.popleft()
            if room in targets:
                doors = []
                while came[room]:
                    doors.append(came[room])
                    room = came[room][0]
                return doors[::-1]
            for at, to, flag in self.ways[room]:
                if flag in self.beaten and to and to not in came and (room, at) not in self.shut:
                    came[to] = (room, at, to)
                    queue.append(to)
        return None

    def people_around(self):
        self.session.do("ents")
        body = set()
        for x, y in re.findall(r"^ENT .* npc=(?!65535 )\d+ pos=\((\d+),(\d+)\)", self.session.log, re.M):
            px, py = int(x), int(y)
            tiles = [(tx, ty) for tx in range(px // 8 - 3, px // 8 + 4) for ty in range(py // 8 - 3, py // 8 + 4)]
            body |= {ty * W + tx for tx, ty in tiles if abs(tx * 8 - px) < 18 and abs(ty * 8 - py) < 14}
        return body

    def path(self, goals, wary=True):
        """Tiles to one of the goals, with few turns, around people and other doors."""
        body, start = self.people_around(), self.tile()
        if not self.room[start]:
            start = next((start + step for step in NEAR if self.room[start + step]), start)
        came, queue = {}, [(0, start, 0, None)]
        while queue:
            cost, tile, turn, before = heapq.heappop(queue)
            if (tile, turn) in came:
                continue
            came[tile, turn] = before
            if tile in goals:
                tiles, step = [], (tile, turn)
                while step:
                    tiles.append(step[0])
                    step = came[step]
                return tiles[::-1]
            for step in BUTTON:
                to = tile + step
                if (to, step) in came or self.room[to] != self.room[start]:
                    continue
                edge = sum(self.room[to + side] != self.room[start] for side in BUTTON)
                more = 1 + 2 * (step != turn) + 2 * edge + 80 * (to in body) + (self.wary[to] if wary else 0)
                heapq.heappush(queue, (cost + more, to, step, (tile, turn)))
        return None

    def follow(self, tiles, patience=1):
        s, at = self.session, 0
        while at < len(tiles) - 1:
            step, end = tiles[at + 1] - tiles[at], at + 1
            while end < len(tiles) - 1 and tiles[end + 1] - tiles[end] == step:
                end += 1
            axis = "x" if abs(step) == 1 else "y"
            want = (tiles[end] % W if axis == "x" else tiles[end] // W) * 8
            until = f"{axis}>{want - 1}" if step > 0 else f"{axis}<{want + 1}"
            s.do(f"until {until} {int(abs(getattr(s, axis) - want) * patience) + 30} {BUTTON[step]}")
            at = end
            if s.modes != "OVERWORLD":
                return
            for _ in range(4):  # stop on the tile, not a step past it
                off = getattr(s, axis) - want
                if not 0 < abs(off) < 5:
                    break
                back = ("LEFT", "RIGHT") if axis == "x" else ("UP", "DOWN")
                s.do(f"2 {back[off < 0]}")

    def go_through(self, room, at, to):
        """Returns False if the party came out somewhere else."""
        s, stairs = self.session, at in self.stairs
        for tries in range(5):
            s.do("until idle 600 advance", "heal")
            goals = [{at, at - 1, at + 1, at + 2, at - W, at + W, at + 1 - W, at + 1 + W}, {at, at + W}]
            goals += [{at + W, at + 2 * W, at + W + 1}, {at - W, at - 1, at + 1}, {at + 1, at + 2}]
            tiles = self.path(goals[tries], tries < 2) or self.path(goals[0], False)
            if tiles:
                self.follow(tiles, 1 + 2 * (tries > 0))
            if stairs:
                right, down = self.stairs[at] & 1, self.stairs[at] & 2
                side = "RIGHT" if right else "LEFT"
                for push in [side] + 8 * [("DOWN+" if down else "UP+") + side]:
                    if self.room[self.tile()] == to:
                        break
                    s.do(f"40 {push}")
            else:
                for way in ALL_WAYS:
                    if "DOOR_TRANSITION" in s.modes:
                        break
                    s.do(f"until in:DOOR_TRANSITION {60 if tries else 16} {way}")
            s.do("until idle 500")
            if self.here() == to:
                self.used += 1
                return True
            if self.here() != room:
                return False
        self.shut.add((room, at))
        return False

    def fight(self, flag):
        s, (x, y) = self.session, self.where[BOSSES[flag]]
        sides = [(4 * W, "UP"), (-4 * W, "DOWN"), (-4, "RIGHT"), (4, "LEFT")]
        for off, way in sides * 2:
            tiles = self.path({y * W + x + off})
            if tiles:
                self.follow(tiles, 3)
                s.do(f"until in:BATTLE 200 {way}|L*", "until in:BATTLE 300 advance")
            if "BATTLE" in s.modes:
                break
        assert "BATTLE" in s.modes, f"boss {flag} does not fight, party at {s.x},{s.y}"
        s.do("wait 200", "2 SELECT+START", "until idle 4000 advance", f"flag {flag}")
        assert f"FLAG {flag} = 1" in s.log, f"boss {flag} is not beaten"
        self.beaten.add(flag)

    def rewind_the_end(self):
        """Back into Giygas's last words, which must end the same way, then back into the battle."""
        s = self.session
        for fight in (False, True):
            for _ in range(60):
                s.do("rewind on", f"wait {10 if fight else 1}", "rewind off", f"flag {GIYGAS_BEATEN}")
                beaten = f"FLAG {GIYGAS_BEATEN} = 1" in s.log
                if "ENDING" not in s.modes and beaten != fight:
                    break
            assert "ENDING" not in s.modes and beaten != fight, f"rewound to {s.modes}, beaten {beaten}"
            if fight:
                s.do("until input 1500 advance", "wait 20", "2 SELECT+START")
            s.do("until in:ENDING 9000 advance")
            assert "ENDING" in s.modes, f"no ending after a rewind: {s.modes}"

    def to_the_end(self):
        lair = self.near(LAST_ROOM[1] * W + LAST_ROOM[0])
        lost = 0
        while self.here() != lair:
            doors = self.route({lair})
            rooms = {self.near(self.where[npc][1] * W + self.where[npc][0]): flag for flag, npc in BOSSES.items()}
            boss = None
            if doors is None:
                waiting = {room for room, flag in rooms.items() if flag not in self.beaten}
                doors = self.route(waiting)
                assert doors is not None, f"no way on after {self.used} doors, beaten {sorted(self.beaten)}"
                boss = rooms[doors[-1][2] if doors else self.here()]
            if all(self.go_through(*door) for door in doors):
                if boss:
                    self.fight(boss)
            else:
                lost += 1
                assert lost < 20, "going around in circles"
        s = self.session
        s.do("until in:PROCESS_INTERACTION 60 UP")
        tiles = self.path({119 * W + 528}, False)
        if tiles:
            self.follow(tiles, 3)
        s.do("until x<4227 60 LEFT", "until y<920 200 UP", "until in:BATTLE 3000 advance")
        assert "BATTLE" in s.modes, f"Giygas does not fight, party at {s.x},{s.y}"
        s.do("wait 150", "until input 1500 advance", "wait 20", "2 SELECT+START", "until in:ENDING 9000 advance")
        assert "ENDING" in s.modes, s.modes
        self.rewind_the_end()
        s.do("until in:INTRO_LOGO 60000 -")
        assert "INTRO_LOGO" in s.modes, s.modes
        s.close()
        shutil.rmtree(s.home)


def walk(job):
    library, (game, seed, length) = job
    cave_walk = Walk(library, game, seed, length)
    cave_walk.to_the_end()
    floors = cave.FLOORS[length]
    assert len(cave_walk.beaten) == floors, f"{len(cave_walk.beaten) - 1} bosses on {floors} floors"
    return f"{game} {cave_walk.code}: {floors} floors, {cave_walk.used} doors, credits"


def save_and_lose(job):
    """Call Dad, lose a battle, carry on from the phone, then load the save in a new run."""
    library, game = job
    walker = Walk(library, game, 5, SHORT)
    s, (x, y) = walker.session, walker.where[PHONE]
    s.do(f"teleport {x * 8} {y * 8 + 20} 0", "wait 20", "until in:DISPLAY_TEXT 100 UP|L*")
    log = ""
    for _ in range(60):
        s.do("until input 600", "text")
        log += s.log
        if s.idle:
            break
        s.do("press A", "wait 25")
    assert "[Dad] [Mom]" in log and "[Record]" in log, log[-1500:]
    phone = s.x, s.y
    first_room = walker.near(1104 // 8 * W + 8120 // 8)
    s.do("teleport 8120 1104", "wait 10", "money 1000", *(f"hp {who} 0" for who in range(1, 5)))
    assert walker.here() == first_room
    s.do("until in:GAME_OVER 400 RIGHT")
    assert "GAME_OVER" in s.modes, s.modes
    for _ in range(12):
        s.do("until input 600")
        if "GAME_OVER" not in s.modes:
            break
        s.do("press A", "wait 60")
    s.do("wait 200")
    assert (s.x, s.y, s.money) == (*phone, 500), (s.x, s.y, s.money, phone)
    s.close()
    again = Session(game, walker.code, s.home)
    again.do(*LOAD, "wait 60")
    assert (again.x, again.y) == phone and again.idle, (again.x, again.y, again.modes)
    assert "4:Poo" in again.log, again.log[-500:]
    again.close()
    shutil.rmtree(s.home)
    return f"{game}: saved at a phone, lost, carried on, loaded again"


def main():
    asked = [arg.split(",") for arg in sys.argv[1:]]
    caves = [(game, int(seed), int(length)) for game, seed, length in asked] or CAVES
    library = build()
    with ThreadPoolExecutor(4) as pool:
        jobs = [pool.submit(walk, (library, one)) for one in caves]
        if not asked:
            jobs += [pool.submit(save_and_lose, (library, game)) for game in ("earthbound", "redux")]
        for job in jobs:
            print(job.result())


if __name__ == "__main__":
    main()
