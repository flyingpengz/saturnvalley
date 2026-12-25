#include "game/difficulty.h"

#include <string.h>

#include "data/assets.h"
#include "game/boss_rush.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/randomizer_internal.h"
#include "game/variant.h"

bool hard_mode;

/* ---- What the save remembers ----
 * 'N', which time through, the level it began at, and what was kept. */
#define PLUS_STORE (party_characters[TOTAL_PARTY_COUNT - 1].exp)
enum { PLUS_MARK = 'N', PLUS_FINISHED = 0x80, PLUS_MOST = 99 };

static bool plus_marked(uint32_t store) { return (store & 0xFF) == PLUS_MARK; }
static int plus_round(uint32_t store) { return plus_marked(store) ? (int)(store >> 8 & 0xFF) : 0; }

int new_game_plus(void) { return plus_round(PLUS_STORE); }

bool story_finished(void) {
    return event_flag_get(EVENT_FLAG_WIN_GIEGU) || (plus_marked(PLUS_STORE) && PLUS_STORE >> 24 & PLUS_FINISHED);
}

void story_finish(void) {
    PLUS_STORE = (plus_marked(PLUS_STORE) ? PLUS_STORE : PLUS_MARK) | (uint32_t)PLUS_FINISHED << 24;
    save_mark_finished(current_save_slot - 1, PLUS_STORE);
}

/* ---- Enemies ---- */

/* What enemies are like at levels 0, 10, 20 and so on, read off the original
 * table. New Game Plus moves an enemy up a level by the ratio between two of
 * them, so one that hits hard for its level still does. */
#define CURVE_POINTS 11
static const uint16_t curve_hp[CURVE_POINTS] = {15, 85, 170, 260, 380, 480, 570, 780, 960, 1150, 1300};
static const uint16_t curve_offense[CURVE_POINTS] = {3, 18, 32, 55, 80, 101, 132, 158, 180, 200, 220};
static const uint16_t curve_defense[CURVE_POINTS] = {4, 16, 32, 72, 95, 110, 148, 186, 210, 230, 250};
static const uint16_t curve_speed[CURVE_POINTS] = {4, 6, 12, 17, 20, 22, 26, 44, 50, 55, 60};
/* In tens */
static const uint16_t curve_exp[CURVE_POINTS] = {1, 14, 90, 350, 650, 1600, 2700, 5000, 6500, 8000, 9500};

static uint32_t curve(const uint16_t points[CURVE_POINTS], unsigned level) {
    const unsigned at = level / 10, part = level % 10;
    if (at >= CURVE_POINTS - 1)
        return points[CURVE_POINTS - 1] * 10u;
    return points[at] * (10u - part) + points[at + 1] * part;
}

static uint32_t climb(uint32_t value, const uint16_t points[CURVE_POINTS], unsigned from, unsigned to, uint32_t most) {
    const uint64_t out = (uint64_t)value * curve(points, to) / curve(points, from);
    return out < value ? value : out > most ? (value > most ? value : most) : (uint32_t)out;
}

static uint32_t percent(uint32_t value, unsigned part, uint32_t most) {
    const uint32_t out = (value * part + 99) / 100;
    return out < most ? out : value > most ? value : most;
}

/* Where an enemy ends up. Those at the start of the story climb the most: with
 * levels and gear, nearly to the party. Without the gear, the party is weak
 * at first and gets stronger by shopping again, so enemies start lower. */
static unsigned plus_level(unsigned level, uint32_t store) {
    const unsigned party = store >> 16 & 0xFF, kept = store >> 24 & (PLUS_LEVELS | PLUS_ITEMS);
    const unsigned rounds = (unsigned)plus_round(store) - 1;
    const unsigned low = party * (kept == (PLUS_LEVELS | PLUS_ITEMS) ? 80 : kept == PLUS_LEVELS ? 45 : 20) / 100;
    unsigned high = (party + 4 > 80 ? party + 4 : 80) + rounds * 3;
    high = high > 99 ? 99 : high;
    const unsigned to = level >= 75 ? high : low + (high - low) * level / 75;
    return to > level ? to : level;
}

/* The Spiteful Crow is one of the first enemies, but its data says level 27. When
 * nothing about an enemy fits its level, go by its HP. */
static unsigned real_level(const EnemyData *e) {
    unsigned level = e->level;
    if (e->hp * 40u < curve(curve_hp, level) && (e->offense & 0xFF) * 40u < curve(curve_offense, level))
        while (level > 1 && curve(curve_hp, level - 1) >= e->hp * 10u)
            level--;
    return level;
}

/* The last battle is a play with fixed numbers in it. */
static bool scripted(unsigned id) {
    return id == ENEMY_GIYGAS_1 || id == ENEMY_GIYGAS_6 || (id >= ENEMY_GIYGAS_2 && id <= ENEMY_GIYGAS_5);
}

EnemyData difficulty_enemy(const EnemyData *original, bool ally, bool hard, uint32_t plus) {
    EnemyData e = *original;
    /* Battles use the low byte of these two. A few enemies have more, which
     * makes them softer than their number says. Keep that. */
    uint32_t offense = e.offense & 0xFF, defense = e.defense & 0xFF;
    if (plus_round(plus) && e.level) {
        const unsigned from = real_level(&e), to = plus_level(from, plus);
        const uint32_t usual = curve(curve_offense, to) * 9 / 100, weak = offense * 20 < curve(curve_offense, from);
        offense = climb(offense, curve_offense, from, to, 240);
        /* The first enemies hit softly even for their level. Not any more. */
        if (!ally && !weak && offense < usual)
            offense = usual;
        defense = climb(defense, curve_defense, from, to, 210);
        if (!ally) {
            e.hp = (uint16_t)climb(e.hp, curve_hp, from, to, 9999);
            e.speed = (uint8_t)climb(e.speed, curve_speed, from, to, 100);
            e.exp = climb(e.exp, curve_exp, from, to, 500000);
            e.level = (uint8_t)to;
        }
    }
    if (hard && !ally) {
        e.hp = (uint16_t)percent(e.hp, 140, 9999);
        offense = percent(offense, 120, 255);
        defense = percent(defense, 115, 255);
        e.speed = (uint8_t)percent(e.speed, 115, 255);
        e.money = (uint16_t)((e.money + 1) / 2);
    }
    e.offense = (uint16_t)((e.offense & 0xFF00) | offense);
    e.defense = (uint16_t)((e.defense & 0xFF00) | defense);
    return e;
}

static bool fights_for_party(unsigned id) {
    if (id == ENEMY_BUZZ_BUZZ)
        return true;
    const size_t size = ASSET_SIZE(ASSET_DATA_NPC_AI_TABLE_BIN);
    const uint8_t *table = ASSET_DATA(ASSET_DATA_NPC_AI_TABLE_BIN);
    for (size_t i = 0; i + 1 < size; i += 2)
        if (table[i + 1] == id)
            return true;
    return false;
}

#define MOST_ENEMIES 256
static EnemyData changed[MOST_ENEMIES];

void difficulty_update(void) {
    static bool made, made_hard;
    static uint32_t made_plus;
    const EnemyData *original = (const EnemyData *)ASSET_DATA(ASSET_DATA_ENEMY_CONFIGURATION_TABLE_BIN);
    const uint32_t plus = new_game_plus() && !boss_rush_active ? PLUS_STORE & ~((uint32_t)PLUS_FINISHED << 24) : 0;
    /* A boss rush goes by its own rules, because its best times are only fair with the same enemies.
     * Otherwise a battle ends as it began. A save state from another game can still bring its own along. */
    const bool hard = boss_rush_active ? boss_rush_rules == BOSS_RUSH_HARD :
                      bt.battle_mode_flag && made && made_plus == plus ? made_hard : hard_mode;
    if (made && made_hard == hard && made_plus == plus)
        return;
    const size_t count = ASSET_SIZE(ASSET_DATA_ENEMY_CONFIGURATION_TABLE_BIN) / sizeof(EnemyData);
    made = true;
    made_hard = hard;
    made_plus = plus;
    if (!original || count > MOST_ENEMIES || (!hard && !plus)) {
        enemy_config_table = original;
        return;
    }
    for (size_t i = 0; i < count; i++)
        changed[i] = scripted((unsigned)i) ? original[i]
                                           : difficulty_enemy(&original[i], fights_for_party((unsigned)i), hard, plus);
    enemy_config_table = changed;
}

/* ---- Starting over ---- */

enum { STORAGE = sizeof(game_state.escargo_express_items), STORAGE_USED = STORAGE - 4 };

struct PlusParty {
    unsigned kept;
    uint32_t store;
    uint8_t names[PLAYER_CHAR_COUNT][CHARACTER_NAME_SIZE + 1];
    uint8_t food[FAVORITE_FOOD_SIZE + 1];
    uint8_t thing[sizeof(game_state.favourite_thing)], pet[sizeof(game_state.pet_name)];
    uint8_t text_speed, sound_setting, text_flavour;
    CharStruct characters[PLAYER_CHAR_COUNT];
    uint8_t gear[PLAYER_CHAR_COUNT][EQUIP_COUNT]; /* items, by where they are worn */
    uint8_t storage[STORAGE];
};

/* The story hands these out, or looks for them. */
static bool stays_behind(unsigned id) {
    const RandomizerTables tables = {
        .items = {(uint8_t *)(uintptr_t)ASSET_DATA(ASSET_DATA_ITEM_CONFIGURATION_TABLE_BIN),
                  ASSET_SIZE(ASSET_DATA_ITEM_CONFIGURATION_TABLE_BIN)}};
    if (story_item(&tables, id))
        return true;
    const uint8_t type = get_item_entry((uint16_t)id)->type;
    /* A teddy bear walks along, so it can't wait in storage. Of the odds and
     * ends, only the Brain Stone does something without the story. */
    return type == ITEM_TYPE_TEDDY_BEAR || (type == ITEM_TYPE_KEY_ITEM && id != ITEM_BRAIN_STONE);
}

const PlusParty *plus_pack(unsigned kept) {
    static PlusParty p;
    memset(&p, 0, sizeof(p));
    p.kept = kept;
    unsigned levels = 0, stored = 0;
    for (int c = 0; c < PLAYER_CHAR_COUNT; c++) {
        const CharStruct *from = &party_characters[c];
        character_name(c, p.names[c]);
        p.characters[c] = *from;
        levels += from->level;
        for (int e = 0; e < EQUIP_COUNT; e++) {
            const unsigned slot = from->equipment[e];
            if (slot >= 1 && slot <= ITEM_INVENTORY_SIZE && !stays_behind(from->items[slot - 1]))
                p.gear[c][e] = from->items[slot - 1];
        }
        for (unsigned slot = 1; slot <= ITEM_INVENTORY_SIZE; slot++)
            if (!memchr(from->equipment, (int)slot, EQUIP_COUNT) && !stays_behind(from->items[slot - 1]) &&
                stored < STORAGE_USED)
                p.storage[stored++] = from->items[slot - 1];
    }
    for (unsigned i = 0; i < STORAGE && stored < STORAGE_USED; i++)
        if (!stays_behind(game_state.escargo_express_items[i]))
            p.storage[stored++] = game_state.escargo_express_items[i];
    favorite_food(p.food);
    memcpy(p.thing, game_state.favourite_thing, sizeof(p.thing));
    memcpy(p.pet, game_state.pet_name, sizeof(p.pet));
    p.text_speed = game_state.text_speed;
    p.sound_setting = game_state.sound_setting;
    p.text_flavour = game_state.text_flavour;
    const int round = new_game_plus() + 1;
    p.store = PLUS_MARK | (uint32_t)(round > PLUS_MOST ? PLUS_MOST : round) << 8 |
              (uint32_t)(levels / PLAYER_CHAR_COUNT) << 16 | (uint32_t)kept << 24;
    return &p;
}

void plus_names(const PlusParty *p) {
    for (int c = 0; c < PLAYER_CHAR_COUNT; c++)
        set_character_name(c, p->names[c]);
    set_favorite_food(p->food);
    memcpy(game_state.pet_name, p->pet, sizeof(p->pet));
    game_state.text_speed = p->text_speed;
    game_state.sound_setting = p->sound_setting;
    game_state.text_flavour = p->text_flavour;
}

static void put_on(CharStruct *c, uint16_t character, const uint8_t gear[EQUIP_COUNT]) {
    uint8_t slots[EQUIP_COUNT] = {0};
    int free = 0;
    for (int e = 0; e < EQUIP_COUNT; e++) {
        while (free < ITEM_INVENTORY_SIZE && c->items[free])
            free++;
        if (gear[e] && free < ITEM_INVENTORY_SIZE) {
            c->items[free] = gear[e];
            slots[e] = (uint8_t)(free + 1);
        }
    }
    change_equipped_weapon(character, slots[EQUIP_WEAPON]);
    change_equipped_body(character, slots[EQUIP_BODY]);
    change_equipped_arms(character, slots[EQUIP_ARMS]);
    change_equipped_other(character, slots[EQUIP_OTHER]);
}

void plus_unpack(const PlusParty *p) {
    memcpy(game_state.favourite_thing, p->thing, sizeof(p->thing));
    PLUS_STORE = p->store; /* before the sums, which stop at 255 in New Game Plus */
    for (int c = 0; c < PLAYER_CHAR_COUNT; c++) {
        const uint16_t character = (uint16_t)(c + 1);
        CharStruct *to = &party_characters[c];
        if (p->kept & PLUS_LEVELS) {
            const CharStruct *from = &p->characters[c];
            to->level = from->level;
            to->exp = from->exp;
            to->max_hp = from->max_hp;
            to->max_pp = from->max_pp;
            memcpy(&to->base_offense, &from->base_offense, offsetof(CharStruct, items) - offsetof(CharStruct, base_offense));
            memcpy(&to->boosted_speed, &from->boosted_speed,
                   offsetof(CharStruct, unused_92) - offsetof(CharStruct, boosted_speed));
        }
        if (p->kept & PLUS_ITEMS)
            put_on(to, character, p->gear[c]);
        recalc_character_postmath_offense(character);
        recalc_character_postmath_defense(character);
        recalc_character_postmath_speed(character);
        recalc_character_postmath_guts(character);
        recalc_character_postmath_luck(character);
        recalc_character_postmath_vitality(character);
        recalc_character_postmath_iq(character);
        to->current_hp = to->current_hp_target = to->max_hp;
        to->current_pp = to->current_pp_target = to->max_pp;
    }
    if (p->kept & PLUS_ITEMS)
        memcpy(game_state.escargo_express_items, p->storage, sizeof(p->storage));
    difficulty_update();
}
