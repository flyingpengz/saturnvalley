/*
 * The Ancient Cave: a way to play the randomizer without the story. Every door
 * in the game opens somewhere new, and together they make one dungeon of three,
 * six or nine floors. The way on from a floor opens once its boss is beaten,
 * and Giygas waits at the end of the last one.
 *
 * Nothing here lists the game's doors: the rooms are found by walking the map
 * in the player's own pack. ancient_cave_build() changes the tables before the
 * game reads them; the rest is what the engine asks while it runs.
 */
#ifndef GAME_ANCIENT_CAVE_H
#define GAME_ANCIENT_CAVE_H

#include "game/randomizer.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CAVE_MAX_FLOORS 9
#define CAVE_BLOCK_TABLES 10

/* The map from the player's pack. Those marked with a star are changed. */
typedef struct {
    RandomizerTable blocks[CAVE_BLOCK_TABLES]; /* maps/tiles/chunk_01 to chunk_10 */
    RandomizerTable sectors;       /* global_map_tilesetpalette_data */
    RandomizerTable tilesets;      /* tileset_table */
    RandomizerTable walls_ptrs;    /* collision_pointers_blob */
    RandomizerTable walls;         /* collision_arrangement_table */
    RandomizerTable people_ptrs;   /* sprite_placement_ptr_table */
    RandomizerTable people;        /* sprite_placement_table */
    RandomizerTable door_ptrs;     /* door_pointer_table */
    RandomizerTable doors;         /* door_config_table * */
    RandomizerTable door_data;     /* door_data * */
    RandomizerTable enemy_map;     /* map_enemy_placement * */
} CaveTables;

/* The door data grows: its table needs this many spare bytes after its size */
#define CAVE_DOOR_ROOM 16384

typedef struct {
    uint16_t x, y;   /* a tile of the door */
    uint16_t room;
    int16_t leads;   /* the door it comes out of, or -1 while it is shut */
    int8_t floor;    /* from 0, or -1 outside the cave */
    uint8_t boss;    /* opens once the boss of this floor (from 1) is beaten */
} CaveDoor;

typedef struct {
    int floors;
    int door_count;
    CaveDoor *doors;                    /* free() it */
    uint16_t bosses[CAVE_MAX_FLOORS];   /* the battle at the end of each floor but the last */
    uint16_t start_room, last_room;
} CavePlan;

int ancient_cave_floors(int length);

/* False, with nothing useful in the tables, if there is no memory for it or
 * the map isn't one it knows */
bool ancient_cave_build(const RandomizerOptions *options, RandomizerTables *tables, CaveTables *map, CavePlan *plan);

/* ---- While the game runs ---- */

extern bool ancient_cave_active;
extern bool ancient_cave_won; /* Giygas is beaten: show the ending as soon as his script is over */

/* The start of a new game, with Ness in his room and no prologue */
void ancient_cave_begin(void);

/* After a rewind or a loaded state, which carry the story flags but not ancient_cave_won */
void ancient_cave_savestate_rebind(void);

/* What becomes of a script that takes the party somewhere (teleport_dest_table).
 * CAVE_STAY still fades out and in again, as after a night at a hotel. */
typedef enum { CAVE_GO, CAVE_STAY, CAVE_THE_END } CaveTeleport;
CaveTeleport ancient_cave_teleport(unsigned dest_id);

#ifdef __cplusplus
}
#endif

#endif /* GAME_ANCIENT_CAVE_H */
