/* The spoiler file of a randomizer adventure: what the shuffle changed, in plain
 * text. Names of items, enemies and sprites come from the player's own game. */
#include "sdl2_randomizer.h"
#include "sdl2_characters.h"
#include "sdl2_museum.h"
#include "data/asset_pack.h"
#include "data/assets.h"
#include <SDL.h>
#include <stdlib.h>
#include <string.h>

enum {
    ITEM = 39, NPC = 17, GIFT = 13, IS_PRESENT = 2, MONEY = 256, SHELF = 7, ENEMY = 94, PSI = 15,
    NAME = 48, NAMES_LINE = 200,
};
static const char *const people[] = {"Ness", "Paula", "Jeff", "Poo"};

static unsigned get16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static unsigned get24(const uint8_t *p) { return get16(p) | (unsigned)p[2] << 16; }

/* The game's text is ASCII + 0x30 */
static void read_name(const uint8_t *from, char out[NAME]) {
    size_t n = 0;
    out[0] = '\0';
    for (int i = 0; i < 25 && from[i]; i++) {
        const int c = from[i] - 0x30;
        if (c == '|') /* the player's name */
            n = SDL_strlcat(out, "Ness", NAME);
        else if (c >= ' ' && c <= '~' && n + 1 < NAME)
            out[n++] = (char)(c == '`' ? ' ' : c), out[n] = '\0';
    }
}

static const char *item_name(const RandomizerTables *t, unsigned item) {
    static char name[NAME];
    name[0] = '\0';
    if ((item + 1) * ITEM <= t->items.size)
        read_name(t->items.data + item * ITEM, name);
    return name;
}

static const char *enemy_name(const RandomizerTables *t, unsigned enemy) {
    static char name[NAME];
    name[0] = '\0';
    if ((enemy + 1) * ENEMY <= t->enemies.size)
        read_name(t->enemies.data + enemy * ENEMY + 1, name);
    return name;
}

/* Where the presents are, by the first of a run of them in the game's data */
static const struct { uint16_t first; const char *name; } places[] = {
    {1407, "Onett"}, {1412, "Ness's house"}, {1413, "Giant Step cave"}, {1416, "Twoson"},
    {1417, "Polestar Preschool, Twoson"}, {1418, "House in Twoson"}, {1419, "Happy Happy headquarters"},
    {1421, "Peaceful Rest Valley"}, {1427, "Lilliput Steps cave"}, {1430, "Threed"},
    {1434, "Under Threed"}, {1436, "Snow Wood Boarding School"}, {1443, "Dr. Andonuts's lab"},
    {1444, "Brick Road's dungeon"}, {1449, "Rainy Circle cave"}, {1452, "Stonehenge base"},
    {1460, "Master Belch's factory"}, {1466, "Milky Well cave"}, {1467, "Grapefruit Falls"},
    {1469, "Saturn Valley cave"}, {1470, "Saturn Valley"}, {1471, "Saturn Valley cave"}, {1474, "Monkey caves"},
    {1489, "Dusty Dunes Desert"}, {1497, "Gold mine"}, {1511, "Fourside"}, {1512, "Department store, lights out"},
    {1514, "Moonside"}, {1519, "Fourside sewers"}, {1524, "Pyramid"}, {1530, "Dungeon Man"}, {1542, "Dalaam"},
    {1549, "Pink Cloud cave"}, {1552, "Deep Darkness"}, {1558, "Lumine Hall"}, {1567, "Tenda Village"},
    {1568, "Lost Underworld"}, {1573, "Fire Spring"}, {1578, "Magicant"}, {1583, "Cave of the Past"},
    {1584, NULL},
};

static const char *place_name(unsigned npc) {
    const char *name = NULL;
    for (size_t i = 0; i < SDL_arraysize(places) && places[i].first <= npc; i++)
        name = places[i].name;
    return name ? name : "Elsewhere";
}

static const char *const shops[] = {
    [1] = "Onett drugstore, gear", [2] = "Onett drugstore, medicine", [3] = "Summers ice cream",
    [4] = "Onett burger shop", [5] = "Onett bakery", [6] = "Twoson burger shop", [7] = "Twoson bakery",
    [8] = "Twoson department store, gear", [9] = "Twoson department store, medicine", [10] = "Summers magic tarts",
    [11] = "Burglin Park junk shop", [14] = "Burglin Park bakery", [15] = "Burglin Park banana stand",
    [16] = "Happy Happy Village drugstore, gear", [17] = "Threed drugstore, gear", [18] = "Threed drugstore, medicine",
    [19] = "Threed arms dealer", [20] = "Threed bakery", [21] = "Scaraba water seller", [22] = "Winters drugstore",
    [23] = "Saturn Valley shop, gear", [24] = "Dusty Dunes drugstore, gear", [25] = "Dusty Dunes arms dealer",
    [26] = "Fourside bakery", [27] = "Fourside department store, gear", [28] = "Fourside department store, medicine",
    [29] = "Fourside department store, food", [30] = "Fourside department store, condiments",
    [31] = "Fourside department store, toys", [32] = "Fourside department store, sports",
    [33] = "Fourside burger shop", [34] = "Fourside arms dealer", [35] = "Fourside junk shop",
    [36] = "Monkey caves shop", [38] = "Summers shop, gear", [39] = "Summers shop, food", [40] = "Summers restaurant",
    [41] = "Scaraba shop, medicine", [43] = "Scaraba snake seller", [44] = "Scaraba bazaar, gear",
    [45] = "Scaraba arms dealer", [46] = "Deep Darkness businessman", [50] = "Saturn Valley shop, pendants",
    [51] = "Scaraba oasis shop", [52] = "Magicant shop", [53] = "Lost Underworld shop",
    [54] = "Twoson condiments", [55] = "Happy Happy Village drugstore, food", [56] = "Grapefruit Falls shop",
    [57] = "Saturn Valley shop, food", [58] = "Dusty Dunes drugstore, food", [59] = "Dusty Dunes lunch stand",
    [60] = "Moonside hotel", [61] = "Dalaam restaurant", [62] = "Scaraba bazaar, food", [63] = "Scaraba condiments",
    [64] = "Stonehenge base shop", [65] = "Winters shop",
};

static void title(FILE *f, const char *text) {
    fprintf(f, "\n%s\n", text);
    for (size_t i = strlen(text); i; i--)
        fputc('-', f);
    fputc('\n', f);
}

static void presents(FILE *f, const RandomizerTables *t) {
    const char *place = "";
    title(f, "Presents");
    for (unsigned i = 0; (i + 1) * NPC <= t->npcs.size; i++) {
        const uint8_t *npc = t->npcs.data + i * NPC;
        const unsigned gift = get16(npc + GIFT);
        if (npc[0] != IS_PRESENT || gift == 0 || gift == MONEY)
            continue;
        if (place != place_name(i))
            fprintf(f, "%s:\n", place = place_name(i));
        if (gift > MONEY)
            fprintf(f, "  $%u\n", gift - MONEY);
        else
            fprintf(f, "  %s\n", item_name(t, gift));
    }
}

static void stock(FILE *f, const RandomizerTables *t) {
    title(f, "Shops");
    for (size_t i = 0; i < SDL_arraysize(shops) && (i + 1) * SHELF <= t->stores.size; i++) {
        if (!shops[i])
            continue;
        fprintf(f, "%s:\n", shops[i]);
        for (int n = 0; n < SHELF; n++) {
            const unsigned item = t->stores.data[i * SHELF + (size_t)n];
            if (item)
                fprintf(f, "  %s, $%u\n", item_name(t, item), get16(t->items.data + item * ITEM + 26));
        }
    }
}

static void enemies(FILE *f, const RandomizerTables *t) {
    static char seen[256][NAME];
    int count = 0;
    title(f, "Enemies");
    for (unsigned i = 1; (i + 1) * ENEMY <= t->enemies.size; i++) {
        const uint8_t *e = t->enemies.data + i * ENEMY;
        const char *name = enemy_name(t, i);
        bool again = !*name || !e[55];
        for (int n = 0; n < count && !again; n++)
            again = !strcmp(seen[n], name);
        if (again)
            continue;
        if (count < (int)SDL_arraysize(seen))
            SDL_strlcpy(seen[count++], name, NAME);
        fprintf(f, "%s: HP %u, offense %u, defense %u, speed %u, EXP %u, $%u", name, get16(e + 33), get16(e + 56),
                get16(e + 58), e[60], get16(e + 37) | get16(e + 39) << 16, get16(e + 41));
        if (e[88])
            fprintf(f, ", drops %s", item_name(t, e[88]));
        fputc('\n', f);
    }
}

static void group_name(const RandomizerTables *t, unsigned group, char out[NAMES_LINE]) {
    out[0] = '\0';
    size_t at = get24(t->group_ptrs.data + group * 8) - 0xD0D52Du;
    for (; at + 3 <= t->groups.size && t->groups.data[at] != 0xFF; at += 3) {
        const unsigned many = t->groups.data[at];
        char part[NAME + 8];
        SDL_snprintf(part, sizeof(part), many > 1 ? "%s%s x%u" : "%s%s", out[0] ? ", " : "",
                     enemy_name(t, get16(t->groups.data + at + 1)), many);
        SDL_strlcat(out, part, NAMES_LINE);
    }
}

static void wild_enemies(FILE *f, const RandomizerTables *before, const RandomizerTables *after) {
    title(f, "Wild enemies: who used to live there, and who does now");
    static uint16_t becomes[484];
    memset(becomes, 0, sizeof(becomes));
    for (size_t i = 1; (i + 1) * 4 <= before->placement_ptrs.size; i++) {
        size_t at = get24(before->placement_ptrs.data + i * 4) - 0xD0BBACu;
        if (at + 4 > before->placements.size)
            continue;
        const uint8_t *p = before->placements.data + at;
        const int need = (p[2] ? 8 : 0) + (get16(p) && p[3] ? 8 : 0);
        at += 4;
        for (int sum = 0; sum < need && at + 3 <= before->placements.size; at += 3) {
            sum += before->placements.data[at];
            const unsigned was = get16(before->placements.data + at + 1);
            if (was < SDL_arraysize(becomes))
                becomes[was] = (uint16_t)get16(after->placements.data + at + 1);
        }
    }
    for (unsigned i = 1; i < SDL_arraysize(becomes); i++) {
        char was[NAMES_LINE], now[NAMES_LINE];
        if (!becomes[i] || becomes[i] == i || (i + 1) * 8 > before->group_ptrs.size)
            continue;
        group_name(before, i, was);
        group_name(before, becomes[i], now);
        if (strcmp(was, now) != 0)
            fprintf(f, "%s -> %s\n", was, now);
    }
}

static void abilities(FILE *f, const RandomizerTables *t) {
    static const char *const names[] = {
        NULL, "PSI of your favorite thing", "PSI Fire", "PSI Freeze", "PSI Thunder", "PSI Flash", "PSI Starstorm",
        "Lifeup", "Healing", "Shield", "PSI Shield", "Offense up", "Defense down", "Hypnosis", "PSI Magnet",
        "Paralysis", "Brainshock",
    };
    static const char *const strengths[] = {"", "alpha", "beta", "gamma", "sigma", "omega"};
    title(f, "PSI, by the level it is learned at");
    for (int who = 0; who < 3; who++) {
        fprintf(f, "%s:\n", people[who == 2 ? 3 : who]); /* not Jeff */
        for (int level = 1; level < 100; level++)
            for (size_t i = 0; (i + 1) * PSI <= t->psi.size; i++) {
                const uint8_t *p = t->psi.data + i * PSI;
                if (p[6 + who] == level && p[0] && p[0] < SDL_arraysize(names) && p[1] < SDL_arraysize(strengths))
                    fprintf(f, "  %d: %s %s\n", level, names[p[0]], strengths[p[1]]);
            }
    }
}

static void growth(FILE *f, const RandomizerTables *before, const RandomizerTables *after) {
    static const char *const stats[] = {"offense", "defense", "speed", "guts", "vitality", "IQ", "luck"};
    title(f, "How fast stats grow, and how fast they used to");
    for (size_t who = 0; who < SDL_arraysize(people) && (who + 1) * 7 <= after->growth.size; who++) {
        fprintf(f, "%s:", people[who]);
        for (size_t i = 0; i < 7; i++)
            fprintf(f, "%s %s %d (%d)", i ? "," : "", stats[i], after->growth.data[who * 7 + i],
                    before->growth.data[who * 7 + i]);
        fputc('\n', f);
    }
}

/* Whose pictures a sprite has now, by the first of them */
static int looks_like(const RandomizerTables *before, const RandomizerTables *after, unsigned sprite) {
    enum { HEADER = 9, FACING_DOWN = 8 };
    const size_t at = (uint16_t)(get16(after->sprite_ptrs.data + sprite * 4) - 0x1A7Fu);
    for (unsigned i = 1; (i + 1) * 4 <= before->sprite_ptrs.size; i++) {
        const size_t old = (uint16_t)(get16(before->sprite_ptrs.data + i * 4) - 0x1A7Fu);
        if (old + HEADER + 16 <= before->sprites.size && at + HEADER + 16 <= after->sprites.size &&
            !memcmp(after->sprites.data + at, before->sprites.data + old, HEADER) &&
            !memcmp(after->sprites.data + at + HEADER + FACING_DOWN, before->sprites.data + old + HEADER + FACING_DOWN, 8))
            return (int)i;
    }
    return 0;
}

static void looks(FILE *f, const RandomizerTables *before, const RandomizerTables *after, bool redux, bool party) {
    title(f, party ? "The party, and who they look like" : "Townspeople, and who they look like");
    /* The new looks of the four come after everybody the game has */
    const size_t heroes = 0x1A7Fu + before->sprites.size;
    for (unsigned i = 1; (i + 1) * 4 <= before->sprite_ptrs.size; i++) {
        char name[NAME], other[NAME];
        const unsigned was = get16(before->sprite_ptrs.data + i * 4), now = get16(after->sprite_ptrs.data + i * 4);
        if (was == now || (now >= heroes) != party || (party && (i > SDL_arraysize(people) || characters_picked((int)i - 1)[0])))
            continue;
        const int like = looks_like(before, after, i);
        if (museum_sprite_name((int)i, redux, name) && museum_sprite_name(like, redux, other))
            fprintf(f, "%s -> %s\n", name, other);
    }
}

static void songs(FILE *f, const RandomizerTables *before, const RandomizerTables *after, bool redux) {
    bool told[256] = {false};
    title(f, "Music: what used to play, and what does now");
    for (size_t part = 0; part < 2; part++) {
        const RandomizerTable *a = part ? &before->enemies : &before->music, *b = part ? &after->enemies : &after->music;
        for (size_t at = part ? 55 : 2; at < a->size; at += part ? ENEMY : 4) {
            char was[NAME], now[NAME];
            if (told[a->data[at]] || a->data[at] == b->data[at])
                continue;
            told[a->data[at]] = true;
            museum_song_name(a->data[at], redux, was);
            museum_song_name(b->data[at], redux, now);
            fprintf(f, "%s -> %s\n", was, now);
        }
    }
}

enum { MUSIC_LISTS = 0x5A39 }; /* where overworld_event_music starts in its bank */

/* What a part of the map sounds like tells best where it is */
static void sounds_like(const RandomizerTables *before, bool redux, unsigned x, unsigned y, char out[NAME]) {
    const uint8_t *zones = ASSET_DATA(ASSET_DATA_PER_SECTOR_MUSIC_BIN);
    const uint8_t *lists = ASSET_DATA(ASSET_DATA_OVERWORLD_EVENT_MUSIC_PTR_TABLE_BIN);
    const size_t sector = y / 16 * 32 + x / 32;
    SDL_strlcpy(out, "Somewhere", NAME);
    if (sector >= ASSET_SIZE(ASSET_DATA_PER_SECTOR_MUSIC_BIN))
        return;
    const size_t zone = zones[sector];
    if (zone * 2 + 2 > ASSET_SIZE(ASSET_DATA_OVERWORLD_EVENT_MUSIC_PTR_TABLE_BIN))
        return;
    size_t at = (get16(lists + zone * 2) & 0x7FFF) - MUSIC_LISTS;
    while (at + 4 <= before->music.size && get16(before->music.data + at))
        at += 4; /* songs for later in the story */
    if (at + 4 <= before->music.size && before->music.data[at + 2])
        museum_song_name(before->music.data[at + 2], redux, out);
}

/* The way through the Ancient Cave: which door to take in every room */
static void cave(FILE *f, const RandomizerTables *before, const RandomizerTables *after, bool redux,
                 const CavePlan *plan) {
    const int count = plan->door_count;
    int *from = malloc((size_t)count * sizeof(int)), *queue = malloc((size_t)count * sizeof(int));
    int *way = malloc((size_t)count * sizeof(int));
    title(f, "The way through the Ancient Cave");
    fprintf(f, "Rooms go by the music they have in the normal game. Up, down, left and right\n"
               "are from where you come in.\n");
    int here = -1; /* the door the party came in by */
    unsigned room = plan->start_room;
    unsigned x = get16(before->start.data), y = get16(before->start.data + 2);
    for (int floor = 0; floor < plan->floors && from && queue && way; floor++) {
        const bool last = floor + 1 == plan->floors;
        char boss[NAMES_LINE] = "Giygas";
        if (!last)
            group_name(after, plan->bosses[floor], boss);
        fprintf(f, "\nFloor %d, %s at the end\n", floor + 1, boss);
        /* Breadth first over the doors, up to the one that waits for the boss */
        int head = 0, tail = 0, goal = -1;
        for (int i = 0; i < count; i++)
            from[i] = -2;
        for (int i = 0; i < count; i++) {
            if (plan->doors[i].room == room && plan->doors[i].leads >= 0 && plan->doors[i].floor == floor) {
                from[i] = -1;
                queue[tail++] = i;
            }
        }
        while (head < tail && goal < 0) {
            const int door = queue[head++];
            const CaveDoor *out = &plan->doors[plan->doors[door].leads];
            if (last ? out->room == plan->last_room : plan->doors[door].boss == floor + 1) {
                goal = door;
                break;
            }
            if (plan->doors[door].boss)
                continue;
            for (int i = 0; i < count; i++) {
                if (from[i] == -2 && plan->doors[i].room == out->room && plan->doors[i].leads >= 0) {
                    from[i] = door;
                    queue[tail++] = i;
                }
            }
        }
        int steps = 0;
        for (int i = goal; i >= 0; i = from[i])
            way[steps++] = i;
        while (steps--) {
            const CaveDoor *door = &plan->doors[way[steps]];
            char place[NAME];
            if (here >= 0) {
                x = plan->doors[here].x;
                y = plan->doors[here].y;
            }
            const int right = door->x - (int)x, down = door->y - (int)y;
            const int far = SDL_max(SDL_abs(right), SDL_abs(down));
            const char *const up_down = SDL_abs(down) * 3 < far ? "" : down < 0 ? "up" : "down";
            const char *const side = SDL_abs(right) * 3 < far ? "" : right < 0 ? "left" : "right";
            sounds_like(before, redux, door->x, door->y, place);
            fprintf(f, "  %s: %s%s%s%s\n", place, far < 3 ? "back" : up_down, *up_down && *side ? " and " : "",
                    far < 3 ? "" : side, far > 48 ? ", far" : "");
            here = door->leads;
            room = plan->doors[here].room;
        }
    }
    free(from);
    free(queue);
    free(way);
}

void randomizer_spoilers(FILE *f, const RandomizerOptions *o, const RandomizerTables *before,
                         const RandomizerTables *after, const CavePlan *plan) {
    static const char *const styles[] = {"off", "light", "fair", "chaos"};
    char code[RANDOMIZER_CODE_SIZE];
    const uint8_t *on = o->style;
    randomizer_code(o, code);
    fprintf(f, "SaturnValley randomizer %s\n%s\n\nEverything below is a spoiler.\n", code,
            o->redux ? "MaternalBound Redux" : "EarthBound");
    title(f, "Choices");
    static const char *const caves[] = {"off", "short", "medium", "long"};
    fprintf(f, "Ancient Cave: %s\n", caves[o->cave]);
    for (int i = 0; i < RANDOM_KINDS; i++)
        fprintf(f, "%s: %s\n", randomizer_kind_name((RandomizerKind)i), styles[on[i]]);
    if (o->cave)
        cave(f, before, after, o->redux, plan);
    if (on[RANDOM_START] || o->cave) {
        title(f, "Ness starts with");
        fprintf(f, "$%u\n", get16(after->start.data + 4));
        for (int i = 10; i < 20; i++)
            if (after->start.data[i])
                fprintf(f, "%s\n", item_name(after, after->start.data[i]));
    }
    bool own = false;
    for (int i = 0; i < CHARACTER_HEROES; i++)
        own = own || characters_picked(i)[0];
    if (own)
        title(f, "From your characters folder");
    for (int i = 0; i < CHARACTER_HEROES; i++)
        if (characters_picked(i)[0])
            fprintf(f, "%s -> %s\n", people[i], characters_picked(i));
    if (on[RANDOM_PARTY])
        looks(f, before, after, o->redux, true);
    if (on[RANDOM_GROWTH])
        growth(f, before, after);
    if (on[RANDOM_PSI])
        abilities(f, after);
    if (on[RANDOM_PRESENTS] || o->cave)
        presents(f, after);
    if (on[RANDOM_SHOPS] || on[RANDOM_PRICES])
        stock(f, after);
    if (on[RANDOM_ENEMIES])
        wild_enemies(f, before, after);
    if (on[RANDOM_DROPS] || on[RANDOM_STRENGTH] || on[RANDOM_REWARDS])
        enemies(f, after);
    if (on[RANDOM_PEOPLE])
        looks(f, before, after, o->redux, false);
    if (on[RANDOM_MUSIC])
        songs(f, before, after, o->redux);
}
