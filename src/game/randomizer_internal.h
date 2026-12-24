/* Shared by randomizer.c and ancient_cave.c */
#ifndef GAME_RANDOMIZER_INTERNAL_H
#define GAME_RANDOMIZER_INTERNAL_H

#include "game/randomizer.h"

static inline unsigned get16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static inline void put16(uint8_t *p, unsigned v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static inline uint32_t get32(const uint8_t *p) { return get16(p) | (uint32_t)get16(p + 2) << 16; }
static inline uint32_t get24(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16; }

enum {
    ITEM_SIZE = 39, ITEM_TYPE = 25, ITEM_COST = 26,
    NPC_SIZE = 17, NPC_FLAG = 6, NPC_SHOWN = 8, NPC_GIFT = 13, NPC_IS_PRESENT = 2,
    ENEMY_SIZE = 94, ENEMY_NAME = 1, ENEMY_ART = 28, ENEMY_SPRITE = 30, ENEMY_RUN = 32, ENEMY_HP = 33,
    ENEMY_EXP = 37, ENEMY_MONEY = 41, ENEMY_PALETTE = 53, ENEMY_LEVEL = 54, ENEMY_MUSIC = 55,
    ENEMY_OFFENSE = 56, ENEMY_DEFENSE = 58, ENEMY_SPEED = 60, ENEMY_BOSS = 86, ENEMY_DROP = 88,
    GROUP_SIZE = 8,
    START_SIZE = 20, START_MONEY = 4, START_LEVEL = 6, START_EXP = 8, START_ITEMS = 10,
    MONEY = 256, /* a present holding this or more has that many dollars in it */
    FIRST_STORY_GROUP = 431, /* from here on battles are started by the story */
};
#define GROUPS_ROM_BASE 0xD0D52Du
#define PLACEMENTS_ROM_BASE 0xD0BBACu

typedef struct { uint64_t state; } Random;
Random random_stream(uint32_t seed, unsigned kind);
size_t random_below(Random *r, size_t count);

bool story_item(const RandomizerTables *t, unsigned item);
unsigned worth(const RandomizerTables *t, unsigned thing);

/* What a group of enemies is like to meet */
typedef struct {
    unsigned hp;      /* of all of them */
    unsigned offense; /* of the strongest */
    unsigned tiles;   /* sprite memory they take on the map */
    unsigned run;     /* the ground they keep to, the same for all of them */
} GroupTraits;

bool group_traits(const RandomizerTables *t, unsigned group, GroupTraits *out);

#endif /* GAME_RANDOMIZER_INTERNAL_H */
