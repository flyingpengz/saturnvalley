#ifndef GAME_CHEATS_H
#define GAME_CHEATS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Cheats (F1 > Cheats). Every one is off by default and the game is unchanged
 * without it. The desktop port sets them from its settings registry
 * (port/unix/platform/sdl2_settings.c). They work the same in both games. */

extern bool cheat_infinite_hp;   /* the party's HP stays full and nobody collapses */
extern bool cheat_infinite_pp;   /* the party's PP stays full */
extern bool cheat_walk_walls;    /* walls and people don't stop the leader */
extern bool cheat_no_enemies;    /* no enemies appear, and those on the map do nothing */
extern bool cheat_win_on_touch;  /* wild enemies lose at once, but not bosses */
extern bool cheat_always_drop;   /* the enemy picked to drop its item always does */
extern int cheat_exp_multiplier; /* EXP from battles: 1, 2, 4 or 8 times */

/* Money, an item, a level or healing was handed out since the program started */
extern bool cheat_used;

/* A game is loaded and running (not the title, file select or a boot). */
bool game_in_play(void);

/* Once per frame: refill HP and PP. */
void cheats_frame(void);

/* Put money in the wallet (its usual limit applies). Only in play. */
void cheats_add_money(uint32_t amount);
uint32_t cheats_money(void);

/* The item list. Names are plain ASCII and come from the running game. */
typedef enum {
    ITEMS_WEAPONS, ITEMS_ARMOR, ITEMS_FOOD, ITEMS_DRINKS, ITEMS_HEALING, ITEMS_BATTLE, ITEMS_KEY, ITEMS_OTHER,
    ITEMS_GROUP_COUNT
} CheatItemGroup;

/* Item `id` (1 to 253). False: no such item. */
bool cheats_item(int id, char *name, size_t size, CheatItemGroup *group);

/* The Nth playable party member (1 Ness to 4 Poo), or 0. */
int cheats_member(int index);
void cheats_member_name(int member, char *name, size_t size);
int cheats_free_slots(int member);

/* Items are handed out while the party can walk: no battle, menu or scene. */
bool cheats_can_give(void);
/* False: that bag is full, or now is not the time. */
bool cheats_give_item(int member, int id);

/* Fill the party's HP and PP, cure everything and wake everyone up. Like
 * items, only while the party can walk. */
bool cheats_heal_party(void);

/* Give a member this level (1 to 99), with the stats, PSI and EXP that go
 * with it, and full HP and PP. Only while the party can walk. */
int cheats_level(int member);
bool cheats_set_level(int member, int level);

/* Clear the wall bits, and the water and heat of an area that isn't loaded. */
uint16_t cheats_surface(uint16_t flags);

#endif
