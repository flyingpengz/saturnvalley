/*
 * Randomizer: shuffles what presents hold, what shops sell, what enemies drop
 * and which wild enemies live where. It only trades places inside the game's
 * own tables, so everything that was in the game still is, somewhere.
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

#define RANDOMIZER_VERSION 0u    /* 0 to 3 */
#define RANDOMIZER_SEEDS (1u << 28)
#define RANDOMIZER_CODE_SIZE 10  /* "K3F7-Q9TB" and its terminator */

typedef struct {
    uint32_t seed; /* below RANDOMIZER_SEEDS */
    bool presents, shops, drops, enemies;
    bool wild;     /* anything goes, instead of things of similar worth */
    bool redux;    /* the game the code is for */
} RandomizerOptions;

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
    RandomizerTable items;          /* item_configuration_table */
    RandomizerTable npcs;           /* npc_config_table * */
    RandomizerTable stores;         /* store_table * */
    RandomizerTable enemies;        /* enemy_configuration_table * */
    RandomizerTable group_ptrs;     /* btl_entry_ptr_table * */
    RandomizerTable groups;         /* enemy_battle_groups_table */
    RandomizerTable placement_ptrs; /* enemy_placement_groups_ptr_table */
    RandomizerTable placements;     /* enemy_placement_groups * */
    RandomizerTable sprite_ptrs;    /* sprite_grouping_ptr_table */
    RandomizerTable sprites;        /* sprite_grouping_data */
} RandomizerTables;

/* False, with nothing useful in the tables, if there is no memory for it */
bool randomizer_shuffle(const RandomizerOptions *options, RandomizerTables *tables);

#ifdef __cplusplus
}
#endif

#endif /* GAME_RANDOMIZER_H */
