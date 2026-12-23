#include "game/randomizer.h"

#include <stdlib.h>
#include <string.h>

enum {
    ITEM_SIZE = 39, ITEM_TYPE = 25, ITEM_COST = 26,
    NPC_SIZE = 17, NPC_GIFT = 13, NPC_IS_PRESENT = 2,
    ENEMY_SIZE = 94, ENEMY_SPRITE = 30, ENEMY_RUN = 32, ENEMY_HP = 33, ENEMY_OFFENSE = 56,
    ENEMY_BOSS = 86, ENEMY_DROP = 88,
    STORE_SIZE = 7, GROUP_SIZE = 8, GROUP_FLEE = 4,
    MONEY = 256, /* a present holding this or more has that many dollars in it */
    FIRST_STORY_GROUP = 431, /* from here on battles are started by the story */
};
#define GROUPS_ROM_BASE 0xD0D52Du
#define PLACEMENTS_ROM_BASE 0xD0BBACu
#define SPRITES_ROM_LOWORD 0x1A7Fu

static unsigned get16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static void put16(uint8_t *p, unsigned v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static uint32_t get24(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16; }

/* ---- Random numbers and codes ---- */

/* splitmix64, so that every system agrees */
static uint64_t mix(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
}

typedef struct { uint64_t state; } Random;

/* A stream for each kind of shuffle, so turning one off leaves the others alone */
static Random random_stream(uint32_t seed, unsigned kind) {
    return (Random){mix((uint64_t)seed << 8 | kind)};
}

static size_t random_below(Random *r, size_t count) {
    r->state += 0x9E3779B97F4A7C15u;
    return (size_t)(((mix(r->state) >> 32) * (uint64_t)count) >> 32);
}

/* No I, L, O or U: easy to read out and to copy by hand */
static const char digits[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

static unsigned check_bits(uint64_t payload) { return (unsigned)(mix(payload + 1) >> 60); }

void randomizer_code(const RandomizerOptions *o, char out[RANDOMIZER_CODE_SIZE]) {
    /* 28 bits of seed, 6 options, 2 of version, 4 to catch typing mistakes */
    uint64_t payload = (uint64_t)(o->seed % RANDOMIZER_SEEDS) << 8 | RANDOMIZER_VERSION << 6 |
                       (unsigned)o->redux << 5 | (unsigned)o->wild << 4 | (unsigned)o->enemies << 3 |
                       (unsigned)o->drops << 2 | (unsigned)o->shops << 1 | (unsigned)o->presents;
    uint64_t bits = payload << 4 | check_bits(payload);
    for (int i = 0, shift = 35; i < RANDOMIZER_CODE_SIZE - 1; i++) {
        if (i == 4) {
            out[i] = '-';
            continue;
        }
        out[i] = digits[bits >> shift & 31];
        shift -= 5;
    }
    out[RANDOMIZER_CODE_SIZE - 1] = '\0';
}

bool randomizer_parse(const char *code, RandomizerOptions *o) {
    uint64_t bits = 0;
    int count = 0;
    for (; *code; code++) {
        char c = *code;
        if (c == '-' || c == ' ')
            continue;
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        c = c == 'O' ? '0' : c == 'I' || c == 'L' ? '1' : c;
        const char *digit = strchr(digits, c);
        if (!digit || ++count > 8)
            return false;
        bits = bits << 5 | (uint64_t)(digit - digits);
    }
    const uint64_t payload = bits >> 4;
    if (count != 8 || check_bits(payload) != (bits & 15) || (payload >> 6 & 3) != RANDOMIZER_VERSION)
        return false;
    *o = (RandomizerOptions){
        .seed = (uint32_t)(payload >> 8),
        .presents = payload & 1, .shops = payload >> 1 & 1, .drops = payload >> 2 & 1,
        .enemies = payload >> 3 & 1, .wild = payload >> 4 & 1, .redux = payload >> 5 & 1,
    };
    return true;
}

/* ---- Items ---- */

/* Items that a script looks for, takes or trades, in either game. They stay in
 * every place that has them and turn up nowhere else. The dialogue is the
 * source: tests/check_randomizer.py compares this list with it. */
static const uint8_t story_items[] = {
    1,             /* Franklin badge */
    6, 7, 36, 75,  /* in the lockers at Jeff's school, which look empty once he has one */
    90, 92, 93, 95, 97, 108, 127, 140, 166, 224, 225, 233, /* wanted in the monkey cave */
    104, 105, 139, /* Pak of bubble gum, Jar of Fly Honey, Yogurt dispenser */
    130,           /* Horn of life, traded in a shop */
    197, 202,      /* Exit mouse, Town map */
};

static bool story_item(const RandomizerTables *t, unsigned item) {
    if (!item || (item + 1) * ITEM_SIZE > t->items.size)
        return true;
    const unsigned type = t->items.data[item * ITEM_SIZE + ITEM_TYPE];
    return type == 0x3A || type == 0x3B || memchr(story_items, (int)item, sizeof(story_items)) != NULL;
}

/* What a thing is worth, for trading like for like. Things no shop has a price
 * for are the best gear in the game, broken things for Jeff, or odds and ends. */
static unsigned worth(const RandomizerTables *t, unsigned thing) {
    if (thing >= MONEY)
        return thing - MONEY;
    const uint8_t *item = t->items.data + thing * ITEM_SIZE;
    const unsigned cost = get16(item + ITEM_COST), type = item[ITEM_TYPE];
    return cost ? cost : type >= 0x10 && type < 0x20 ? 5000 : type == 8 || type == 0x34 ? 500 : 100;
}

static bool similar(unsigned a, unsigned b, unsigned floor, unsigned times, unsigned over) {
    a = a < floor ? floor : a;
    b = b < floor ? floor : b;
    return a * over <= b * times && b * over <= a * times;
}

/* ---- Trading places ---- */

/* One place something can be. `now` starts as `was`. */
typedef struct {
    uint8_t *at;
    unsigned was, now, where; /* where: the store, for shops */
} Slot;

typedef struct Shuffle Shuffle;
struct Shuffle {
    const RandomizerTables *tables;
    bool wild;
    Slot *slots;
    size_t count, room;
    bool (*fits)(const Shuffle *s, const Slot *slot, unsigned thing);
};

static void add_slot(Shuffle *s, uint8_t *at, unsigned thing, unsigned where) {
    if (s->count < s->room)
        s->slots[s->count++] = (Slot){at, thing, thing, where};
}

/* Start from the original game and trade two places at a time, only when both
 * trades fit. Any point along the way is a valid game, so this always ends in one. */
static void trade(Shuffle *s, Random random) {
    for (size_t n = s->count * 40; n; n--) {
        Slot *a = &s->slots[random_below(&random, s->count)];
        Slot *b = &s->slots[random_below(&random, s->count)];
        if (a->now != b->now && a->where != b->where && s->fits(s, a, b->now) && s->fits(s, b, a->now)) {
            const unsigned thing = a->now;
            a->now = b->now;
            b->now = thing;
        }
    }
}

static bool item_fits(const Shuffle *s, const Slot *slot, unsigned thing) {
    return s->wild || similar(worth(s->tables, slot->was), worth(s->tables, thing), 30, 4, 1);
}

static bool is_gear(const RandomizerTables *t, unsigned item) {
    const unsigned type = t->items.data[item * ITEM_SIZE + ITEM_TYPE];
    return type >= 0x10 && type < 0x20;
}

static bool stock_fits(const Shuffle *s, const Slot *slot, unsigned thing) {
    /* A fair weapon shop still sells things to wear and fight with */
    if (!s->wild && is_gear(s->tables, slot->was) != is_gear(s->tables, thing))
        return false;
    /* Never the same thing twice in one shop */
    for (size_t i = 0; i < s->count; i++)
        if (s->slots[i].where == slot->where && s->slots[i].now == thing)
            return false;
    return item_fits(s, slot, thing);
}

static void shuffle_presents(Shuffle *s, Random random) {
    const RandomizerTable *npcs = &s->tables->npcs;
    s->count = 0;
    s->fits = item_fits;
    for (size_t i = 0; (i + 1) * NPC_SIZE <= npcs->size; i++) {
        uint8_t *npc = npcs->data + i * NPC_SIZE;
        const unsigned gift = get16(npc + NPC_GIFT);
        if (npc[0] == NPC_IS_PRESENT && gift != MONEY && (gift > MONEY || !story_item(s->tables, gift)))
            add_slot(s, npc + NPC_GIFT, gift, (unsigned)i + 1);
    }
    trade(s, random);
    for (size_t i = 0; i < s->count; i++)
        put16(s->slots[i].at, s->slots[i].now);
}

static void shuffle_shops(Shuffle *s, Random random) {
    const RandomizerTable *stores = &s->tables->stores;
    s->count = 0;
    s->fits = stock_fits;
    for (size_t i = 0; i < stores->size; i++)
        /* Something without a price would be free */
        if (!story_item(s->tables, stores->data[i]) &&
            get16(s->tables->items.data + stores->data[i] * ITEM_SIZE + ITEM_COST))
            add_slot(s, stores->data + i, stores->data[i], (unsigned)(i / STORE_SIZE) + 1);
    trade(s, random);
    for (size_t i = 0; i < s->count; i++)
        *s->slots[i].at = (uint8_t)s->slots[i].now;
}

static void shuffle_drops(Shuffle *s, Random random) {
    const RandomizerTable *enemies = &s->tables->enemies;
    s->count = 0;
    s->fits = item_fits;
    for (size_t i = 0; (i + 1) * ENEMY_SIZE <= enemies->size; i++) {
        uint8_t *enemy = enemies->data + i * ENEMY_SIZE;
        if (!enemy[ENEMY_BOSS] && !story_item(s->tables, enemy[ENEMY_DROP]))
            add_slot(s, enemy + ENEMY_DROP, enemy[ENEMY_DROP], (unsigned)i + 1);
    }
    trade(s, random);
    for (size_t i = 0; i < s->count; i++)
        *s->slots[i].at = (uint8_t)s->slots[i].now;
}

/* ---- Wild enemies ---- */

/* What a group of enemies is like to meet */
typedef struct {
    unsigned hp;      /* of all of them */
    unsigned offense; /* of the strongest */
    unsigned tiles;   /* sprite memory they take on the map */
    unsigned run;     /* the ground they keep to, the same for all of them */
} GroupTraits;

/* False for a group that stays put: one with a boss in it, one whose enemies
 * keep to different ground, or one that isn't there. */
static bool group_traits(const RandomizerTables *t, unsigned group, GroupTraits *out) {
    *out = (GroupTraits){0};
    /* Redux scripts start groups 0 and 422 */
    if (!group || group == 422 || group >= FIRST_STORY_GROUP || (group + 1) * GROUP_SIZE > t->group_ptrs.size)
        return false;
    size_t at = get24(t->group_ptrs.data + group * GROUP_SIZE) - GROUPS_ROM_BASE;
    bool any = false;
    for (; at < t->groups.size && t->groups.data[at] != 0xFF; at += 3) {
        if (at + 3 > t->groups.size)
            return false;
        const unsigned count = t->groups.data[at], id = get16(t->groups.data + at + 1);
        if ((id + 1) * ENEMY_SIZE > t->enemies.size)
            return false;
        const uint8_t *enemy = t->enemies.data + id * ENEMY_SIZE;
        if (enemy[ENEMY_BOSS] || (any && enemy[ENEMY_RUN] != out->run))
            return false;
        any = true;
        out->run = enemy[ENEMY_RUN];
        out->hp += count * get16(enemy + ENEMY_HP);
        if (count && get16(enemy + ENEMY_OFFENSE) > out->offense)
            out->offense = get16(enemy + ENEMY_OFFENSE);
        const unsigned sprite = get16(enemy + ENEMY_SPRITE);
        if ((sprite + 1) * 4 > t->sprite_ptrs.size)
            return false;
        const size_t art = (uint16_t)(get16(t->sprite_ptrs.data + sprite * 4) - SPRITES_ROM_LOWORD);
        if (art + 2 > t->sprites.size)
            return false;
        out->tiles += count * t->sprites.data[art] * (t->sprites.data[art + 1] >> 4);
    }
    return any && at < t->groups.size;
}

static bool group_fits(const Shuffle *s, const Slot *slot, unsigned group) {
    GroupTraits was, now;
    if (!group_traits(s->tables, slot->was, &was) || !group_traits(s->tables, group, &now))
        return false;
    /* The map holds only so much art at once, and people need room too */
    if (now.run != was.run || now.tiles > was.tiles * 3 / 2 + 4)
        return false;
    /* Even when anything goes, the first enemies are ones a new player can beat */
    return s->wild ? similar(was.offense, now.offense, 8, 2, 1) && similar(was.hp, now.hp, 40, 3, 1)
                   : similar(was.offense, now.offense, 8, 5, 4) && similar(was.hp, now.hp, 40, 7, 4);
}

/* The list of groups a placement picks from: { chances(1), group(2) }, chances
 * adding up to 8 for each of its (up to) two lists. */
static void each_placed(const RandomizerTables *t, void (*visit)(void *arg, uint8_t *group), void *arg) {
    for (size_t i = 1; (i + 1) * 4 <= t->placement_ptrs.size; i++) {
        size_t at = get24(t->placement_ptrs.data + i * 4) - PLACEMENTS_ROM_BASE;
        if (at + 4 > t->placements.size)
            continue;
        const uint8_t *p = t->placements.data + at;
        const unsigned need = (p[2] ? 8 : 0) + (get16(p) && p[3] ? 8 : 0);
        at += 4;
        for (unsigned sum = 0; sum < need && at + 3 <= t->placements.size; at += 3) {
            sum += t->placements.data[at];
            visit(arg, t->placements.data + at + 1);
        }
    }
}

typedef struct {
    uint8_t seen[FIRST_STORY_GROUP];
    uint16_t becomes[FIRST_STORY_GROUP];
} GroupMap;

/* cppcheck-suppress constParameterCallback ; each_placed() calls it */
static void see_group(void *arg, uint8_t *group) {
    if (get16(group) < FIRST_STORY_GROUP)
        ((GroupMap *)arg)->seen[get16(group)] = 1;
}

static void change_group(void *arg, uint8_t *group) {
    if (get16(group) < FIRST_STORY_GROUP)
        put16(group, ((GroupMap *)arg)->becomes[get16(group)]);
}

/* A group moves everywhere it lived at once, so an area keeps a character of its own */
static bool shuffle_enemies(Shuffle *s, Random random) {
    const RandomizerTables *t = s->tables;
    GroupMap *map = calloc(1, sizeof(*map));
    uint8_t *flee = malloc(t->group_ptrs.size);
    if (!map || !flee) {
        free(map);
        free(flee);
        return false;
    }
    s->count = 0;
    s->fits = group_fits;
    each_placed(t, see_group, map);
    for (unsigned i = 0; i < FIRST_STORY_GROUP; i++) {
        GroupTraits traits;
        map->becomes[i] = (uint16_t)i;
        if (map->seen[i] && group_traits(t, i, &traits))
            add_slot(s, NULL, i, i + 1);
    }
    trade(s, random);
    memcpy(flee, t->group_ptrs.data, t->group_ptrs.size);
    for (size_t i = 0; i < s->count; i++) {
        const unsigned was = s->slots[i].was, now = s->slots[i].now;
        map->becomes[was] = (uint16_t)now;
        /* Enemies run once their area's boss is beaten. That belongs to the
         * area, so it goes to whoever lives there now. */
        memcpy(t->group_ptrs.data + now * GROUP_SIZE + GROUP_FLEE, flee + was * GROUP_SIZE + GROUP_FLEE, 3);
    }
    each_placed(t, change_group, map);
    free(map);
    free(flee);
    return true;
}

bool randomizer_shuffle(const RandomizerOptions *o, RandomizerTables *t) {
    Shuffle s = {.tables = t, .wild = o->wild};
    s.room = t->npcs.size / NPC_SIZE + t->stores.size + t->enemies.size / ENEMY_SIZE + FIRST_STORY_GROUP;
    s.slots = malloc(s.room * sizeof(*s.slots));
    if (!s.slots)
        return false;
    bool ok = true;
    if (o->presents)
        shuffle_presents(&s, random_stream(o->seed, 1));
    if (o->shops)
        shuffle_shops(&s, random_stream(o->seed, 2));
    if (o->drops)
        shuffle_drops(&s, random_stream(o->seed, 3));
    if (o->enemies)
        ok = shuffle_enemies(&s, random_stream(o->seed, 4));
    free(s.slots);
    return ok;
}
