"""Play the doors of many Ancient Caves on paper: python tests/check_ancient_cave.py [seeds].

EB_PACK and REDUX_PACK are the two asset packs, built from your own ROM. Builds
the changed tables for each seed, then walks through them from the first room
without looking at the plan: every floor, boss and door has to be reachable, no
floor may be reached before its boss is beaten, and every door has to lead back.
"""

import ctypes
import os
import struct
import sys
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_randomizer as rules  # noqa: E402
from check_randomizer import Table, options, word  # noqa: E402

W, H = 1024, 1280
MAP = [f"maps/tiles/chunk_{i:02d}.bin" for i in range(1, 11)] + [
    "data/global_map_tilesetpalette_data.bin",
    "data/tileset_table.bin",
    "data/map/collision_pointers_blob.bin",
    "data/map/collision_arrangement_table.bin",
    "data/sprite_placement_ptr_table.bin",
    "data/sprite_placement_table.bin",
    "maps/door_pointer_table.bin",
    "maps/door_config_table.bin",
    "maps/door_data.bin",
    "data/map_enemy_placement.bin",
]
SECTORS, TILESETS, WALL_PTRS, WALLS, PEOPLE_PTRS, PEOPLE, DOOR_PTRS, DOORS, DOOR_DATA, ENEMY_MAP = range(10, 20)
DOOR_ROOM = 16384
WALL_STARTS = [0x0000, 0x0680, 0x0D1A, 0x1390, 0x17A8, 0x1EF6, 0x2134, 0x280A, 0x2DE4, 0x32CC]
WALL_STARTS += [0x3A16, 0x40E4, 0x4676, 0x4A12, 0x50F6, 0x528C, 0x53AA, 0x56B6, 0x5964, 0x5CDE]
FLOORS = {1: 3, 2: 6, 3: 9}
BOSS_FLAGS = range(190, 198)
LAST_ROOM = (531, 254)


class Door(ctypes.Structure):
    _fields_ = [
        ("x", ctypes.c_uint16),
        ("y", ctypes.c_uint16),
        ("room", ctypes.c_uint16),
        ("leads", ctypes.c_int16),
        ("floor", ctypes.c_int8),
        ("boss", ctypes.c_uint8),
    ]


class Plan(ctypes.Structure):
    _fields_ = [
        ("floors", ctypes.c_int),
        ("door_count", ctypes.c_int),
        ("doors", ctypes.POINTER(Door)),
        ("bosses", ctypes.c_uint16 * 9),
        ("start_room", ctypes.c_uint16),
        ("last_room", ctypes.c_uint16),
    ]


class World:
    """The map of one game, walked by a person two tiles wide."""

    def __init__(self, library, name):
        self.lib = ctypes.CDLL(library)
        self.lib.ancient_cave_build.restype = ctypes.c_bool
        self.redux = name == "redux"
        assets = rules.pack_assets(Path(os.environ["REDUX_PACK" if self.redux else "EB_PACK"]).read_bytes())
        self.old = [bytes(assets[t]) for t in rules.TABLES]
        self.map = [bytes(assets[t] if t in assets else assets["US/" + t]) for t in MAP]
        self.walls = self.read_walls()
        self.area = self.walk()
        self.people = self.find_people()

    def read_walls(self):
        m = self.map
        walls = bytearray(W * H)
        for by in range(H // 4):
            for bx in range(W // 4):
                at = (by >> 3) << 8 | bx
                block = (m[9 if by & 4 else 8][at] >> (by & 3) * 2 & 3) << 8 | m[by & 7][at]
                tileset = word(m[TILESETS], (m[SECTORS][(by >> 2) * 32 + (bx >> 3)] >> 3) * 2)
                wall = word(m[WALL_PTRS], WALL_STARTS[tileset] + block * 2)
                for y in range(4):
                    at = (by * 4 + y) * W + bx * 4
                    walls[at : at + 4] = m[WALLS][wall + y * 4 : wall + y * 4 + 4]
        return walls

    def kind(self, at):
        return self.map[SECTORS][(at // W >> 4) * 32 + (at % W >> 5)] >> 3

    def walk(self):
        """The area of each tile, 0 for none. Someone on a tile fills it and the one to its left."""
        solid = [bool(w & 0xC0) for w in self.walls]
        free = bytearray(W * H)
        for at in range(W * H):
            free[at] = bool(at % W) and not solid[at] and not solid[at - 1]
            if free[at] and not at % 32 and self.kind(at) != self.kind(at - 1):
                free[at] = 0
        area, count = [0] * (W * H), 0
        for start in range(W * H):
            if area[start] or not free[start]:
                continue
            count += 1
            area[start] = count
            stack = [start]
            while stack:
                at = stack.pop()
                for to in (at - 1, at + 1, at - W, at + W):
                    if 0 <= to < W * H and free[to] and not area[to] and self.kind(to) == self.kind(at):
                        area[to] = count
                        stack.append(to)
        return area

    def find_people(self):
        ptrs, table, places = self.map[PEOPLE_PTRS], self.map[PEOPLE], {}
        for sector in range(1280):
            at = word(ptrs, sector * 2)
            if not at:
                continue
            at -= 0x6BE7
            for i in range(word(table, at)):
                who, y, x = struct.unpack_from("<HBB", table, at + 2 + i * 4)
                places.setdefault(who, (sector % 32 * 32 + x // 8, sector // 32 * 32 + y // 8))
        return places

    def doors(self, tables):
        for sector in range(1280):
            at = struct.unpack_from("<I", tables[DOOR_PTRS], sector * 4)[0] - 0xCF264F
            if not 0 <= at < len(tables[DOORS]) - 1:
                continue
            for i in range(min(word(tables[DOORS], at), (len(tables[DOORS]) - at - 2) // 5)):
                y, x, kind, data = struct.unpack_from("<BBBH", tables[DOORS], at + 2 + i * 5)
                tile = (sector // 32 * 32 + y) * W + sector % 32 * 32 + x
                if x < 32 and y < 32 and self.walls[tile] & 0x10:
                    yield tile, kind, data

    def beside(self, at):
        near = {self.area[at + dx + dy * W] for dx in (-1, 0, 1, 2) for dy in (0,)}
        near |= {self.area[at + dx + dy * W] for dx in (0, 1) for dy in (-1, 1) if 0 <= at + dx + dy * W < W * H}
        return near - {0}

    def build(self, chosen):
        tables = [ctypes.create_string_buffer(t, len(t) + rules.SPRITE_ROOM) for t in self.old]
        maps = [ctypes.create_string_buffer(t, len(t) + DOOR_ROOM) for t in self.map]

        def array(buffers, sizes):
            pointer = ctypes.POINTER(ctypes.c_uint8)
            pairs = [Table(ctypes.cast(b, pointer), len(s)) for b, s in zip(buffers, sizes)]
            return (Table * len(pairs))(*pairs)

        t, m, plan = array(tables, self.old), array(maps, self.map), Plan()
        assert self.lib.ancient_cave_build(ctypes.byref(chosen), t, m, ctypes.byref(plan)), chosen.seed
        assert m[DOOR_DATA].size <= len(self.map[DOOR_DATA]) + DOOR_ROOM
        return [b.raw[: x.size] for b, x in zip(tables, t)], [b.raw[: x.size] for b, x in zip(maps, m)], plan

    def check(self, chosen):
        tables, maps, plan = self.build(chosen)
        for i, (was, now) in enumerate(zip(self.map, maps)):
            assert was == now or i in (DOORS, DOOR_DATA, ENEMY_MAP), MAP[i]
        links, stairs, floors = defaultdict(set), {}, FLOORS[chosen.cave]
        for at, kind, data in self.doors(maps):
            assert kind != 0, "a scene is left"
            if kind == 4:
                stairs[at] = data >> 8 & 3
            if kind != 2:
                continue
            text, flag, y, x, _ = struct.unpack_from("<IHHHB", maps[DOOR_DATA], data)
            assert not flag or flag - 0x8000 in BOSS_FLAGS
            assert not text or abs(x - LAST_ROOM[0]) < 4
            land = (y & 0x3FFF) * W + x + (y >> 14 != 2)
            here = next(
                (self.area[land + d] for d in (0, 1, -1, W, -W, 2 * W, -2 * W, 2, -2) if self.area[land + d]), 0
            )
            assert here, f"no floor to stand on at {land % W},{land // W}"
            for a in self.beside(at):
                links[a].add((here, flag & 0x7FFF))
        for at, way in stairs.items():
            dx, dy = (1 if way & 1 else -1), (1 if way & 2 else -1)
            ends = (at + (dx * n + e) + dy * n * W for n in range(1, 60) for e in (0, 1, -1))
            end = next((e for e in ends if e in stairs), None)
            for a in self.beside(at):
                for b in self.beside(end) if end is not None else ():
                    links[a].add((b, 0))
                    links[b].add((a, 0))
        start = tables[rules.START]
        first = self.area[word(start, 2) * W + word(start, 0)]
        assert first
        bosses = {word(tables[rules.NPCS], n * 17 + 6): n for n in (209, 451, 676, 705, 995, 1118, 1246, 1276)}
        near = {}
        for flag, who in bosses.items():
            x, y = self.people[who]
            near[flag] = {self.area[(y + d) * W + x] for d in range(3)} - {0}
            assert near[flag], who
        beaten, reached, sizes, last = {0}, {first}, [], False
        goal = self.area[LAST_ROOM[1] * W + LAST_ROOM[0]]
        assert goal
        while True:
            stack = list(reached)
            while stack:
                for to, flag in links[stack.pop()]:
                    if flag in beaten and to not in reached:
                        reached.add(to)
                        stack.append(to)
            sizes.append(len(reached))
            fresh = {f for f in bosses if f not in beaten and near[f] & reached}
            last = goal in reached
            if not fresh:
                break
            assert not last and len(fresh) == 1, f"seed {chosen.seed}: floor {len(sizes)} has {len(fresh)} bosses"
            beaten |= fresh
        assert last, f"seed {chosen.seed}: Giygas can't be reached"
        assert len(sizes) == floors, (chosen.seed, sizes)
        # Every way in is a way out again
        back = defaultdict(set)
        for a, ways in links.items():
            for b, _ in ways:
                back[b].add(a)
        home, stack = {first}, [first]
        while stack:
            for a in back[stack.pop()] - home:
                home.add(a)
                stack.append(a)
        assert reached <= home, (chosen.seed, reached - home)
        return [b - a for a, b in zip([0, *sizes], sizes)]


def run(job):
    library, name, first, count = job
    world = World(library, name)
    sizes = defaultdict(list)
    for seed in range(first, first + count):
        length = 1 + seed % 3
        chosen = options(seed * 7919 % rules.SEEDS, world.redux)
        chosen.cave = length
        sizes[length].append(world.check(chosen))
    return dict(sizes)


def main():
    seeds = int(sys.argv[1]) if len(sys.argv) > 1 else 300
    library = rules.build()
    workers = os.cpu_count() or 1
    part = max(3, seeds // workers)
    with ProcessPoolExecutor(workers) as pool:
        for name in ("earthbound", "redux"):
            sizes = defaultdict(list)
            for found in pool.map(run, [(library, name, i * part, part) for i in range(workers)]):
                for length, runs in found.items():
                    sizes[length] += runs
            for length, runs in sorted(sizes.items()):
                floors = [round(sum(r[f] for r in runs) / len(runs)) for f in range(FLOORS[length])]
                print(f"{name}: {len(runs)} caves of {FLOORS[length]} floors can be finished, rooms on each {floors}")


if __name__ == "__main__":
    main()
