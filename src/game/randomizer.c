#include "game/randomizer_internal.h"

#include <stdlib.h>
#include <string.h>

enum {
    STORE_SIZE = 7, GROUP_FLEE = 4,
    GROWTH_CHARS = 4, GROWTH_STATS = 7,
    PSI_SIZE = 15, PSI_LEVELS = 6, PSI_CHARS = 3, PSI_TELEPORT = 17,
    BACKGROUND_SIZE = 4, SONG_SIZE = 4, SONG_TRACK = 2,
    SPRITE_HEADER = 9, WALKER_SIZE = SPRITE_HEADER + 16, HERO_SIZE = SPRITE_HEADER + 32,
};
#define SPRITES_ROM_LOWORD 0x1A7Fu

const char *randomizer_kind_name(RandomizerKind kind) {
    static const char *const names[RANDOM_KINDS] = {
        "Presents", "Shops", "Shop prices", "Enemy drops", "Starting items",
        "Wild enemies", "Enemy stats", "EXP and money",
        "Level-ups", "PSI levels", "Party looks", "Townspeople", "Enemy colors", "Backgrounds", "Music",
    };
    return names[kind];
}

/* ---- Random numbers and codes ---- */

/* splitmix64, so that every system agrees */
static uint64_t mix(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
}

/* A stream for each kind of shuffle, so turning one off leaves the others alone */
Random random_stream(uint32_t seed, unsigned kind) {
    return (Random){mix((uint64_t)seed << 8 | kind)};
}

size_t random_below(Random *r, size_t count) {
    r->state += 0x9E3779B97F4A7C15u;
    return (size_t)(((mix(r->state) >> 32) * (uint64_t)count) >> 32);
}

typedef struct { uint16_t low, high; } Limits;

/* A percentage, as often below 100 as above it */
static unsigned random_percent(Random *r, Limits limits) {
    return (unsigned)(random_below(r, 2) ? 100 + random_below(r, limits.high - 99u)
                                         : limits.low + random_below(r, 101u - limits.low));
}

/* No I, L, O or U: easy to read out and to copy by hand */
static const char digits[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

static unsigned check_bits(uint64_t payload) { return (unsigned)(mix(payload + 1) >> 60); }

/* 21 bits of seed, 2 for each style, 2 for the Ancient Cave, 2 of version, 1
 * for the game, and 4 to catch typing mistakes */
enum { STYLE_BITS = 2, STYLES_BITS = RANDOM_KINDS * STYLE_BITS, STYLES_AT = 5, SEED_AT = STYLES_AT + STYLES_BITS };
_Static_assert(SEED_AT + 21 + 4 == RANDOMIZER_LETTERS * 5, "a code is full");
_Static_assert(RANDOM_STYLES == 1 << STYLE_BITS, "every style fits");

void randomizer_code(const RandomizerOptions *o, char out[RANDOMIZER_CODE_SIZE]) {
    uint32_t styles = 0;
    for (int i = RANDOM_KINDS; i--;)
        styles = styles << STYLE_BITS | (o->style[i] & (RANDOM_STYLES - 1u));
    const uint64_t payload = (uint64_t)(o->seed % RANDOMIZER_SEEDS) << SEED_AT | (uint64_t)styles << STYLES_AT |
                             (unsigned)(o->cave & 3) << 3 | RANDOMIZER_VERSION << 1 | (unsigned)o->redux;
    const uint64_t bits = payload << 4 | check_bits(payload);
    char *to = out;
    for (int i = 0; i < RANDOMIZER_LETTERS; i++) {
        if (i && i % 4 == 0)
            *to++ = '-';
        *to++ = digits[bits >> (5 * (RANDOMIZER_LETTERS - 1 - i)) & 31];
    }
    *to = '\0';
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
        if (!digit || ++count > RANDOMIZER_LETTERS)
            return false;
        bits = bits << 5 | (uint64_t)(digit - digits);
    }
    const uint64_t payload = bits >> 4;
    if (count != RANDOMIZER_LETTERS || check_bits(payload) != (bits & 15) || (payload >> 1 & 3) != RANDOMIZER_VERSION)
        return false;
    RandomizerOptions read = {.seed = (uint32_t)(payload >> SEED_AT), .cave = payload >> 3 & 3, .redux = payload & 1};
    for (int i = 0; i < RANDOM_KINDS; i++)
        read.style[i] = payload >> (STYLES_AT + i * STYLE_BITS) & (RANDOM_STYLES - 1);
    *o = read;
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

bool story_item(const RandomizerTables *t, unsigned item) {
    if (!item || (item + 1) * ITEM_SIZE > t->items.size)
        return true;
    const unsigned type = t->items.data[item * ITEM_SIZE + ITEM_TYPE];
    return type == 0x3A || type == 0x3B || memchr(story_items, (int)item, sizeof(story_items)) != NULL;
}

/* What a thing is worth, for trading like for like. Things no shop has a price
 * for are the best gear in the game, broken things for Jeff, or odds and ends. */
unsigned worth(const RandomizerTables *t, unsigned thing) {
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
    bool stays;
} Slot;

typedef struct Shuffle Shuffle;
struct Shuffle {
    const RandomizerTables *tables;
    bool light, chaos;
    Slot *slots;
    size_t count, room;
    bool (*fits)(const Shuffle *s, const Slot *slot, unsigned thing);
};

static void add_slot(Shuffle *s, uint8_t *at, unsigned thing, unsigned where) {
    if (s->count < s->room)
        s->slots[s->count++] = (Slot){at, thing, thing, where, false};
}

/* Start from the original game and trade two places at a time, only when both
 * trades fit. Any point along the way is a valid game, so this always ends in one.
 * In a light shuffle two out of three places stay out of it. */
static void trade(Shuffle *s, Random random) {
    for (size_t i = 0; s->light && i < s->count; i++)
        s->slots[i].stays = random_below(&random, 3) != 0;
    for (size_t n = s->count * 40; n; n--) {
        Slot *a = &s->slots[random_below(&random, s->count)];
        Slot *b = &s->slots[random_below(&random, s->count)];
        if (a->stays || b->stays)
            continue;
        if (a->now != b->now && a->where != b->where && s->fits(s, a, b->now) && s->fits(s, b, a->now)) {
            const unsigned thing = a->now;
            a->now = b->now;
            b->now = thing;
        }
    }
}

static bool item_fits(const Shuffle *s, const Slot *slot, unsigned thing) {
    return s->chaos || similar(worth(s->tables, slot->was), worth(s->tables, thing), 30, 4, 1);
}

static bool is_gear(const RandomizerTables *t, unsigned item) {
    const unsigned type = t->items.data[item * ITEM_SIZE + ITEM_TYPE];
    return type >= 0x10 && type < 0x20;
}

static bool stock_fits(const Shuffle *s, const Slot *slot, unsigned thing) {
    /* A fair weapon shop still sells things to wear and fight with */
    if (!s->chaos && is_gear(s->tables, slot->was) != is_gear(s->tables, thing))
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

/* False for a group that stays put: one with a boss in it, one whose enemies
 * keep to different ground, or one that isn't there. */
bool group_traits(const RandomizerTables *t, unsigned group, GroupTraits *out) {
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
    /* Even in chaos, the first enemies are ones a new player can beat */
    return s->chaos ? similar(was.offense, now.offense, 8, 2, 1) && similar(was.hp, now.hp, 40, 3, 1)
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

/* ---- Enemies' numbers and colors ---- */

/* Many bosses are in the table twice. Both should be the same, so what is
 * decided for the first goes for the other too. */
static size_t first_twin(const RandomizerTables *t, size_t i) {
    const uint8_t *enemy = t->enemies.data + i * ENEMY_SIZE;
    for (size_t j = 0; j < i; j++) {
        const uint8_t *other = t->enemies.data + j * ENEMY_SIZE;
        if (!memcmp(other + ENEMY_NAME, enemy + ENEMY_NAME, ENEMY_ART - ENEMY_NAME) &&
            other[ENEMY_LEVEL] == enemy[ENEMY_LEVEL])
            return j;
    }
    return i;
}

/* Friends who fight along have no battle music, and the last battle is a story
 * of its own, told by scripts that know how it goes */
static bool plain_enemy(const uint8_t *enemy) {
    const unsigned music = enemy[ENEMY_MUSIC];
    return music && music != 72 && music != 73 && music != 105;
}

static void scale16(uint8_t *at, unsigned percent, unsigned cap) {
    const unsigned was = get16(at), now = (was * percent + 50) / 100, most = was > cap ? was : cap;
    if (was)
        put16(at, now < 1 ? 1 : now > most ? most : now);
}

static void change_strength(const RandomizerTables *t, unsigned style, Random random) {
    static const Limits limits[] = {[RANDOM_LIGHT] = {90, 110}, [RANDOM_FAIR] = {80, 125}, [RANDOM_CHAOS] = {50, 200}};
    for (size_t i = 0; (i + 1) * ENEMY_SIZE <= t->enemies.size; i++) {
        uint8_t *enemy = t->enemies.data + i * ENEMY_SIZE;
        if (!plain_enemy(enemy))
            continue;
        Random r = {mix(random.state + first_twin(t, i))};
        /* The first enemies stay ones a new player can beat */
        Limits within = limits[style];
        if (get16(enemy + ENEMY_OFFENSE) <= 20 && within.high > 125)
            within.high = 125;
        scale16(enemy + ENEMY_HP, random_percent(&r, within), 9999);
        scale16(enemy + ENEMY_OFFENSE, random_percent(&r, within), 255);
        scale16(enemy + ENEMY_DEFENSE, random_percent(&r, within), 255);
        const unsigned speed = enemy[ENEMY_SPEED] * random_percent(&r, within) / 100;
        enemy[ENEMY_SPEED] = (uint8_t)(speed > 255 ? 255 : speed);
    }
}

static void change_rewards(const RandomizerTables *t, unsigned style, Random random) {
    static const Limits limits[] = {[RANDOM_LIGHT] = {85, 120}, [RANDOM_FAIR] = {70, 140}, [RANDOM_CHAOS] = {33, 300}};
    for (size_t i = 0; (i + 1) * ENEMY_SIZE <= t->enemies.size; i++) {
        uint8_t *enemy = t->enemies.data + i * ENEMY_SIZE;
        if (!plain_enemy(enemy))
            continue;
        Random r = {mix(random.state + first_twin(t, i))};
        const uint32_t was = get32(enemy + ENEMY_EXP);
        uint32_t exp = (uint32_t)(((uint64_t)was * random_percent(&r, limits[style]) + 50) / 100);
        if (was && !exp)
            exp = 1;
        put16(enemy + ENEMY_EXP, exp & 0xFFFF);
        put16(enemy + ENEMY_EXP + 2, exp >> 16);
        scale16(enemy + ENEMY_MONEY, random_percent(&r, limits[style]), 9999);
    }
}

static bool anything_fits(const Shuffle *s, const Slot *slot, unsigned thing) {
    (void)s;
    (void)slot;
    (void)thing;
    return true;
}

/* Palettes trade places, those of bosses only in chaos */
static void shuffle_colors(Shuffle *s, Random random) {
    const RandomizerTables *t = s->tables;
    const size_t count = t->enemies.size / ENEMY_SIZE;
    s->count = 0;
    s->fits = anything_fits;
    for (size_t i = 0; i < count; i++) {
        uint8_t *enemy = t->enemies.data + i * ENEMY_SIZE;
        if (plain_enemy(enemy) && get16(enemy + ENEMY_ART) && (s->chaos || !enemy[ENEMY_BOSS]) && first_twin(t, i) == i)
            add_slot(s, enemy + ENEMY_PALETTE, enemy[ENEMY_PALETTE], (unsigned)i + 1);
    }
    trade(s, random);
    for (size_t i = 0; i < s->count; i++)
        *s->slots[i].at = (uint8_t)s->slots[i].now;
    for (size_t i = 0; i < count; i++) {
        uint8_t *enemy = t->enemies.data + i * ENEMY_SIZE;
        if (plain_enemy(enemy) && (s->chaos || !enemy[ENEMY_BOSS]))
            enemy[ENEMY_PALETTE] = t->enemies.data[first_twin(t, i) * ENEMY_SIZE + ENEMY_PALETTE];
    }
}

/* ---- Prices, and what everyone starts with ---- */

static void change_prices(const RandomizerTables *t, unsigned style, Random random) {
    static const Limits limits[] = {[RANDOM_LIGHT] = {85, 120}, [RANDOM_FAIR] = {70, 140}, [RANDOM_CHAOS] = {33, 300}};
    for (unsigned i = 1; (i + 1) * ITEM_SIZE <= t->items.size; i++) {
        uint8_t *cost = t->items.data + i * ITEM_SIZE + ITEM_COST;
        const unsigned percent = random_percent(&random, limits[style]);
        if (!get16(cost) || story_item(t, i))
            continue;
        unsigned now = (get16(cost) * percent + 50) / 100;
        now = now >= 100 ? (now + 5) / 10 * 10 : now;
        put16(cost, now < 2 ? 2 : now > 9999 ? 9999 : now);
    }
}

/* Three things in Ness's pack that a shop or a present has, or one in a light
 * shuffle, and some money */
static void change_start(const RandomizerTables *t, unsigned style, Random random) {
    const bool chaos = style == RANDOM_CHAOS;
    const int gifts = style == RANDOM_LIGHT ? 1 : 3;
    uint8_t *ness = t->start.data;
    uint8_t choices[256];
    size_t count = 0;
    if (t->start.size < START_SIZE)
        return;
    for (unsigned i = 1; i < 256; i++) {
        if (story_item(t, i) || (!chaos && worth(t, i) > 300))
            continue;
        bool found = memchr(t->stores.data, (int)i, t->stores.size) != NULL;
        for (size_t n = 0; !found && (n + 1) * NPC_SIZE <= t->npcs.size; n++)
            found = t->npcs.data[n * NPC_SIZE] == NPC_IS_PRESENT && get16(t->npcs.data + n * NPC_SIZE + NPC_GIFT) == i;
        if (found)
            choices[count++] = (uint8_t)i;
    }
    put16(ness + START_MONEY, (unsigned)(chaos ? random_below(&random, 1000) : 20 + random_below(&random, style == RANDOM_LIGHT ? 81 : 181)));
    for (int at = START_ITEMS, given = 0; at < START_SIZE && given < gifts && count; at++) {
        if (ness[at])
            continue;
        const size_t pick = random_below(&random, count);
        ness[at] = choices[pick];
        choices[pick] = choices[--count];
        given++;
    }
}

/* ---- What the four learn ---- */

/* How fast each of the seven stats grows. Chaos trades them within a person,
 * so that Jeff may be the strong one and still end up as good as he was. */
static void change_growth(const RandomizerTables *t, unsigned style, Random random) {
    static const Limits limits[] = {[RANDOM_LIGHT] = {88, 115}, [RANDOM_FAIR] = {75, 135}, [RANDOM_CHAOS] = {100, 100}};
    const bool chaos = style == RANDOM_CHAOS;
    if (t->growth.size < GROWTH_CHARS * GROWTH_STATS)
        return;
    unsigned cap = 0;
    for (int i = 0; i < GROWTH_CHARS * GROWTH_STATS; i++)
        cap = t->growth.data[i] > cap ? t->growth.data[i] : cap;
    for (int who = 0; who < GROWTH_CHARS; who++) {
        uint8_t *stats = t->growth.data + who * GROWTH_STATS;
        for (int i = GROWTH_STATS - 1; i >= 0; i--) {
            if (chaos) {
                const size_t j = random_below(&random, (size_t)i + 1);
                const uint8_t was = stats[i];
                stats[i] = stats[j];
                stats[j] = was;
            } else {
                const unsigned now = (stats[i] * random_percent(&random, limits[style]) + 50) / 100;
                stats[i] = (uint8_t)(now < 2 ? 2 : now > cap ? cap : now);
            }
        }
    }
}

/* Levels trade places, so everyone still learns all their own PSI. When fair,
 * alpha still comes before beta. */
static bool level_fits(const Shuffle *s, const Slot *slot, unsigned level) {
    if (s->chaos)
        return true;
    if (!similar(slot->was, level, 10, 2, 1))
        return false;
    const uint8_t *table = s->tables->psi.data;
    for (size_t i = 0; i < s->count; i++) {
        const Slot *other = &s->slots[i];
        if (table[other->where * PSI_SIZE] == table[slot->where * PSI_SIZE] &&
            ((other->was < slot->was && other->now >= level) || (other->was > slot->was && other->now <= level)))
            return false;
    }
    return true;
}

static void shuffle_psi(Shuffle *s, Random random) {
    const RandomizerTable *psi = &s->tables->psi;
    s->fits = level_fits;
    for (int who = 0; who < PSI_CHARS; who++) {
        s->count = 0;
        for (size_t i = 0; (i + 1) * PSI_SIZE <= psi->size; i++) {
            uint8_t *ability = psi->data + i * PSI_SIZE;
            if (ability[0] && ability[0] != PSI_TELEPORT && ability[PSI_LEVELS + who])
                add_slot(s, ability + PSI_LEVELS + who, ability[PSI_LEVELS + who], (unsigned)i);
        }
        random.state = mix(random.state + 1);
        trade(s, random);
        for (size_t i = 0; i < s->count; i++)
            *s->slots[i].at = (uint8_t)s->slots[i].now;
    }
}

/* ---- Looks ---- */

/* Every number that shows one of the four walking about or climbing. The ones
 * from 466 on are in Redux only: running, and Ness in his pajamas. */
enum { HEROES = 4 };
static const uint16_t walking[HEROES][6] = {{1, 6, 437, 466, 470, 471}, {2, 467}, {3, 468}, {4, 469}};
static const uint16_t climbing[HEROES][2] = {{17, 21}, {18, 22}, {19, 23}, {20, 24}};
/* Sprites of the party, their vehicles and their friends in odd poses */
static const uint16_t party_sprites[][2] = {
    {0, 32}, {34, 43}, {46, 47}, {49, 51}, {335, 343}, {345, 345}, {359, 359}, {362, 362}, {370, 370},
    {378, 380}, {383, 383}, {393, 395}, {399, 399}, {435, 435}, {437, 437}, {453, 454}, {457, 457},
    {464, 0xFFFF},
};

static size_t sprite_offset(const RandomizerTables *t, size_t sprite) {
    return (uint16_t)(get16(t->sprite_ptrs.data + sprite * 4) - SPRITES_ROM_LOWORD);
}

/* Somebody with two pictures for each of the four directions, who takes as much
 * room as anybody else. Trading such people needs no change to any script. */
static bool walker(const RandomizerTables *t, size_t sprite) {
    for (size_t i = 0; i < sizeof(party_sprites) / sizeof(*party_sprites); i++)
        if (sprite >= party_sprites[i][0] && sprite <= party_sprites[i][1])
            return false;
    static const uint8_t person[] = {3, 2 << 4, 5};
    static const uint8_t box[] = {8, 8, 8, 8};
    if ((sprite + 1) * 4 > t->sprite_ptrs.size)
        return false;
    const size_t at = sprite_offset(t, sprite);
    if (at + WALKER_SIZE > t->sprites.size)
        return false;
    const uint8_t *group = t->sprites.data + at;
    if (memcmp(group, person, sizeof(person)) || memcmp(group + 4, box, sizeof(box)))
        return false;
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < i; j++)
            if (get16(group + SPRITE_HEADER + i * 2) == get16(group + SPRITE_HEADER + j * 2))
                return false;
    return true;
}

static bool enemy_sprite(const RandomizerTables *t, size_t sprite) {
    for (size_t i = 0; (i + 1) * ENEMY_SIZE <= t->enemies.size; i++)
        if (get16(t->enemies.data + i * ENEMY_SIZE + ENEMY_SPRITE) == sprite)
            return true;
    return false;
}

/* All the people there are to trade. Enemies on the map join in chaos. */
static void find_walkers(Shuffle *s) {
    s->count = 0;
    s->fits = anything_fits;
    for (size_t i = 0; (i + 1) * 4 <= s->tables->sprite_ptrs.size; i++)
        if (walker(s->tables, i) && (s->chaos || !enemy_sprite(s->tables, i)))
            add_slot(s, s->tables->sprite_ptrs.data + i * 4, get16(s->tables->sprite_ptrs.data + i * 4), (unsigned)i + 1);
}

static void shuffle_people(Shuffle *s, Random random) {
    find_walkers(s);
    trade(s, random);
    for (size_t i = 0; i < s->count; i++)
        put16(s->slots[i].at, s->slots[i].now);
}

/* A sprite group for one of the four, from the pictures of somebody else, who
 * has none for walking diagonally or for climbing */
static unsigned add_hero(RandomizerTables *t, unsigned person, bool climbs) {
    const uint8_t *from = t->sprites.data + (uint16_t)(person - SPRITES_ROM_LOWORD);
    uint8_t *to = t->sprites.data + t->sprites.size;
    enum { UP, RIGHT, DOWN, LEFT };
    static const uint8_t faces[] = {UP, RIGHT, DOWN, LEFT, RIGHT, RIGHT, LEFT, LEFT};
    memcpy(to, from, SPRITE_HEADER);
    for (size_t i = 0; i < sizeof(faces); i++)
        memcpy(to + SPRITE_HEADER + i * 4, from + SPRITE_HEADER + (climbs ? UP : faces[i]) * 4, 4);
    const unsigned pointer = (unsigned)(t->sprites.size + SPRITES_ROM_LOWORD);
    t->sprites.size += HERO_SIZE;
    return pointer;
}

static void point_hero(const RandomizerTables *t, const uint16_t *ids, size_t count, unsigned pointer) {
    for (size_t i = 0; i < count; i++)
        if (ids[i] && (ids[i] + 1u) * 4 <= t->sprite_ptrs.size)
            put16(t->sprite_ptrs.data + ids[i] * 4, pointer);
}

/* Four different people, who share a palette: there is room for only one more
 * where Redux shows the party in battle */
static void change_party(Shuffle *s, RandomizerTables *t, Random random) {
    unsigned chosen[HEROES];
    size_t count = 0;
    _Static_assert(HEROES * 2 * HERO_SIZE <= RANDOMIZER_SPRITE_ROOM, "room for the new groups");
    find_walkers(s);
    for (int tries = 0; count < HEROES && tries < 100 && s->count; tries++) {
        const uint8_t palette = t->sprites.data[(uint16_t)(s->slots[random_below(&random, s->count)].was -
                                                          SPRITES_ROM_LOWORD) + 3];
        size_t same = 0;
        for (size_t i = 0; i < s->count; i++)
            if (t->sprites.data[(uint16_t)(s->slots[i].was - SPRITES_ROM_LOWORD) + 3] == palette)
                s->slots[i].now = 1, same++;
            else
                s->slots[i].now = 0;
        count = 0;
        while (count < HEROES && same) {
            size_t pick = random_below(&random, same--), i = 0;
            while (!s->slots[i].now || pick--)
                i++;
            s->slots[i].now = 0;
            bool taken = false;
            for (size_t n = 0; n < count; n++)
                taken = taken || chosen[n] == s->slots[i].was;
            if (!taken)
                chosen[count++] = s->slots[i].was;
        }
    }
    if (count < HEROES)
        return;
    /* A light shuffle changes two of them */
    const size_t first = random_below(&random, HEROES), second = (first + 1 + random_below(&random, HEROES - 1)) % HEROES;
    for (size_t who = 0; who < HEROES; who++) {
        if (s->light && who != first && who != second)
            continue;
        point_hero(t, walking[who], sizeof(walking[who]) / sizeof(**walking), add_hero(t, chosen[who], false));
        point_hero(t, climbing[who], sizeof(climbing[who]) / sizeof(**climbing), add_hero(t, chosen[who], true));
    }
}

/* ---- Backgrounds and music ---- */

/* Battles nobody should tamper with: empty ones and the last one */
static bool plain_battle(const RandomizerTables *t, size_t group, bool bosses) {
    if ((group + 1) * GROUP_SIZE > t->group_ptrs.size)
        return false;
    size_t at = get24(t->group_ptrs.data + group * GROUP_SIZE) - GROUPS_ROM_BASE;
    bool any = false;
    for (; at + 3 <= t->groups.size && t->groups.data[at] != 0xFF; at += 3) {
        const unsigned id = get16(t->groups.data + at + 1);
        if ((id + 1) * ENEMY_SIZE > t->enemies.size)
            return false;
        const uint8_t *enemy = t->enemies.data + id * ENEMY_SIZE;
        if (!plain_enemy(enemy) || (enemy[ENEMY_BOSS] && !bosses))
            return false;
        any = true;
    }
    return any;
}

static void shuffle_backgrounds(Shuffle *s, Random random) {
    const RandomizerTable *pictures = &s->tables->backgrounds;
    s->count = 0;
    s->fits = anything_fits;
    for (size_t i = 1; (i + 1) * BACKGROUND_SIZE <= pictures->size; i++) {
        uint8_t *at = pictures->data + i * BACKGROUND_SIZE;
        if (get32(at) && plain_battle(s->tables, i, s->chaos))
            add_slot(s, at, get32(at), (unsigned)i);
    }
    trade(s, random);
    for (size_t i = 0; i < s->count; i++) {
        put16(s->slots[i].at, s->slots[i].now & 0xFFFF);
        put16(s->slots[i].at + 2, s->slots[i].now >> 16);
    }
}

/* Songs of places and of battles, all of them ones that go on for ever. The
 * sanctuaries and everything a scene plays keep theirs. */
static const uint8_t place_songs[] = {
    16, 17, 18, 19, 20, 21, 22, 23, 25, 26, 28, 29, 40, 41, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57,
    59, 61, 62, 63, 64, 65, 67, 68, 106, 108, 117, 120, 125, 129, 131, 136, 159,
};
static const uint8_t battle_songs[] = {96, 97, 98, 99, 100, 101, 102, 103, 104, 141, 148};

static bool song_fits(const Shuffle *s, const Slot *slot, unsigned song) {
    return s->chaos || !memchr(battle_songs, (int)slot->was, sizeof(battle_songs)) ==
                       !memchr(battle_songs, (int)song, sizeof(battle_songs));
}

/* A song changes everywhere it plays, so a town keeps a song of its own */
static void shuffle_music(Shuffle *s, Random random) {
    const RandomizerTables *t = s->tables;
    uint8_t becomes[256];
    s->count = 0;
    s->fits = song_fits;
    for (unsigned i = 0; i < sizeof(place_songs); i++)
        add_slot(s, NULL, place_songs[i], i + 1);
    for (unsigned i = 0; i < sizeof(battle_songs); i++)
        add_slot(s, NULL, battle_songs[i], (unsigned)sizeof(place_songs) + i + 1);
    trade(s, random);
    for (int i = 0; i < 256; i++)
        becomes[i] = (uint8_t)i;
    for (size_t i = 0; i < s->count; i++)
        becomes[s->slots[i].was] = (uint8_t)s->slots[i].now;
    for (size_t at = 0; at + SONG_SIZE <= t->music.size; at += SONG_SIZE)
        t->music.data[at + SONG_TRACK] = becomes[t->music.data[at + SONG_TRACK]];
    for (size_t i = 0; (i + 1) * ENEMY_SIZE <= t->enemies.size; i++) {
        uint8_t *enemy = t->enemies.data + i * ENEMY_SIZE;
        if (plain_enemy(enemy))
            enemy[ENEMY_MUSIC] = becomes[enemy[ENEMY_MUSIC]];
    }
}

/* The order matters where one kind looks at what another changes: trades by
 * worth and strength come before prices and strength do, looks of the party
 * before those of the people they are made from. */
bool randomizer_shuffle(const RandomizerOptions *o, RandomizerTables *t) {
    Shuffle s = {.tables = t};
    s.room = t->npcs.size / NPC_SIZE + t->stores.size + t->enemies.size / ENEMY_SIZE + t->sprite_ptrs.size / 4 +
             t->backgrounds.size / BACKGROUND_SIZE + FIRST_STORY_GROUP;
    s.slots = malloc(s.room * sizeof(*s.slots));
    if (!s.slots)
        return false;
    bool ok = true;
    static const uint8_t order[] = {
        RANDOM_START, RANDOM_PRESENTS, RANDOM_SHOPS, RANDOM_DROPS, RANDOM_PRICES,
        RANDOM_ENEMIES, RANDOM_STRENGTH, RANDOM_REWARDS, RANDOM_COLORS,
        RANDOM_GROWTH, RANDOM_PSI, RANDOM_PARTY, RANDOM_PEOPLE, RANDOM_BACKGROUNDS, RANDOM_MUSIC,
    };
    _Static_assert(sizeof(order) == RANDOM_KINDS, "every kind has its turn");
    for (size_t i = 0; i < sizeof(order) && ok; i++) {
        const unsigned kind = order[i];
        if (o->style[kind] == RANDOM_OFF)
            continue;
        s.light = o->style[kind] == RANDOM_LIGHT;
        s.chaos = o->style[kind] == RANDOM_CHAOS;
        const Random random = random_stream(o->seed, kind + 1);
        switch (kind) {
        case RANDOM_PRESENTS: shuffle_presents(&s, random); break;
        case RANDOM_SHOPS: shuffle_shops(&s, random); break;
        case RANDOM_PRICES: change_prices(t, o->style[kind], random); break;
        case RANDOM_DROPS: shuffle_drops(&s, random); break;
        case RANDOM_START: change_start(t, o->style[kind], random); break;
        case RANDOM_ENEMIES: ok = shuffle_enemies(&s, random); break;
        case RANDOM_STRENGTH: change_strength(t, o->style[kind], random); break;
        case RANDOM_REWARDS: change_rewards(t, o->style[kind], random); break;
        case RANDOM_GROWTH: change_growth(t, o->style[kind], random); break;
        case RANDOM_PSI: shuffle_psi(&s, random); break;
        case RANDOM_PARTY: change_party(&s, t, random); break;
        case RANDOM_PEOPLE: shuffle_people(&s, random); break;
        case RANDOM_COLORS: shuffle_colors(&s, random); break;
        case RANDOM_BACKGROUNDS: shuffle_backgrounds(&s, random); break;
        case RANDOM_MUSIC: shuffle_music(&s, random); break;
        }
    }
    free(s.slots);
    return ok;
}
