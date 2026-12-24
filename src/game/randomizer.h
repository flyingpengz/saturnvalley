/*
 * Randomizer: shuffles what presents hold, what shops sell, which wild enemies
 * live where, what everyone looks like and more. Each kind of thing has a style
 * of its own: off, light, fair or chaos. Nearly everything only trades places inside
 * the game's own tables, so what was in the game still is, somewhere. Numbers
 * such as prices are multiplied, within limits.
 *
 * Whatever the story asks for never moves, so every shuffle can be finished:
 * see story_item() and the group checks in randomizer.c.
 *
 * A code holds the seed and every option. The same code always gives the same
 * shuffle, so changing anything in shuffle order, limits or random numbers
 * needs a new RANDOMIZER_VERSION.
 */
#ifndef GAME_RANDOMIZER_H
#define GAME_RANDOMIZER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RANDOMIZER_VERSION 1u    /* 0 to 3 */
#define RANDOMIZER_SEEDS (1u << 21)
#define RANDOMIZER_LETTERS 12
#define RANDOMIZER_CODE_SIZE 15  /* "K3F7-Q9TB-20VX" and its terminator */

/* What can be shuffled. A code has no room for more. */
typedef enum {
    RANDOM_PRESENTS, RANDOM_SHOPS, RANDOM_PRICES, RANDOM_DROPS, RANDOM_START,
    RANDOM_ENEMIES, RANDOM_STRENGTH, RANDOM_REWARDS,
    RANDOM_GROWTH, RANDOM_PSI, RANDOM_PARTY, RANDOM_PEOPLE, RANDOM_COLORS, RANDOM_BACKGROUNDS, RANDOM_MUSIC,
    RANDOM_KINDS
} RandomizerKind;
enum { RANDOM_OFF, RANDOM_LIGHT, RANDOM_FAIR, RANDOM_CHAOS, RANDOM_STYLES };
enum { CAVE_NONE, CAVE_SHORT, CAVE_MEDIUM, CAVE_LONG, CAVE_LENGTHS };

typedef struct {
    uint32_t seed;               /* below RANDOMIZER_SEEDS */
    uint8_t style[RANDOM_KINDS]; /* off, light, fair or chaos */
    uint8_t cave;                /* the Ancient Cave: none, short, medium or long */
    bool redux;                  /* the game the code is for */
} RandomizerOptions;

/* "Wild enemies" */
const char *randomizer_kind_name(RandomizerKind kind);

void randomizer_code(const RandomizerOptions *options, char out[RANDOMIZER_CODE_SIZE]);
/* Takes small letters, O for 0, I and L for 1, and a missing dash. False for a
 * mistyped code or one from another version. */
bool randomizer_parse(const char *code, RandomizerOptions *options);

typedef struct {
    uint8_t *data;
    size_t size;
} RandomizerTable;

/* The tables from the player's pack. Those marked with a star are changed. */
typedef struct {
    RandomizerTable items;          /* item_configuration_table * */
    RandomizerTable npcs;           /* npc_config_table * */
    RandomizerTable stores;         /* store_table * */
    RandomizerTable enemies;        /* enemy_configuration_table * */
    RandomizerTable group_ptrs;     /* btl_entry_ptr_table * */
    RandomizerTable groups;         /* enemy_battle_groups_table */
    RandomizerTable placement_ptrs; /* enemy_placement_groups_ptr_table */
    RandomizerTable placements;     /* enemy_placement_groups * */
    RandomizerTable sprite_ptrs;    /* sprite_grouping_ptr_table * */
    RandomizerTable sprites;        /* sprite_grouping_data * */
    RandomizerTable start;          /* initial_stats * */
    RandomizerTable growth;         /* stats_growth_vars * */
    RandomizerTable psi;            /* psi_ability_table * */
    RandomizerTable backgrounds;    /* btl_entry_bg_table * */
    RandomizerTable music;          /* overworld_event_music_table * */
} RandomizerTables;

/* The sprites grow: their table needs this many spare bytes after its size */
#define RANDOMIZER_SPRITE_ROOM 512

/* False, with nothing useful in the tables, if there is no memory for it */
bool randomizer_shuffle(const RandomizerOptions *options, RandomizerTables *tables);

#ifdef __cplusplus
}
#endif

#endif /* GAME_RANDOMIZER_H */
