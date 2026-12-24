#include "game/ancient_cave.h"
#include "game/randomizer_internal.h"

#include <stdlib.h>
#include <string.h>

#include "ancient_cave_people.inl"


enum {
    MAP_W = 1024, MAP_H = 1280, /* in tiles of 8 pixels */
    SECTORS_W = 32, SECTORS_H = 40,
    BLOCKS = 960, TILESETS = 20, SECTOR_KINDS = 32,
    SOLID = 0xC0, TRIGGER = 0x10,
    DOOR_ENTRY = 5, DOOR_SIZE = 11, DOOR_FLAG = 4, DOOR_Y = 6, DOOR_X = 8, DOOR_STYLE = 10,
    DOOR_IS_TEXT = 0, DOOR_LEADS = 2, DOOR_IS_ESCALATOR = 3, DOOR_IS_STAIRS = 4, DOOR_DOES_NOTHING = 7,
    DOOR_FLAG_SET = 0x8000,
    MAX_EXITS = 1200, MAX_SERVICES = 5, BOSSES = 8,
    ENEMY_CELL = 8, ENEMY_CELLS_W = MAP_W / ENEMY_CELL, ENEMY_CELLS_H = MAP_H / ENEMY_CELL,
    FLAG_NEVER = 1023, /* no script uses it, so it is never set */
};
#define DOORS_ROM_BASE 0xCF264Fu
#define PEOPLE_ROM_LOWORD 0x6BE7u

/* Where each tileset's collision pointers start, as in map_loader.c */
static const uint16_t walls_start[TILESETS] = {
    0x0000, 0x0680, 0x0D1A, 0x1390, 0x17A8, 0x1EF6, 0x2134, 0x280A, 0x2DE4, 0x32CC,
    0x3A16, 0x40E4, 0x4676, 0x4A12, 0x50F6, 0x528C, 0x53AA, 0x56B6, 0x5964, 0x5CDE,
};

/* The bosses in front of the eight sanctuaries */
static const struct { uint16_t person, battle; } sanctuaries[BOSSES] = {
    {209, 450}, {451, 455}, {676, 465}, {705, 457}, {995, 463}, {1118, 464}, {1246, 470}, {1276, 471},
};
/* The door out of the room where Giygas waits */
enum { LAST_X = 529, LAST_Y = 255 };

typedef struct {
    uint16_t x, y;       /* the first of its tiles */
    int room;            /* the one it is used from */
    int partner;         /* the door on its other side, or -1 if it only leads one way */
    uint32_t text;
    uint8_t arrival[4];  /* DOOR_Y and DOOR_X of someone who comes out of it */
    uint8_t style;
    bool arrives;
    unsigned flag, to_x, to_y;
    int to_room;
    int leads, floor, boss;
} Exit;

typedef struct {
    int floor;
    uint16_t first, count;   /* in Cave.by_room */
    uint8_t services;        /* a bit for each of the lists in ancient_cave_people.inl */
    uint8_t presents;
} Room;

typedef struct {
    uint8_t *walls;          /* a byte for each tile */
    int32_t *area;           /* and the connected area it is in, from 1; 0 for none */
    int32_t *stack;
    int32_t *joined;         /* areas joined by stairs: a union-find */
    int area_count;
    int16_t *door_at;        /* the exit whose tile this is, or -1 */
    Exit *exits;
    int exit_count;
    Room *rooms;
    int room_count;
    int32_t *room_of_area;
    uint16_t *by_room;
    const CaveTables *map;
    RandomizerTables *tables;
    Random random;
} Cave;

/* ---- The map ---- */

static unsigned sector_kind(const CaveTables *m, int x, int y) {
    return m->sectors.data[(y >> 4) * SECTORS_W + (x >> 5)] >> 3;
}

static unsigned block_at(const CaveTables *m, int bx, int by) {
    const size_t at = (size_t)(by >> 3) << 8 | (size_t)bx;
    const RandomizerTable *high = &m->blocks[by & 4 ? 9 : 8], *low = &m->blocks[by & 7];
    if (at >= high->size || at >= low->size)
        return 0;
    return (high->data[at] >> ((by & 3) * 2) & 3u) << 8 | low->data[at];
}

static void read_walls(Cave *c) {
    const CaveTables *m = c->map;
    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < MAP_W; x++) {
            const unsigned kind = sector_kind(m, x, y), block = block_at(m, x / 4, y / 4);
            const unsigned tileset = get16(m->tilesets.data + kind * 2);
            uint8_t wall = SOLID;
            if (tileset < TILESETS && block < BLOCKS) {
                const size_t ptr = walls_start[tileset] + block * 2;
                const size_t at = ptr + 2 <= m->walls_ptrs.size
                                      ? get16(m->walls_ptrs.data + ptr) + (size_t)(y & 3) * 4 + (size_t)(x & 3)
                                      : m->walls.size;
                if (at < m->walls.size)
                    wall = m->walls.data[at];
            }
            c->walls[y * MAP_W + x] = wall;
        }
    }
}

/* Someone two tiles wide fits at the line between x - 1 and x */
static bool fits(const Cave *c, int x, int y) {
    return x > 0 && x < MAP_W && y >= 0 && y < MAP_H &&
           !((c->walls[y * MAP_W + x] | c->walls[y * MAP_W + x - 1]) & SOLID) &&
           sector_kind(c->map, x, y) == sector_kind(c->map, x - 1, y);
}

static void find_areas(Cave *c) {
    static const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
    for (int s = 0; s < MAP_W * MAP_H; s++) {
        if (c->area[s] || !fits(c, s % MAP_W, s / MAP_W))
            continue;
        const int id = ++c->area_count;
        int n = 0;
        c->stack[n++] = s;
        c->area[s] = id;
        while (n) {
            const int at = c->stack[--n], x = at % MAP_W, y = at / MAP_W;
            for (int d = 0; d < 4; d++) {
                const int nx = x + dx[d], ny = y + dy[d];
                if (!fits(c, nx, ny) || c->area[ny * MAP_W + nx] ||
                    sector_kind(c->map, nx, ny) != sector_kind(c->map, x, y))
                    continue;
                c->area[ny * MAP_W + nx] = id;
                c->stack[n++] = ny * MAP_W + nx;
            }
        }
    }
}

static int root(Cave *c, int area) {
    while (c->joined[area] != area)
        area = c->joined[area] = c->joined[c->joined[area]];
    return area;
}

static int area_at(Cave *c, int x, int y) {
    return x >= 0 && x < MAP_W && y >= 0 && y < MAP_H && c->area[y * MAP_W + x] ? root(c, c->area[y * MAP_W + x]) : 0;
}

/* The areas someone can stand in and touch this tile from the next step */
static int areas_touching(Cave *c, int x, int y, int out[10]) {
    static const int dx[] = {0, 1, -1, 0, 0}, dy[] = {0, 0, 0, 1, -1};
    int n = 0;
    for (int i = 0; i < 10; i++) {
        const int area = area_at(c, x + i / 5 + dx[i % 5], y + dy[i % 5]);
        bool seen = !area;
        for (int k = 0; k < n; k++)
            seen |= out[k] == area;
        if (!seen)
            out[n++] = area;
    }
    return n;
}

typedef struct {
    int x, y;
    uint8_t *entry; /* y, x, type, data(2) */
} DoorTile;

/* Every door tile in turn. Start with *sector and *index at 0. */
static bool next_door(const CaveTables *m, unsigned *sector, unsigned *index, DoorTile *out) {
    for (; *sector < SECTORS_W * SECTORS_H; (*sector)++, *index = 0) {
        const uint32_t at = get32(m->door_ptrs.data + *sector * 4) - DOORS_ROM_BASE;
        if (at + 2 > m->doors.size)
            continue;
        const unsigned count = get16(m->doors.data + at);
        while (*index < count) {
            uint8_t *entry = m->doors.data + at + 2 + (*index)++ * DOOR_ENTRY;
            if (entry + DOOR_ENTRY > m->doors.data + m->doors.size)
                break;
            out->x = (int)(*sector % SECTORS_W * 32 + entry[1]);
            out->y = (int)(*sector / SECTORS_W * 32 + entry[0]);
            out->entry = entry;
            if (out->x < MAP_W && out->y < MAP_H && entry[1] < 32 && entry[0] < 32)
                return true;
        }
    }
    return false;
}

static void join_touching(Cave *c, int ax, int ay, int bx, int by) {
    int a[10], b[10];
    const int na = areas_touching(c, ax, ay, a), nb = areas_touching(c, bx, by, b);
    for (int i = 0; i < na; i++)
        for (int k = 0; k < nb; k++)
            c->joined[root(c, a[i])] = root(c, b[k]);
}

/* Stairs carry you diagonally from one of their ends to the other. Escalators
 * do too, but only one way each, so they are left as walls. */
static void join_stairs(Cave *c) {
    uint8_t *stairs = (uint8_t *)c->stack; /* spare room: more than a byte a tile */
    memset(stairs, 0, MAP_W * MAP_H);
    unsigned sector = 0, index = 0;
    DoorTile d;
    while (next_door(c->map, &sector, &index, &d))
        if (d.entry[2] == DOOR_IS_STAIRS)
            stairs[d.y * MAP_W + d.x] = 1;
    sector = index = 0;
    while (next_door(c->map, &sector, &index, &d)) {
        if (d.entry[2] != DOOR_IS_STAIRS)
            continue;
        const int way = d.entry[4] & 3, dx = way & 1 ? 1 : -1, dy = way & 2 ? 1 : -1;
        bool found = false;
        for (int n = 1; n < 60 && !found; n++) {
            for (int side = 0; side < 3 && !found; side++) {
                const int x = d.x + dx * n + (side == 1) - (side == 2), y = d.y + dy * n;
                if (x < 0 || x >= MAP_W || y < 0 || y >= MAP_H || !stairs[y * MAP_W + x])
                    continue;
                join_touching(c, d.x, d.y, x, y);
                found = true;
            }
        }
    }
}

/* The area a person put at a tile stands in, or the nearest to it (one
 * with doors if asked for), for someone behind a counter. 0 for none. */
static int area_near(Cave *c, int x, int y, int reach, bool with_doors) {
    for (int r = 0; r <= reach; r++) {
        for (int dy = -r; dy <= r; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                const int area = abs(dx) == r || abs(dy) == r ? area_at(c, x + dx, y + dy) : 0;
                if (area && (!with_doors || c->room_of_area[area] >= 0))
                    return area;
            }
        }
    }
    return 0;
}

/* ---- Doors ---- */

static const uint8_t *door_record(const CaveTables *m, const uint8_t *entry) {
    const size_t at = get16(entry + 3) & 0x7FFF;
    return at + DOOR_SIZE <= m->door_data.size ? m->door_data.data + at : NULL;
}

static unsigned record_x(const uint8_t *door) {
    /* Facing right, someone stands on the tile itself, and between two otherwise */
    return get16(door + DOOR_X) + ((get16(door + DOOR_Y) >> 14) != 2);
}
static unsigned record_y(const uint8_t *door) { return get16(door + DOOR_Y) & 0x3FFF; }

static int distance(int ax, int ay, int bx, int by) { return abs(ax - bx) + abs(ay - by); }

/* A door is several tiles that lead to about the same place */
static bool find_exits(Cave *c) {
    for (int i = 0; i < MAP_W * MAP_H; i++)
        c->door_at[i] = -1;
    unsigned sector = 0, index = 0;
    DoorTile d;
    while (next_door(c->map, &sector, &index, &d)) {
        const uint8_t *door = door_record(c->map, d.entry);
        if (d.entry[2] != DOOR_LEADS || !door || !(c->walls[d.y * MAP_W + d.x] & TRIGGER))
            continue;
        int found = -1;
        for (int y = d.y - 2; y <= d.y + 2 && found < 0; y++) {
            for (int x = d.x - 2; x <= d.x + 2 && found < 0; x++) {
                const int near = x >= 0 && x < MAP_W && y >= 0 && y < MAP_H ? c->door_at[y * MAP_W + x] : -1;
                if (near >= 0 && abs((int)c->exits[near].to_x - (int)record_x(door)) <= 4 &&
                    abs((int)c->exits[near].to_y - (int)record_y(door)) <= 4)
                    found = near;
            }
        }
        if (found < 0) {
            if (c->exit_count == MAX_EXITS)
                return false;
            found = c->exit_count++;
            Exit *e = &c->exits[found];
            *e = (Exit){.x = (uint16_t)d.x, .y = (uint16_t)d.y, .partner = -1, .leads = -1, .floor = -1};
            e->text = get32(door);
            e->flag = get16(door + DOOR_FLAG);
            e->to_x = record_x(door);
            e->to_y = record_y(door);
            e->style = door[DOOR_STYLE];
            e->to_room = area_near(c, (int)e->to_x, (int)e->to_y, 3, false);
        }
        c->door_at[d.y * MAP_W + d.x] = (int16_t)found;
    }
    return true;
}

/* The record a door has in the tables, whose arrival is on its other side */
static const uint8_t *exit_record(const Cave *c, const Exit *e) {
    unsigned sector = (unsigned)(e->y / 32 * SECTORS_W + e->x / 32), index = 0;
    const unsigned here = sector;
    DoorTile d;
    while (next_door(c->map, &sector, &index, &d) && sector == here)
        if (d.x == e->x && d.y == e->y)
            return door_record(c->map, d.entry);
    return NULL;
}

static bool touched_from(Cave *c, const Exit *e, int area) {
    int areas[10];
    const int n = areas_touching(c, e->x, e->y, areas);
    for (int i = 0; i < n; i++)
        if (areas[i] == area)
            return true;
    return false;
}

/* A door made for one way only gets a place to come out: the nearest one from
 * which it isn't touched again at once */
static bool give_arrival(Cave *c, Exit *e, int area) {
    for (int r = 3; r < 9; r++) {
        for (int dy = -r; dy <= r; dy++) {
            for (int dx = -r; dx <= r; dx++) {
                if ((abs(dx) != r && abs(dy) != r) || area_at(c, e->x + dx, e->y + dy) != area)
                    continue;
                put16(e->arrival, (unsigned)(e->y + dy)); /* facing down */
                put16(e->arrival + 2, (unsigned)(e->x + dx - 1));
                return e->arrives = true;
            }
        }
    }
    return false;
}

/* Two doors are the sides of one when each lets you out in front of the other */
static void pair_exits(Cave *c) {
    int *best = malloc((size_t)c->exit_count * 2 * sizeof(int));
    if (!best) {
        c->exit_count = 0;
        return;
    }
    for (int i = 0; i < c->exit_count; i++) {
        const Exit *a = &c->exits[i];
        int least = 1 << 20;
        best[i] = -1;
        for (int k = 0; k < c->exit_count; k++) {
            const Exit *b = &c->exits[k];
            const int there = distance(b->x, b->y, (int)a->to_x, (int)a->to_y);
            const int back = distance(a->x, a->y, (int)b->to_x, (int)b->to_y);
            if (i == k || there > 10 || back > 10 || there + back >= least || !a->to_room || !b->to_room ||
                !touched_from(c, b, a->to_room) || !touched_from(c, a, b->to_room))
                continue;
            least = there + back;
            best[i] = k;
        }
    }
    for (int i = 0; i < c->exit_count; i++) {
        Exit *a = &c->exits[i];
        if (best[i] >= 0 && best[best[i]] == i) {
            a->partner = best[i];
            const uint8_t *door = exit_record(c, &c->exits[best[i]]);
            if (door) {
                memcpy(a->arrival, door + DOOR_Y, sizeof(a->arrival));
                a->arrives = true;
            }
            a->room = c->exits[best[i]].to_room;
        } else {
            int areas[10];
            if (areas_touching(c, a->x, a->y, areas) == 1 && give_arrival(c, a, areas[0]))
                a->room = areas[0];
        }
    }
    free(best);
}

/* A few doors in thin walls can be used from the room behind as well, which
 * would be a way past a boss. They stay shut. */
static bool drop_shared_exits(Cave *c) {
    uint8_t *has_doors = calloc((size_t)c->area_count + 1, 1);
    uint8_t *shared = calloc((size_t)c->exit_count + 1, 1);
    const bool ok = has_doors && shared;
    for (int i = 0; ok && i < c->exit_count; i++)
        has_doors[c->exits[i].room] = c->exits[i].room != 0;
    unsigned sector = 0, index = 0;
    DoorTile d;
    while (ok && next_door(c->map, &sector, &index, &d)) {
        const int at = d.entry[2] == DOOR_LEADS ? c->door_at[d.y * MAP_W + d.x] : -1;
        int areas[10];
        const int n = at >= 0 ? areas_touching(c, d.x, d.y, areas) : 0;
        for (int i = 0; i < n; i++)
            shared[at] |= areas[i] != c->exits[at].room && has_doors[areas[i]];
    }
    for (int i = 0; ok && i < c->exit_count; i++)
        if (shared[i])
            c->exits[i].room = 0;
    free(has_doors);
    free(shared);
    return ok;
}

/* ---- People ---- */

typedef struct { unsigned id; int x, y; } Person;

static bool next_person(const CaveTables *m, unsigned *sector, unsigned *index, Person *out) {
    for (; *sector < SECTORS_W * SECTORS_H; (*sector)++, *index = 0) {
        const unsigned ptr = get16(m->people_ptrs.data + *sector * 2);
        const size_t at = (size_t)ptr - PEOPLE_ROM_LOWORD;
        if (ptr < PEOPLE_ROM_LOWORD || at + 2 > m->people.size)
            continue;
        if (*index < get16(m->people.data + at)) {
            const size_t entry = at + 2 + (size_t)(*index)++ * 4;
            if (entry + 4 > m->people.size)
                continue;
            const uint8_t *p = m->people.data + entry;
            *out = (Person){get16(p), (int)(*sector % SECTORS_W * 32 + p[3] / 8),
                            (int)(*sector / SECTORS_W * 32 + p[2] / 8)};
            return true;
        }
    }
    return false;
}

static bool listed(const uint16_t *list, size_t count, unsigned id) {
    for (size_t i = 0; i < count; i++)
        if (list[i] == id)
            return true;
    return false;
}

#define LISTED(list, id) listed(list, sizeof(list) / sizeof((list)[0]), id)

static unsigned service_of(unsigned id) {
    return LISTED(cave_phones, id)    ? 1
           : LISTED(cave_shops, id)   ? 2
           : LISTED(cave_hotels, id)  ? 4
           : LISTED(cave_doctors, id) ? 8
           : LISTED(cave_banks, id)   ? 16
                                      : 0;
}

/* Whether someone who stands still here leaves no way past: walk around them
 * from one side, within a few steps, and see if the other sides are reached. */
static bool in_the_way(Cave *c, int px, int py) {
    enum { REACH = 9, SIZE = REACH * 2 + 1 };
    uint8_t seen[SIZE][SIZE] = {{0}};
    uint8_t stack[SIZE * SIZE][2];
    int groups = 0;
    for (int s = 0; s < SIZE * SIZE; s++) {
        const int sy = s / SIZE, sx = s % SIZE;
#define FREE(gx, gy) (area_at(c, px - REACH + (gx), py - REACH + (gy)) && \
                      !(abs((gx) - REACH) < 2 && abs((gy) - REACH) < 2))
        if (seen[sy][sx] || !FREE(sx, sy))
            continue;
        int n = 0;
        bool beside = false;
        stack[n][0] = (uint8_t)sx;
        stack[n++][1] = (uint8_t)sy;
        seen[sy][sx] = 1;
        while (n) {
            const int x = stack[--n][0], y = stack[n][1];
            beside |= abs(x - REACH) <= 2 && abs(y - REACH) <= 2;
            for (int d = 0; d < 4; d++) {
                const int nx = x + (d == 0) - (d == 1), ny = y + (d == 2) - (d == 3);
                if (nx < 0 || nx >= SIZE || ny < 0 || ny >= SIZE || seen[ny][nx] || !FREE(nx, ny))
                    continue;
                seen[ny][nx] = 1;
                stack[n][0] = (uint8_t)nx;
                stack[n++][1] = (uint8_t)ny;
            }
        }
        groups += beside;
#undef FREE
    }
    if (groups > 1)
        return true;
    for (int y = py - 4; y <= py + 4; y++)
        for (int x = px - 4; x <= px + 4; x++)
            if (x >= 0 && x < MAP_W && y >= 0 && y < MAP_H && c->door_at[y * MAP_W + x] >= 0)
                return true;
    return false;
}

static void hide(uint8_t *npc) {
    npc[NPC_SHOWN] = 2; /* only while a flag is set */
    put16(npc + NPC_FLAG, FLAG_NEVER);
}

/* Shops, hotels, doctors and phones are always there, whatever the story says */
static void place_people(Cave *c) {
    RandomizerTable *npcs = &c->tables->npcs;
    for (size_t i = 0; (i + 1) * NPC_SIZE <= npcs->size; i++) {
        uint8_t *npc = npcs->data + i * NPC_SIZE;
        bool boss = false;
        for (int b = 0; b < BOSSES; b++)
            boss |= sanctuaries[b].person == i;
        if (npc[0] == NPC_IS_PRESENT || boss)
            continue;
        if (service_of((unsigned)i)) {
            npc[NPC_SHOWN] = 0;
            put16(npc + NPC_FLAG, 0);
        } else if (!LISTED(cave_talkers, i)) {
            hide(npc);
        }
    }
    unsigned sector = 0, index = 0;
    Person p;
    while (next_person(c->map, &sector, &index, &p)) {
        if ((p.id + 1) * NPC_SIZE <= npcs->size && LISTED(cave_talkers, p.id) && in_the_way(c, p.x, p.y))
            hide(npcs->data + p.id * NPC_SIZE);
    }
}

/* ---- Rooms ---- */

static bool find_rooms(Cave *c) {
    c->room_of_area = malloc((size_t)(c->area_count + 1) * sizeof(*c->room_of_area));
    c->rooms = calloc((size_t)c->exit_count + 1, sizeof(*c->rooms));
    c->by_room = malloc((size_t)(c->exit_count + 1) * sizeof(*c->by_room));
    if (!c->room_of_area || !c->rooms || !c->by_room)
        return false;
    for (int i = 0; i <= c->area_count; i++)
        c->room_of_area[i] = -1;
    int listed_exits = 0;
    for (int i = 0; i < c->exit_count; i++) {
        if (!c->exits[i].room || c->room_of_area[c->exits[i].room] >= 0)
            continue;
        const int area = c->exits[i].room;
        Room *r = &c->rooms[c->room_count];
        *r = (Room){.floor = -1, .first = (uint16_t)listed_exits};
        for (int k = i; k < c->exit_count; k++) {
            if (c->exits[k].room != area)
                continue;
            c->by_room[listed_exits++] = (uint16_t)k;
            r->count++;
        }
        c->room_of_area[area] = c->room_count++;
    }
    for (int i = 0; i < c->exit_count; i++)
        c->exits[i].room = c->exits[i].room ? c->room_of_area[c->exits[i].room] : -1;
    unsigned sector = 0, index = 0;
    Person p;
    while (next_person(c->map, &sector, &index, &p)) {
        if ((p.id + 1) * NPC_SIZE > c->tables->npcs.size)
            continue;
        const int area = area_near(c, p.x, p.y, 6, true);
        if (!area)
            continue;
        Room *r = &c->rooms[c->room_of_area[area]];
        r->services |= (uint8_t)service_of(p.id);
        r->presents += c->tables->npcs.data[p.id * NPC_SIZE] == NPC_IS_PRESENT;
    }
    return true;
}

/* ---- The maze ---- */

typedef struct {
    int list[MAX_EXITS];
    int count;
} Open;

static void connect(Cave *c, int a, int b) {
    c->exits[a].leads = b;
    c->exits[b].leads = a;
}

/* Every door of a room but the one it is entered by */
static void enter(Cave *c, Open *open, int room, int by, int floor) {
    Room *r = &c->rooms[room];
    r->floor = floor;
    for (int i = 0; i < r->count; i++) {
        const int e = c->by_room[r->first + i];
        if (c->exits[e].floor < 0)
            c->exits[e].floor = floor;
        if (e != by && c->exits[e].leads < 0 && !c->exits[e].boss)
            open->list[open->count++] = e;
    }
}

/* One of the open doors, more often one of the newer ones, so that a floor
 * goes somewhere instead of spreading evenly */
static int take_open(Cave *c, Open *open, bool deep) {
    const int from = deep ? open->count * 2 / 3 : random_below(&c->random, 3) ? open->count / 2 : 0;
    const int at = from + (int)random_below(&c->random, (size_t)(open->count - from));
    const int e = open->list[at];
    memmove(open->list + at, open->list + at + 1, (size_t)(--open->count - at) * sizeof(open->list[0]));
    return e;
}

static int random_door(Cave *c, int room) {
    const Room *r = &c->rooms[room];
    int choices[64], n = 0;
    for (int i = 0; i < r->count && n < 64; i++) {
        const int e = c->by_room[r->first + i];
        if (c->exits[e].leads < 0 && !c->exits[e].boss)
            choices[n++] = e;
    }
    return n ? choices[random_below(&c->random, (size_t)n)] : -1;
}

static bool add_room(Cave *c, Open *open, int room, int floor, bool deep) {
    const int in = random_door(c, room);
    if (in < 0)
        return false;
    connect(c, take_open(c, open, deep), in);
    enter(c, open, room, in, floor);
    return true;
}

static void mix_up(Cave *c, int *list, int count) {
    for (int i = count - 1; i > 0; i--) {
        const int k = (int)random_below(&c->random, (size_t)i + 1), was = list[i];
        list[i] = list[k];
        list[k] = was;
    }
}

int ancient_cave_floors(int length) {
    return length == CAVE_SHORT ? 3 : length == CAVE_MEDIUM ? 6 : length == CAVE_LONG ? CAVE_MAX_FLOORS : 0;
}

/* The door behind a boss. Seven are the ones that wait for the boss in the
 * real game as well. */
static int door_behind(Cave *c, int boss, int room, int x, int y) {
    const Room *r = &c->rooms[room];
    const unsigned flag = get16(c->tables->npcs.data + sanctuaries[boss].person * NPC_SIZE + NPC_FLAG);
    int best = -1, least = 1 << 20;
    for (int i = 0; i < c->exit_count; i++) {
        const Exit *e = &c->exits[i];
        if (e->flag == (DOOR_FLAG_SET | flag) && e->room == room)
            return i;
    }
    for (int i = 0; i < r->count; i++) {
        const Exit *e = &c->exits[c->by_room[r->first + i]];
        if (distance(e->x, e->y, x, y) < least) {
            least = distance(e->x, e->y, x, y);
            best = c->by_room[r->first + i];
        }
    }
    return best;
}

static bool make_maze(Cave *c, CavePlan *plan) {
    const int floors = plan->floors;
    int boss_room[BOSSES], behind[BOSSES], order[BOSSES];
    unsigned sector = 0, index = 0;
    Person p;
    for (int b = 0; b < BOSSES; b++) {
        boss_room[b] = behind[b] = -1;
        order[b] = b;
    }
    while (next_person(c->map, &sector, &index, &p)) {
        for (int b = 0; b < BOSSES; b++) {
            if (sanctuaries[b].person != p.id)
                continue;
            const int area = area_near(c, p.x, p.y, 6, true);
            if (!area)
                return false;
            boss_room[b] = c->room_of_area[area];
            behind[b] = door_behind(c, b, boss_room[b], p.x, p.y);
            if (behind[b] < 0 || c->exits[behind[b]].room != boss_room[b])
                return false;
        }
    }
    for (int b = 0; b < BOSSES; b++)
        if (boss_room[b] < 0)
            return false;
    mix_up(c, order, BOSSES);

    const uint8_t *start = c->tables->start.data;
    const int home = area_near(c, (int)get16(start), (int)get16(start + 2), 3, true);
    int last = -1;
    for (int i = 0; i < c->exit_count; i++)
        if (c->exits[i].x == LAST_X && c->exits[i].y == LAST_Y)
            last = i;
    if (!home || last < 0 || c->exits[last].room < 0)
        return false;
    plan->start_room = (uint16_t)c->room_of_area[home];
    plan->last_room = (uint16_t)c->exits[last].room;

    int *junctions = malloc((size_t)c->room_count * 3 * sizeof(int));
    Open *open = calloc((size_t)floors, sizeof(*open));
    if (!junctions || !open) {
        free(junctions);
        free(open);
        return false;
    }
    int *halls = junctions + c->room_count, *ends = halls + c->room_count;
    int junction_count = 0, hall_count = 0, end_count = 0;
    for (int r = 0; r < c->room_count; r++) {
        bool taken = r == plan->start_room || r == plan->last_room;
        for (int b = 0; b < BOSSES; b++)
            taken |= boss_room[b] == r;
        if (taken)
            continue;
        if (c->rooms[r].count >= 3)
            junctions[junction_count++] = r;
        else if (c->rooms[r].count == 2)
            halls[hall_count++] = r;
        else if (c->rooms[r].count == 1)
            ends[end_count++] = r;
    }
    mix_up(c, junctions, junction_count);
    mix_up(c, halls, hall_count);
    mix_up(c, ends, end_count);

    /* The doors that wait for a boss are set aside before anything is joined */
    for (int f = 0; f + 1 < floors; f++)
        c->exits[behind[order[f]]].boss = f + 1;
    bool ok = true;
    for (int f = 0; f < floors && ok; f++) {
        const int big = junction_count / CAVE_MAX_FLOORS, long_ways = hall_count / CAVE_MAX_FLOORS;
        if (f == 0) {
            enter(c, &open[0], plan->start_room, -1, 0);
        } else {
            open[f].list[open[f].count++] = behind[order[f - 1]];
        }
        int middle[64], n = 0;
        for (int i = 0; i < big && n < 64; i++)
            middle[n++] = junctions[f * big + i];
        for (int i = 0; i < long_ways && n < 64; i++)
            middle[n++] = halls[f * long_ways + i];
        /* The first room has three doors or more, so the way never runs out */
        mix_up(c, middle + 1, n - 1);
        for (int i = 0; i < n && ok; i++) {
            ok = open[f].count > 0 && add_room(c, &open[f], middle[i], f, false);
        }
        ok = ok && open[f].count > 0;
        if (!ok)
            break;
        if (f + 1 < floors) {
            ok = add_room(c, &open[f], boss_room[order[f]], f, true);
            c->exits[behind[order[f]]].floor = f;
        } else {
            connect(c, take_open(c, &open[f], true), last);
            c->rooms[plan->last_room].floor = f;
            c->exits[last].floor = f;
        }
    }

    /* Dead ends. First what every floor should have: a phone, a shop, a bed, a
     * doctor and a bank. Then rooms with presents before those without. */
    for (int pass = 0; pass < MAX_SERVICES + 2 && ok; pass++) {
        for (int turn = 0; turn < (pass < MAX_SERVICES ? 1 : MAX_EXITS); turn++) {
            bool any = false;
            for (int f = 0; f < floors; f++) {
                bool has = false;
                for (int r = 0; pass < MAX_SERVICES && r < c->room_count; r++)
                    has |= c->rooms[r].floor == f && c->rooms[r].services >> pass & 1;
                if (has || !open[f].count)
                    continue;
                for (int i = 0; i < end_count; i++) {
                    const Room *r = &c->rooms[ends[i]];
                    if (r->floor >= 0 || (pass < MAX_SERVICES    ? !(r->services >> pass & 1)
                                          : pass == MAX_SERVICES ? !r->presents
                                                                 : false))
                        continue;
                    /* A few doors are kept to join a floor to itself */
                    if (pass > MAX_SERVICES && open[f].count > 1 && !random_below(&c->random, 6)) {
                        const int a = take_open(c, &open[f], false);
                        connect(c, a, take_open(c, &open[f], false));
                    } else {
                        add_room(c, &open[f], ends[i], f, false);
                    }
                    any = true;
                    break;
                }
            }
            if (!any)
                break;
        }
    }
    for (int f = 0; f < floors && ok; f++) {
        while (open[f].count > 1) {
            const int a = take_open(c, &open[f], false);
            connect(c, a, take_open(c, &open[f], false));
        }
    }
    for (int f = 0; f + 1 < floors; f++)
        plan->bosses[f] = (uint16_t)order[f];
    free(junctions);
    free(open);
    return ok;
}

/* ---- What lives and lies on each floor ---- */

typedef struct {
    uint32_t value, thing;
} Ranked;

static int by_value(const void *a, const void *b) {
    const Ranked *x = a, *y = b;
    return x->value != y->value ? (x->value > y->value) - (x->value < y->value)
                                : (x->thing > y->thing) - (x->thing < y->thing);
}

static int floor_at(Cave *c, int x, int y) {
    const int area = area_at(c, x, y), room = area ? c->room_of_area[area] : -1;
    return room >= 0 ? c->rooms[room].floor : -1;
}

/* The best things lie deepest, give or take a little */
static bool fill_presents(Cave *c) {
    const RandomizerTable *npcs = &c->tables->npcs;
    const size_t people = npcs->size / NPC_SIZE;
    Ranked *things = malloc(people * 2 * sizeof(*things));
    if (!things)
        return false;
    Ranked *places = things + people;
    size_t count = 0, place_count = 0;
    unsigned sector = 0, index = 0;
    Person p;
    while (next_person(c->map, &sector, &index, &p)) {
        const uint8_t *npc = p.id < people ? npcs->data + p.id * NPC_SIZE : NULL;
        if (!npc || npc[0] != NPC_IS_PRESENT || count == people)
            continue;
        const uint32_t thing = get32(npc + NPC_GIFT);
        if (!thing || (thing < MONEY && story_item(c->tables, thing)))
            continue;
        const unsigned value = worth(c->tables, thing);
        things[count++] = (Ranked){value * (70 + (unsigned)random_below(&c->random, 61)) / 100, thing};
        const int area = area_near(c, p.x, p.y, 6, true);
        const int floor = area ? c->rooms[c->room_of_area[area]].floor : -1;
        if (floor >= 0)
            places[place_count++] = (Ranked){(uint32_t)(floor << 16) + (uint32_t)random_below(&c->random, 65536), p.id};
    }
    qsort(things, count, sizeof(*things), by_value);
    qsort(places, place_count, sizeof(*places), by_value);
    for (size_t i = 0; i < place_count; i++) {
        uint8_t *gift = npcs->data + places[i].thing * NPC_SIZE + NPC_GIFT;
        const uint32_t thing = things[(i * 2 + 1) * count / (place_count * 2)].thing;
        put16(gift, thing & 0xFFFF);
        put16(gift + 2, thing >> 16);
    }
    free(things);
    return true;
}

/* How strong the enemies are that one entry of the map brings, by level. 0 for
 * an entry without any. */
static unsigned placed_level(const RandomizerTables *t, unsigned placement, unsigned *run) {
    *run = 0;
    if ((placement + 1) * 4 > t->placement_ptrs.size || !placement)
        return 0;
    size_t at = get24(t->placement_ptrs.data + placement * 4) - PLACEMENTS_ROM_BASE;
    if (at + 4 > t->placements.size)
        return 0;
    const uint8_t *p = t->placements.data + at;
    const unsigned need = (p[2] ? 8 : 0) + (get16(p) && p[3] ? 8 : 0);
    unsigned total = 0, sum = 0;
    at += 4;
    for (; sum < need && at + 3 <= t->placements.size; at += 3) {
        const unsigned chances = t->placements.data[at], group = get16(t->placements.data + at + 1);
        sum += chances;
        GroupTraits traits;
        if (!group_traits(t, group, &traits))
            continue;
        *run = traits.run;
        unsigned most = 0;
        for (size_t e = get24(t->group_ptrs.data + group * GROUP_SIZE) - GROUPS_ROM_BASE;
             e + 3 <= t->groups.size && t->groups.data[e] != 0xFF; e += 3) {
            const unsigned level = t->enemies.data[get16(t->groups.data + e + 1) * ENEMY_SIZE + ENEMY_LEVEL];
            most = level > most ? level : most;
        }
        total += chances * most;
    }
    return sum ? total * 16 / sum : 0;
}

/* Each floor has the enemies of a stretch of the real game, weakest first */
static void fill_enemies(Cave *c, CaveTables *map, int floors) {
    enum { MOST = 512 };
    Ranked ranked[MOST] = {{0}};
    uint8_t runs[MOST];
    uint16_t becomes[CAVE_MAX_FLOORS][MOST];
    int count = 0;
    const unsigned placements = (unsigned)(c->tables->placement_ptrs.size / 4);
    memset(becomes, 0xFF, sizeof(becomes));
    for (unsigned i = 0; i < placements && i < MOST; i++) {
        unsigned run;
        const unsigned level = placed_level(c->tables, i, &run);
        runs[i] = (uint8_t)run;
        if (level)
            ranked[count++] = (Ranked){level, i};
    }
    qsort(ranked, (size_t)count, sizeof(ranked[0]), by_value);
    for (int cy = 0; cy < ENEMY_CELLS_H; cy++) {
        for (int cx = 0; cx < ENEMY_CELLS_W; cx++) {
            uint8_t *cell = map->enemy_map.data + (cy * ENEMY_CELLS_W + cx) * 2;
            const unsigned was = get16(cell);
            int floor = -1;
            for (int i = 0; i < ENEMY_CELL * ENEMY_CELL && floor < 0; i++)
                floor = floor_at(c, cx * ENEMY_CELL + i % ENEMY_CELL, cy * ENEMY_CELL + i / ENEMY_CELL);
            if (!was || was >= MOST || floor < 0)
                continue;
            uint16_t *now = &becomes[floor][was];
            if (*now == 0xFFFF) {
                *now = (uint16_t)was;
                const int from = floor * count / floors, to = (floor + 1) * count / floors;
                int fitting = 0;
                for (int i = from; i < to; i++)
                    if (runs[ranked[i].thing] == runs[was] && !random_below(&c->random, (size_t)++fitting))
                        *now = (uint16_t)ranked[i].thing;
            }
            put16(cell, *now);
        }
    }
}

static unsigned boss_strength(const RandomizerTables *t, unsigned group) {
    unsigned most = 0;
    for (size_t e = get24(t->group_ptrs.data + group * GROUP_SIZE) - GROUPS_ROM_BASE;
         e + 3 <= t->groups.size && t->groups.data[e] != 0xFF; e += 3) {
        const size_t id = get16(t->groups.data + e + 1);
        const unsigned level = (id + 1) * ENEMY_SIZE <= t->enemies.size ? t->enemies.data[id * ENEMY_SIZE + ENEMY_LEVEL] : 0;
        most = level > most ? level : most;
    }
    return most;
}

/* The bosses of the sanctuaries trade places, so that each floor's is stronger */
static void fill_bosses(const Cave *c, CavePlan *plan) {
    uint8_t *groups = c->tables->group_ptrs.data;
    uint8_t was[BOSSES][GROUP_SIZE];
    Ranked ranked[BOSSES];
    bool used[BOSSES] = {false}, given[BOSSES] = {false};
    const int fights = plan->floors - 1;
    for (int b = 0; b < BOSSES; b++) {
        memcpy(was[b], groups + sanctuaries[b].battle * GROUP_SIZE, GROUP_SIZE);
        ranked[b] = (Ranked){boss_strength(c->tables, sanctuaries[b].battle), (uint32_t)b};
    }
    qsort(ranked, BOSSES, sizeof(ranked[0]), by_value);
    for (int f = 0; f < fights; f++) {
        const int pick = (int)ranked[fights > 1 ? f * (BOSSES - 1) / (fights - 1) : 0].thing, place = plan->bosses[f];
        memcpy(groups + sanctuaries[place].battle * GROUP_SIZE, was[pick], GROUP_SIZE);
        used[pick] = given[place] = true;
        plan->bosses[f] = sanctuaries[place].battle;
    }
    for (int b = 0, next = 0; b < BOSSES; b++) {
        if (given[b])
            continue;
        while (used[next])
            next++;
        memcpy(groups + sanctuaries[b].battle * GROUP_SIZE, was[next], GROUP_SIZE);
        used[next] = true;
    }
}

/* Everyone sets out together. A shorter cave starts them stronger and teaches
 * them faster, as Giygas is as strong as ever. */
static void set_out(const Cave *c, const RandomizerOptions *o) {
    const unsigned level = o->cave == CAVE_SHORT ? 15 : o->cave == CAVE_MEDIUM ? 10 : 5;
    const unsigned times = o->cave == CAVE_SHORT ? 6 : o->cave == CAVE_MEDIUM ? 3 : 2; /* halves */
    for (int i = 0; i < 4; i++) {
        uint8_t *who = c->tables->start.data + i * START_SIZE;
        put16(who + START_LEVEL, level);
        put16(who + START_EXP, 0);
    }
    /* What the story would have handed them by now */
    static const struct { uint8_t who, item; } gear[] = {
        {0, 17},  /* Cracked bat */
        {0, 177}, /* ATM card */
        {1, 28},  /* Fry pan */
        {2, 50},  /* Slingshot */
    };
    for (size_t i = 0; i < sizeof(gear) / sizeof(*gear); i++) {
        uint8_t *items = c->tables->start.data + gear[i].who * START_SIZE + START_ITEMS;
        uint8_t *spare = memchr(items, 0, START_SIZE - START_ITEMS);
        if (spare && !memchr(items, gear[i].item, START_SIZE - START_ITEMS))
            *spare = gear[i].item;
    }
    const unsigned money = get16(c->tables->start.data + START_MONEY);
    put16(c->tables->start.data + START_MONEY, money + 300);
    for (size_t i = 0; (i + 1) * ENEMY_SIZE <= c->tables->enemies.size; i++) {
        uint8_t *exp = c->tables->enemies.data + i * ENEMY_SIZE + ENEMY_EXP;
        const uint32_t now = get32(exp) / 2 * times + get32(exp) % 2 * times / 2;
        put16(exp, now & 0xFFFF);
        put16(exp + 2, now >> 16);
    }
}

/* ---- Writing it down ---- */

static bool write_doors(Cave *c, CaveTables *map) {
    unsigned sector = 0, index = 0;
    size_t *made = calloc((size_t)c->exit_count, sizeof(*made));
    if (!made)
        return false;
    size_t end = map->door_data.size;
    const size_t limit = map->door_data.size + CAVE_DOOR_ROOM;
    /* The way in to Giygas keeps its script: it sets up what happens there */
    uint32_t last_text = 0;
    for (int i = 0; i < c->exit_count; i++)
        if (c->exits[i].x == LAST_X && c->exits[i].y == LAST_Y && c->exits[i].partner >= 0)
            last_text = c->exits[c->exits[i].partner].text;
    DoorTile d;
    while (next_door(map, &sector, &index, &d)) {
        /* A few empty sectors point into the middle of another one's list */
        if (!(c->walls[d.y * MAP_W + d.x] & TRIGGER))
            continue;
        if (d.entry[2] == DOOR_IS_TEXT) {
            d.entry[2] = DOOR_DOES_NOTHING;
            continue;
        }
        if (d.entry[2] != DOOR_LEADS)
            continue;
        const int at = c->door_at[d.y * MAP_W + d.x];
        const Exit *e = at >= 0 ? &c->exits[at] : NULL;
        if (!e || e->leads < 0) {
            d.entry[2] = DOOR_DOES_NOTHING;
            continue;
        }
        if (!made[at]) {
            const Exit *to = &c->exits[e->leads];
            if (end + DOOR_SIZE > limit || end > 0x7FFF - DOOR_SIZE) {
                free(made);
                return false;
            }
            uint8_t *door = map->door_data.data + end;
            memset(door, 0, DOOR_SIZE);
            if (to->x == LAST_X && to->y == LAST_Y) {
                put16(door, (unsigned)last_text & 0xFFFF);
                put16(door + 2, (unsigned)(last_text >> 16));
            }
            if (e->boss) {
                put16(door + DOOR_FLAG, DOOR_FLAG_SET | (e->boss - 1u));
            }
            memcpy(door + DOOR_Y, to->arrival, sizeof(to->arrival));
            door[DOOR_STYLE] = e->style;
            made[at] = end;
            end += DOOR_SIZE;
        }
        put16(d.entry + 3, (unsigned)made[at]);
    }
    map->door_data.size = end;
    free(made);
    return true;
}

bool ancient_cave_build(const RandomizerOptions *o, RandomizerTables *t, CaveTables *map, CavePlan *plan) {
    Cave c = {.map = map, .tables = t, .random = random_stream(o->seed, 100)};
    *plan = (CavePlan){.floors = ancient_cave_floors(o->cave)};
    if (map->sectors.size < SECTORS_W * SECTORS_H * 2 || map->tilesets.size < SECTOR_KINDS * 2 ||
        map->door_ptrs.size < SECTORS_W * SECTORS_H * 4 || map->people_ptrs.size < SECTORS_W * SECTORS_H * 2 ||
        map->enemy_map.size < ENEMY_CELLS_W * ENEMY_CELLS_H * 2 || t->start.size < START_SIZE * 4 ||
        t->npcs.size < 1300 * NPC_SIZE || !plan->floors)
        return false;
    c.walls = malloc(MAP_W * MAP_H);
    c.area = calloc(MAP_W * MAP_H, sizeof(*c.area));
    c.stack = malloc(MAP_W * MAP_H * sizeof(*c.stack));
    c.door_at = malloc(MAP_W * MAP_H * sizeof(*c.door_at));
    c.exits = malloc(MAX_EXITS * sizeof(*c.exits));
    bool ok = c.walls && c.area && c.stack && c.door_at && c.exits;
    if (ok) {
        read_walls(&c);
        find_areas(&c);
        c.joined = malloc((size_t)(c.area_count + 1) * sizeof(*c.joined));
        ok = c.joined != NULL;
    }
    if (ok) {
        for (int i = 0; i <= c.area_count; i++)
            c.joined[i] = i;
        join_stairs(&c);
        ok = find_exits(&c);
    }
    if (ok) {
        pair_exits(&c);
        ok = drop_shared_exits(&c) && find_rooms(&c) && make_maze(&c, plan);
    }
    if (ok) {
        plan->doors = calloc((size_t)c.exit_count, sizeof(*plan->doors));
        ok = plan->doors != NULL;
    }
    if (ok) {
        plan->door_count = c.exit_count;
        for (int i = 0; i < c.exit_count; i++) {
            const Exit *e = &c.exits[i];
            plan->doors[i] = (CaveDoor){e->x, e->y, (uint16_t)e->room, (int16_t)e->leads, (int8_t)e->floor,
                                        (uint8_t)e->boss};
            /* From the number of the floor to the flag its boss sets */
            if (e->boss)
                c.exits[i].boss = 1 + (int)get16(t->npcs.data +
                                                 sanctuaries[plan->bosses[e->boss - 1]].person * NPC_SIZE + NPC_FLAG);
        }
        place_people(&c);
        fill_enemies(&c, map, plan->floors);
        fill_bosses(&c, plan);
        set_out(&c, o);
        ok = fill_presents(&c) && write_doors(&c, map);
    }
    free(c.walls);
    free(c.area);
    free(c.stack);
    free(c.joined);
    free(c.door_at);
    free(c.exits);
    free(c.rooms);
    free(c.room_of_area);
    free(c.by_room);
    return ok;
}
