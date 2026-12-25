/*
 * Boss rush. See boss_rush.h.
 *
 * Every fight starts fresh: full HP and PP, no status problems, and the level,
 * equipment and goods listed here. The clock runs only while a fight does, so
 * there is time to breathe between two of them. A lost fight can be tried again,
 * but the time it took stays on the clock.
 */
#include "game/boss_rush.h"
#include "core/math.h"
#include "core/memory.h"
#include "data/assets.h"
#include "data/event_script_data.h"
#include "entity/entity.h"
#include "entity/sprite.h"
#include "game/audio.h"
#include "game/battle.h"
#include "game/battle_internal.h"
#include "game/display_text.h"
#include "game/fade.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/overworld.h"
#include "game/text.h"
#include "game/variant.h"
#include "game/window.h"
#include "include/binary.h"
#include "include/constants.h"
#include "music_generated.h"
#include "intro/file_select.h"
#include <stdio.h>
#include <string.h>

int boss_rush_active, boss_rush_rules;
uint64_t boss_rush_seed;
BossRushRecord boss_rush_record;
void (*boss_rush_finished)(void);
void (*boss_rush_leave)(void);

enum { NESS, PAULA, JEFF, POO, PARTY };
#define GEAR 4 /* weapon, body, arms, other */
#define BAG (ITEM_INVENTORY_SIZE - GEAR)

typedef struct {
    uint16_t group;       /* the enemy group, as in the story */
    uint8_t level[PARTY]; /* 0: not there */
    uint8_t joins;        /* Poo's level, if he arrives during the fight */
    uint8_t gear[PARTY][GEAR];
    uint8_t bag[PARTY][BAG];
} Stage;

/* Levels, equipment and goods follow a finished game at each point of the story */
static const Stage stages[] = {
    { /* Frank */
        .group = 448,
        .level = {[NESS] = 8},
        .gear = {
            [NESS] = {ITEM_TEE_BALL_BAT, ITEM_NONE, ITEM_CHEAP_BRACELET, ITEM_BASEBALL_CAP},
        },
        .bag = {
            [NESS] = {ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER},
        },
    },
    { /* Frankystein Mark II */
        .group = 449,
        .level = {[NESS] = 8},
        .gear = {
            [NESS] = {ITEM_TEE_BALL_BAT, ITEM_NONE, ITEM_CHEAP_BRACELET, ITEM_BASEBALL_CAP},
        },
        .bag = {
            [NESS] = {ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER},
        },
    },
    { /* Titanic Ant */
        .group = 450,
        .level = {[NESS] = 12},
        .gear = {
            [NESS] = {ITEM_TEE_BALL_BAT, ITEM_NONE, ITEM_CHEAP_BRACELET, ITEM_BASEBALL_CAP},
        },
        .bag = {
            [NESS] = {ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER},
        },
    },
    { /* Captain Strong */
        .group = 452,
        .level = {[NESS] = 13},
        .gear = {
            [NESS] = {ITEM_TEE_BALL_BAT, ITEM_NONE, ITEM_CHEAP_BRACELET, ITEM_BASEBALL_CAP},
        },
        .bag = {
            [NESS] = {ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER},
        },
    },
    { /* Everdred */
        .group = 453,
        .level = {[NESS] = 15},
        .gear = {
            [NESS] = {ITEM_SLINGSHOT, ITEM_NONE, ITEM_COPPER_BRACELET, ITEM_BASEBALL_CAP},
        },
        .bag = {
            [NESS] = {ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_SKIP_SANDWICH},
        },
    },
    { /* Mr. Carpainter */
        .group = 454,
        .level = {[NESS] = 20},
        .gear = {
            [NESS] = {ITEM_SAND_LOT_BAT, ITEM_TRAVEL_CHARM, ITEM_COPPER_BRACELET, ITEM_HARD_HAT},
        },
        .bag = {
            [NESS] = {ITEM_FRANKLIN_BADGE, ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER,
                      ITEM_HAMBURGER},
        },
    },
    { /* Mondo Mole */
        .group = 455,
        .level = {[NESS] = 23, [PAULA] = 16},
        .gear = {
            [NESS] = {ITEM_SAND_LOT_BAT, ITEM_TRAVEL_CHARM, ITEM_COPPER_BRACELET, ITEM_HARD_HAT},
            [PAULA] = {ITEM_FRY_PAN, ITEM_NONE, ITEM_COPPER_BRACELET, ITEM_RIBBON},
        },
        .bag = {
            [NESS] = {ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER},
            [PAULA] = {ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_HAMBURGER, ITEM_PSI_CARAMEL},
        },
    },
    { /* Boogey Tent */
        .group = 458,
        .level = {[NESS] = 26, [PAULA] = 22, [JEFF] = 16},
        .gear = {
            [NESS] = {ITEM_SAND_LOT_BAT, ITEM_TRAVEL_CHARM, ITEM_COPPER_BRACELET, ITEM_HARD_HAT},
            [PAULA] = {ITEM_FRY_PAN, ITEM_NONE, ITEM_COPPER_BRACELET, ITEM_RIBBON},
            [JEFF] = {ITEM_MAGNUM_AIR_GUN, ITEM_NONE, ITEM_COPPER_BRACELET, ITEM_HARD_HAT},
        },
        .bag = {
            [NESS] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA},
            [PAULA] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PSI_CARAMEL},
            [JEFF] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_BOTTLE_ROCKET, ITEM_BOTTLE_ROCKET, ITEM_BOTTLE_ROCKET},
        },
    },
    { /* Master Belch */
        .group = 456,
        .level = {[NESS] = 31, [PAULA] = 28, [JEFF] = 26},
        .gear = {
            [NESS] = {ITEM_BIONIC_SLINGSHOT, ITEM_GREAT_CHARM, ITEM_SILVER_BRACELET, ITEM_HARD_HAT},
            [PAULA] = {ITEM_FRY_PAN, ITEM_GREAT_CHARM, ITEM_SILVER_BRACELET, ITEM_RIBBON},
            [JEFF] = {ITEM_MAGNUM_AIR_GUN, ITEM_TRAVEL_CHARM, ITEM_SILVER_BRACELET, ITEM_HARD_HAT},
        },
        .bag = {
            [NESS] = {ITEM_JAR_OF_FLY_HONEY, ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA},
            [PAULA] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL},
            [JEFF] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_BOTTLE_ROCKET, ITEM_BOTTLE_ROCKET, ITEM_BOTTLE_ROCKET,
                      ITEM_BOTTLE_ROCKET},
        },
    },
    { /* Trillionage Sprout */
        .group = 457,
        .level = {[NESS] = 31, [PAULA] = 28, [JEFF] = 26},
        .gear = {
            [NESS] = {ITEM_BIONIC_SLINGSHOT, ITEM_GREAT_CHARM, ITEM_SILVER_BRACELET, ITEM_HARD_HAT},
            [PAULA] = {ITEM_FRY_PAN, ITEM_GREAT_CHARM, ITEM_SILVER_BRACELET, ITEM_RIBBON},
            [JEFF] = {ITEM_MAGNUM_AIR_GUN, ITEM_TRAVEL_CHARM, ITEM_SILVER_BRACELET, ITEM_HARD_HAT},
        },
        .bag = {
            [NESS] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PSI_CARAMEL},
            [PAULA] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL},
            [JEFF] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET},
        },
    },
    { /* Guardian Digger */
        .group = 459,
        .level = {[NESS] = 33, [PAULA] = 30, [JEFF] = 29},
        .gear = {
            [NESS] = {ITEM_MR_BASEBALL_BAT, ITEM_GREAT_CHARM, ITEM_SILVER_BRACELET, ITEM_COIN_OF_SLUMBER},
            [PAULA] = {ITEM_THICK_FRY_PAN, ITEM_GREAT_CHARM, ITEM_SILVER_BRACELET, ITEM_COIN_OF_SLUMBER},
            [JEFF] = {ITEM_LASER_GUN, ITEM_GREAT_CHARM, ITEM_SILVER_BRACELET, ITEM_COIN_OF_SLUMBER},
        },
        .bag = {
            [NESS] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PSI_CARAMEL},
            [PAULA] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL},
            [JEFF] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET},
        },
    },
    { /* Dept. Store Spook */
        .group = 460,
        .level = {[NESS] = 39, [JEFF] = 33},
        .gear = {
            [NESS] = {ITEM_MR_BASEBALL_BAT, ITEM_GREAT_CHARM, ITEM_SILVER_BRACELET, ITEM_COIN_OF_SLUMBER},
            [JEFF] = {ITEM_LASER_GUN, ITEM_GREAT_CHARM, ITEM_SILVER_BRACELET, ITEM_COIN_OF_SLUMBER},
        },
        .bag = {
            [NESS] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL},
            [JEFF] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET},
        },
    },
    { /* Evil Mani-Mani */
        .group = 461,
        .level = {[NESS] = 40, [JEFF] = 34},
        .gear = {
            [NESS] = {ITEM_MR_BASEBALL_BAT, ITEM_GREAT_CHARM, ITEM_GOLD_BRACELET, ITEM_COIN_OF_DEFENSE},
            [JEFF] = {ITEM_HYPER_BEAM, ITEM_GREAT_CHARM, ITEM_GOLD_BRACELET, ITEM_COIN_OF_DEFENSE},
        },
        .bag = {
            [NESS] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL},
            [JEFF] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET},
        },
    },
    { /* Clumsy Robot */
        .group = 462,
        .level = {[NESS] = 43, [JEFF] = 37},
        .gear = {
            [NESS] = {ITEM_MR_BASEBALL_BAT, ITEM_GREAT_CHARM, ITEM_GOLD_BRACELET, ITEM_COIN_OF_DEFENSE},
            [JEFF] = {ITEM_HYPER_BEAM, ITEM_GREAT_CHARM, ITEM_GOLD_BRACELET, ITEM_COIN_OF_DEFENSE},
        },
        .bag = {
            [NESS] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL},
            [JEFF] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET},
        },
    },
    { /* Shrooom! */
        .group = 465,
        .level = {[NESS] = 44, [PAULA] = 35, [JEFF] = 38},
        .gear = {
            [NESS] = {ITEM_MR_BASEBALL_BAT, ITEM_GREAT_CHARM, ITEM_GOLD_BRACELET, ITEM_COIN_OF_DEFENSE},
            [PAULA] = {ITEM_TRICK_YOYO, ITEM_GREAT_CHARM, ITEM_GOLD_BRACELET, ITEM_COIN_OF_DEFENSE},
            [JEFF] = {ITEM_HYPER_BEAM, ITEM_GREAT_CHARM, ITEM_GOLD_BRACELET, ITEM_COIN_OF_DEFENSE},
        },
        .bag = {
            [NESS] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL},
            [PAULA] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                       ITEM_PSI_CARAMEL},
            [JEFF] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET},
        },
    },
    { /* Plague Rat of Doom */
        .group = 463,
        .level = {[NESS] = 47, [PAULA] = 40, [JEFF] = 41, [POO] = 28},
        .gear = {
            [NESS] = {ITEM_BIG_LEAGUE_BAT, ITEM_NIGHT_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [PAULA] = {ITEM_TRICK_YOYO, ITEM_GREAT_CHARM, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [JEFF] = {ITEM_HYPER_BEAM, ITEM_FLAME_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
        },
        .bag = {
            [NESS] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL},
            [PAULA] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                       ITEM_PSI_CARAMEL},
            [JEFF] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET},
            [POO] = {ITEM_LARGE_PIZZA, ITEM_BOTTLE_OF_WATER, ITEM_BOTTLE_OF_WATER, ITEM_BRAIN_FOOD_LUNCH},
        },
    },
    { /* Thunder and Storm */
        .group = 464,
        .level = {[NESS] = 52, [PAULA] = 46, [JEFF] = 46, [POO] = 40},
        .gear = {
            [NESS] = {ITEM_BIG_LEAGUE_BAT, ITEM_NIGHT_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [PAULA] = {ITEM_TRICK_YOYO, ITEM_GREAT_CHARM, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [JEFF] = {ITEM_HYPER_BEAM, ITEM_FLAME_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
        },
        .bag = {
            [NESS] = {ITEM_FRANKLIN_BADGE, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA,
                      ITEM_PSI_CARAMEL},
            [PAULA] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                       ITEM_SECRET_HERB},
            [JEFF] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET},
            [POO] = {ITEM_LARGE_PIZZA, ITEM_BOTTLE_OF_WATER, ITEM_BOTTLE_OF_WATER, ITEM_BRAIN_FOOD_LUNCH,
                     ITEM_CUP_OF_LIFENOODLES},
        },
    },
    { /* Kraken */
        .group = 467,
        .level = {[NESS] = 56, [PAULA] = 51, [JEFF] = 50, [POO] = 46},
        .gear = {
            [NESS] = {ITEM_BIG_LEAGUE_BAT, ITEM_NIGHT_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [PAULA] = {ITEM_TRICK_YOYO, ITEM_GREAT_CHARM, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [JEFF] = {ITEM_HYPER_BEAM, ITEM_FLAME_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [POO] = {ITEM_NONE, ITEM_NONE, ITEM_BRACER_OF_KINGS, ITEM_NONE},
        },
        .bag = {
            [NESS] = {ITEM_FRANKLIN_BADGE, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA,
                      ITEM_PSI_CARAMEL},
            [PAULA] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                       ITEM_SECRET_HERB},
            [JEFF] = {ITEM_HEAVY_BAZOOKA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET},
            [POO] = {ITEM_LARGE_PIZZA, ITEM_BOTTLE_OF_WATER, ITEM_BOTTLE_OF_WATER, ITEM_BRAIN_FOOD_LUNCH,
                     ITEM_CUP_OF_LIFENOODLES},
        },
    },
    { /* Guardian General */
        .group = 468,
        .level = {[NESS] = 56, [PAULA] = 51, [JEFF] = 50, [POO] = 46},
        .gear = {
            [NESS] = {ITEM_BIG_LEAGUE_BAT, ITEM_NIGHT_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [PAULA] = {ITEM_TRICK_YOYO, ITEM_GREAT_CHARM, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [JEFF] = {ITEM_HYPER_BEAM, ITEM_FLAME_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [POO] = {ITEM_NONE, ITEM_NONE, ITEM_BRACER_OF_KINGS, ITEM_NONE},
        },
        .bag = {
            [NESS] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL},
            [PAULA] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                       ITEM_SECRET_HERB},
            [JEFF] = {ITEM_HEAVY_BAZOOKA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                      ITEM_BIG_BOTTLE_ROCKET},
            [POO] = {ITEM_LARGE_PIZZA, ITEM_BOTTLE_OF_WATER, ITEM_BOTTLE_OF_WATER, ITEM_BRAIN_FOOD_LUNCH,
                     ITEM_CUP_OF_LIFENOODLES},
        },
    },
    { /* Master Barf */
        .group = 469,
        .level = {[NESS] = 59, [PAULA] = 54, [JEFF] = 53},
        .joins = 46, /* Poo arrives at the end of it */
        .gear = {
            [NESS] = {ITEM_BIG_LEAGUE_BAT, ITEM_NIGHT_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [PAULA] = {ITEM_FRENCH_FRY_PAN, ITEM_RAIN_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [JEFF] = {ITEM_CRUSHER_BEAM, ITEM_FLAME_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [POO] = {ITEM_NONE, ITEM_NONE, ITEM_BRACER_OF_KINGS, ITEM_NONE},
        },
        .bag = {
            [NESS] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL,
                      ITEM_SUDDEN_GUTS_PILL},
            [PAULA] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                       ITEM_CUP_OF_LIFENOODLES},
            [JEFF] = {ITEM_HEAVY_BAZOOKA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_MULTI_BOTTLE_ROCKET,
                      ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET},
            [POO] = {ITEM_LARGE_PIZZA, ITEM_BOTTLE_OF_WATER, ITEM_BOTTLE_OF_WATER, ITEM_BRAIN_FOOD_LUNCH},
        },
    },
    { /* Starman Deluxe */
        .group = 466,
        .level = {[NESS] = 62, [PAULA] = 57, [JEFF] = 55, [POO] = 51},
        .gear = {
            [NESS] = {ITEM_CASEY_BAT, ITEM_NIGHT_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [PAULA] = {ITEM_FRENCH_FRY_PAN, ITEM_RAIN_PENDANT, ITEM_DIAMOND_BAND, ITEM_SOUVENIR_COIN},
            [JEFF] = {ITEM_DEATH_RAY, ITEM_FLAME_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [POO] = {ITEM_NONE, ITEM_NONE, ITEM_BRACER_OF_KINGS, ITEM_NONE},
        },
        .bag = {
            [NESS] = {ITEM_FRANKLIN_BADGE, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA,
                      ITEM_PSI_CARAMEL, ITEM_SUDDEN_GUTS_PILL},
            [PAULA] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                       ITEM_CUP_OF_LIFENOODLES},
            [JEFF] = {ITEM_HEAVY_BAZOOKA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_MULTI_BOTTLE_ROCKET,
                      ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET},
            [POO] = {ITEM_LARGE_PIZZA, ITEM_BOTTLE_OF_WATER, ITEM_BOTTLE_OF_WATER, ITEM_BRAIN_FOOD_LUNCH,
                     ITEM_CUP_OF_LIFENOODLES},
        },
    },
    { /* Electro Specter */
        .group = 470,
        .level = {[NESS] = 65, [PAULA] = 61, [JEFF] = 59, [POO] = 55},
        .gear = {
            [NESS] = {ITEM_CASEY_BAT, ITEM_NIGHT_PENDANT, ITEM_DIAMOND_BAND, ITEM_LUCKY_COIN},
            [PAULA] = {ITEM_FRENCH_FRY_PAN, ITEM_RAIN_PENDANT, ITEM_DIAMOND_BAND, ITEM_SATURN_RIBBON},
            [JEFF] = {ITEM_BADDEST_BEAM, ITEM_FLAME_PENDANT, ITEM_PIXIES_BRACELET, ITEM_LUCKY_COIN},
            [POO] = {ITEM_SWORD_OF_KINGS, ITEM_NONE, ITEM_BRACER_OF_KINGS, ITEM_NONE},
        },
        .bag = {
            [NESS] = {ITEM_FRANKLIN_BADGE, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA,
                      ITEM_PSI_CARAMEL, ITEM_SUDDEN_GUTS_PILL},
            [PAULA] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                       ITEM_CUP_OF_LIFENOODLES},
            [JEFF] = {ITEM_HEAVY_BAZOOKA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_MULTI_BOTTLE_ROCKET,
                      ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET},
            [POO] = {ITEM_LARGE_PIZZA, ITEM_BOTTLE_OF_WATER, ITEM_BOTTLE_OF_WATER, ITEM_BRAIN_FOOD_LUNCH,
                     ITEM_CUP_OF_LIFENOODLES},
        },
    },
    { /* Carbon Dog */
        .group = 471,
        .level = {[NESS] = 74, [PAULA] = 69, [JEFF] = 68, [POO] = 65},
        .gear = {
            [NESS] = {ITEM_CASEY_BAT, ITEM_SEA_PENDANT, ITEM_DIAMOND_BAND, ITEM_SHINY_COIN},
            [PAULA] = {ITEM_HOLY_FRY_PAN, ITEM_RAIN_PENDANT, ITEM_DIAMOND_BAND, ITEM_SATURN_RIBBON},
            [JEFF] = {ITEM_BADDEST_BEAM, ITEM_FLAME_PENDANT, ITEM_PIXIES_BRACELET, ITEM_SHINY_COIN},
            [POO] = {ITEM_SWORD_OF_KINGS, ITEM_NONE, ITEM_BRACER_OF_KINGS, ITEM_NONE},
        },
        .bag = {
            [NESS] = {ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY,
                      ITEM_CUP_OF_LIFENOODLES},
            [PAULA] = {ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_PSI_CARAMEL,
                       ITEM_PSI_CARAMEL},
            [JEFF] = {ITEM_HEAVY_BAZOOKA, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_MULTI_BOTTLE_ROCKET,
                      ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET},
            [POO] = {ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_BOTTLE_OF_DXWATER,
                     ITEM_BOTTLE_OF_DXWATER, ITEM_BOTTLE_OF_DXWATER},
        },
    },
    { /* Ness's Nightmare */
        .group = 472,
        .level = {[NESS] = 78},
        .gear = {
            [NESS] = {ITEM_CASEY_BAT, ITEM_SEA_PENDANT, ITEM_CHERUBS_BAND, ITEM_SHINY_COIN},
        },
        .bag = {
            [NESS] = {ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY,
                      ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING},
        },
    },
    { /* Giygas */
        .group = 475,
        .level = {[NESS] = 86, [PAULA] = 78, [JEFF] = 77, [POO] = 74},
        .gear = {
            [NESS] = {ITEM_MAGICANT_BAT, ITEM_SEA_PENDANT, ITEM_CHERUBS_BAND, ITEM_SHINY_COIN},
            [PAULA] = {ITEM_HOLY_FRY_PAN, ITEM_RAIN_PENDANT, ITEM_DIAMOND_BAND, ITEM_SATURN_RIBBON},
            [JEFF] = {ITEM_BADDEST_BEAM, ITEM_FLAME_PENDANT, ITEM_PIXIES_BRACELET, ITEM_SHINY_COIN},
            [POO] = {ITEM_SWORD_OF_KINGS, ITEM_NONE, ITEM_BRACER_OF_KINGS, ITEM_NONE},
        },
        .bag = {
            [NESS] = {ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY,
                      ITEM_CUP_OF_LIFENOODLES, ITEM_PIGGY_JELLY},
            [PAULA] = {ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_MAGIC_PUDDING,
                       ITEM_MAGIC_PUDDING, ITEM_CUP_OF_LIFENOODLES},
            [JEFF] = {ITEM_HEAVY_BAZOOKA, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_MULTI_BOTTLE_ROCKET,
                      ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET,
                      ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET},
            [POO] = {ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_LUXURY_JERKY, ITEM_BOTTLE_OF_DXWATER,
                     ITEM_BOTTLE_OF_DXWATER, ITEM_BOTTLE_OF_DXWATER, ITEM_CUP_OF_LIFENOODLES},
        },
    },
};

_Static_assert(sizeof(stages) / sizeof(stages[0]) == BOSS_RUSH_BOSSES, "one stage for each boss");

typedef struct {
    BossRushCourse info;
    uint8_t stages[BOSS_RUSH_BOSSES];
} Course;

static const Course courses[BOSS_RUSH_COURSES] = {
    {{"Early bosses", "From Frank to Master Belch", 9}, {0, 1, 2, 3, 4, 5, 6, 7, 8}},
    {{"Middle bosses", "From the Sprout to Thunder and Storm", 8}, {9, 10, 11, 12, 13, 14, 15, 16}},
    {{"Late bosses", "From the Kraken to Giygas", 8}, {17, 18, 19, 20, 21, 22, 23, 24}},
    {{"Sanctuary guardians", "The guardians of Your Sanctuary", 8}, {2, 6, 9, 14, 15, 16, 21, 22}},
    {{"Every boss", "The whole story's bosses, start to end", BOSS_RUSH_BOSSES},
     {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24}},
};

const BossRushCourse *boss_rush_course(int course) {
    static const BossRushCourse one = {"One boss", "", 1};
    return course < 1 || course > BOSS_RUSH_ALL_COURSES ? NULL :
           course > BOSS_RUSH_COURSES ? &one : &courses[course - 1].info;
}

static int course_boss(int course, int fight) {
    return course > BOSS_RUSH_COURSES ? course - BOSS_RUSH_COURSES - 1 : courses[course - 1].stages[fight];
}

int boss_rush_group(int boss) { return stages[boss].group; }

/* In seconds: a little over what winning with Auto Fight alone took in the two games. PSI
 * and items are faster. */
static const uint16_t gold_seconds[BOSS_RUSH_BOSSES] = {
    25, 25, 75, 45, 45, 50, 105, 80, 150, 170, 120, 105, 90, 85, 180, 220, 140, 105, 70, 130, 130, 135, 220, 450, 690,
};

uint32_t boss_rush_gold_time(int course, int rules) {
    if (course < 1 || course > BOSS_RUSH_COURSES)
        return 0;
    unsigned seconds = 0;
    for (int i = 0; i < courses[course - 1].info.fights; i++)
        seconds += gold_seconds[courses[course - 1].stages[i]];
    if (rules == BOSS_RUSH_HARD) /* 1.4 times the HP, and more defense */
        seconds = seconds * 3 / 2;
    return (seconds + 29) / 30 * 30 * 60; /* half minutes are easier to remember */
}

/* What a survival run has for all its fights: food first, then the rest */
#define SUPPLIES (BAG - 1) /* leaves room for what a boss needs */
static const uint8_t survival_supplies[BOSS_RUSH_COURSES][PARTY][SUPPLIES] = {
    {
        [NESS] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                  ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL},
        [PAULA] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                   ITEM_SECRET_HERB},
        [JEFF] = {ITEM_PIZZA, ITEM_PIZZA, ITEM_BOTTLE_ROCKET, ITEM_BOTTLE_ROCKET, ITEM_BOTTLE_ROCKET,
                  ITEM_BOTTLE_ROCKET, ITEM_BOTTLE_ROCKET, ITEM_SECRET_HERB},
    },
    {
        [NESS] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL,
                  ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL, ITEM_SECRET_HERB},
        [PAULA] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL,
                   ITEM_PSI_CARAMEL, ITEM_SECRET_HERB, ITEM_SECRET_HERB},
        [JEFF] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                  ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                  ITEM_SECRET_HERB},
        [POO] = {ITEM_BRAIN_FOOD_LUNCH, ITEM_BRAIN_FOOD_LUNCH, ITEM_BOTTLE_OF_WATER, ITEM_BOTTLE_OF_WATER,
                 ITEM_BOTTLE_OF_WATER, ITEM_CUP_OF_LIFENOODLES},
    },
    {
        [NESS] = {ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_MAGIC_PUDDING,
                  ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING, ITEM_CUP_OF_LIFENOODLES, ITEM_CUP_OF_LIFENOODLES},
        [PAULA] = {ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING,
                   ITEM_MAGIC_PUDDING, ITEM_CUP_OF_LIFENOODLES, ITEM_CUP_OF_LIFENOODLES},
        [JEFF] = {ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET,
                  ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET,
                  ITEM_CUP_OF_LIFENOODLES, ITEM_CUP_OF_LIFENOODLES},
        [POO] = {ITEM_BRAIN_FOOD_LUNCH, ITEM_BRAIN_FOOD_LUNCH, ITEM_BRAIN_FOOD_LUNCH, ITEM_BOTTLE_OF_DXWATER,
                 ITEM_BOTTLE_OF_DXWATER, ITEM_BOTTLE_OF_DXWATER, ITEM_CUP_OF_LIFENOODLES, ITEM_CUP_OF_LIFENOODLES},
    },
    {
        [NESS] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL,
                  ITEM_PSI_CARAMEL, ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING, ITEM_CUP_OF_LIFENOODLES},
        [PAULA] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_PSI_CARAMEL, ITEM_PSI_CARAMEL, ITEM_MAGIC_PUDDING,
                   ITEM_MAGIC_PUDDING, ITEM_CUP_OF_LIFENOODLES, ITEM_CUP_OF_LIFENOODLES},
        [JEFF] = {ITEM_LARGE_PIZZA, ITEM_LARGE_PIZZA, ITEM_BIG_BOTTLE_ROCKET, ITEM_BIG_BOTTLE_ROCKET,
                  ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET,
                  ITEM_CUP_OF_LIFENOODLES},
        [POO] = {ITEM_BRAIN_FOOD_LUNCH, ITEM_BRAIN_FOOD_LUNCH, ITEM_BOTTLE_OF_WATER, ITEM_BOTTLE_OF_WATER,
                 ITEM_BOTTLE_OF_DXWATER, ITEM_BOTTLE_OF_DXWATER, ITEM_CUP_OF_LIFENOODLES},
    },
    {
        [NESS] = {ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_MAGIC_PUDDING,
                  ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING, ITEM_CUP_OF_LIFENOODLES},
        [PAULA] = {ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING,
                   ITEM_MAGIC_PUDDING, ITEM_MAGIC_PUDDING, ITEM_CUP_OF_LIFENOODLES, ITEM_CUP_OF_LIFENOODLES},
        [JEFF] = {ITEM_KRAKEN_SOUP, ITEM_KRAKEN_SOUP, ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET,
                  ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET, ITEM_MULTI_BOTTLE_ROCKET,
                  ITEM_CUP_OF_LIFENOODLES, ITEM_CUP_OF_LIFENOODLES},
        [POO] = {ITEM_BRAIN_FOOD_LUNCH, ITEM_BRAIN_FOOD_LUNCH, ITEM_BRAIN_FOOD_LUNCH, ITEM_BOTTLE_OF_DXWATER,
                 ITEM_BOTTLE_OF_DXWATER, ITEM_BOTTLE_OF_DXWATER, ITEM_BOTTLE_OF_DXWATER, ITEM_CUP_OF_LIFENOODLES,
                 ITEM_CUP_OF_LIFENOODLES},
    },
};

void boss_rush_time(uint32_t frames, char *out, size_t size) {
    const unsigned tenths = (unsigned)(frames / 6);
    snprintf(out, size, "%u:%02u.%u", tenths / 600, tenths / 10 % 60, tenths % 10);
}

/* ---- The run ------------------------------------------------------------- */

typedef enum {
    RUSH_BOOT,   /* first frame: load what the title screen would have */
    RUSH_START,  /* a new run */
    RUSH_NEXT,   /* show the next boss (or the lost one again) and ask */
    RUSH_ASKED,
    RUSH_FOUGHT,
    RUSH_RESULTS,
    RUSH_RESULTS_ASKED,
    RUSH_LEFT,
} RushPhase;

/* Not part of a save state: there are none during a rush. */
static struct {
    RushPhase phase;
    int fight;        /* index into order */
    uint8_t order[BOSS_RUSH_BOSSES];
    int losses;
    bool lost;        /* the fight before this screen was lost */
    uint32_t frames;  /* fought so far */
    uint32_t started; /* core.play_timer when this fight began */
    uint32_t each[BOSS_RUSH_BOSSES];
    /* What survival takes along from fight to fight */
    struct {
        uint16_t hp, pp; /* in parts of WHOLE_BAR, because levels change the most there is */
        uint8_t afflictions[AFFLICTION_GROUP_COUNT];
        uint8_t supplies[SUPPLIES];
    } carried[PARTY];
} rush;
#define WHOLE_BAR 10000

enum { CHOICE_GO = 1, CHOICE_LEAVE };

/* The teleport whose flag says that the Runaway Five are around to switch off the
 * Clumsy Robot. Without them the fight can only be lost (btlact_clumsydeath_step). */
#define RUNAWAY_FIVE (13 * 31 + 25)
#define SOMEWHERE_X 2120
#define SOMEWHERE_Y 120
#define FLG_WIN_OSCAR 74 /* include/constants/event_flags.asm */
/* Late in the story. Without it Paula's first prayer, in Saturn Valley, never ends. */
#define FLG_PRAYER_SATURN_VALLEY 372
#define GROWTH_SEED 0x20262026u /* the same stats for everybody, every time */
/* What Magicant's Sea of Eden adds to Ness */
static const uint8_t sea_of_eden[5] = {20, 16, 12, 18, 20};

/* Goods that belong to a fight and not to the supplies */
static bool fight_item(uint8_t item) {
    return item == ITEM_JAR_OF_FLY_HONEY || item == ITEM_FRANKLIN_BADGE || item == ITEM_HEAVY_BAZOOKA;
}

static bool survival(void) { return boss_rush_rules == BOSS_RUSH_SURVIVAL; }

static void survival_start(void) {
    if (!survival())
        return;
    for (int i = 0; i < PARTY; i++) {
        rush.carried[i].hp = rush.carried[i].pp = WHOLE_BAR;
        memset(rush.carried[i].afflictions, 0, AFFLICTION_GROUP_COUNT);
        memcpy(rush.carried[i].supplies, survival_supplies[boss_rush_active - 1][i], SUPPLIES);
    }
}

/* After a fight that was won */
static void survival_keep(const Stage *stage) {
    for (int i = 0; survival() && i < PARTY; i++) {
        const CharStruct *c = &party_characters[i];
        if (!stage->level[i] && !(i == POO && stage->joins))
            continue;
        rush.carried[i].hp = (uint16_t)((uint32_t)c->current_hp * WHOLE_BAR / c->max_hp);
        rush.carried[i].pp = c->max_pp ? (uint16_t)((uint32_t)c->current_pp * WHOLE_BAR / c->max_pp) : WHOLE_BAR;
        memcpy(rush.carried[i].afflictions, c->afflictions, AFFLICTION_GROUP_COUNT);
        memset(rush.carried[i].supplies, 0, SUPPLIES);
        for (int slot = 0, to = 0; slot < ITEM_INVENTORY_SIZE && to < SUPPLIES; slot++)
            if (c->items[slot] && !fight_item(c->items[slot]) && !memchr(c->equipment, slot + 1, GEAR))
                rush.carried[i].supplies[to++] = c->items[slot];
    }
}

/* Somebody has to be able to fight. Ness has a fight of his own, for one. */
static void survival_wake(const Stage *stage) {
    for (int i = 0; i < PARTY; i++)
        if (stage->level[i] && (!rush.carried[i].afflictions[0] || rush.carried[i].afflictions[0] > STATUS_0_PARALYZED))
            return;
    for (int i = 0; i < PARTY; i++)
        if (stage->level[i]) {
            rush.carried[i].afflictions[0] = 0;
            rush.carried[i].hp = WHOLE_BAR / 4;
        }
}

static uint16_t part_of(uint16_t most, uint16_t part) {
    const uint32_t out = (uint32_t)most * part / WHOLE_BAR;
    return part && !out && most ? 1 : (uint16_t)out;
}

static void set_member(uint16_t id, int level, const uint8_t gear[GEAR], const uint8_t bag[BAG]) {
    CharStruct *c = &party_characters[id - 1];
    reset_char_level_one(id, (uint16_t)level, 1);
    memcpy(c->items, gear, GEAR);
    memcpy(c->items + GEAR, bag, BAG);
    for (uint16_t slot = 1; slot <= GEAR; slot++)
        if (gear[slot - 1])
            equip_item(id, slot);
    /* No gaps in the goods, as the game keeps them */
    for (int from = 0, to = 0; from < ITEM_INVENTORY_SIZE; from++) {
        const uint8_t item = c->items[from];
        if (!item)
            continue;
        for (int slot = 0; slot < GEAR; slot++)
            if (c->equipment[slot] == from + 1)
                c->equipment[slot] = (uint8_t)(to + 1);
        c->items[from] = ITEM_NONE;
        c->items[to++] = item;
    }
    c->current_hp = c->current_hp_target = c->max_hp;
    c->current_pp = c->current_pp_target = c->max_pp;
    c->hp_pp_window_options = 0x0400;
}

/* As the last fight left them. Only the level and equipment are this boss's own. */
static void set_survivor(const Stage *stage, int i, int level) {
    CharStruct *c = &party_characters[i];
    uint8_t bag[BAG] = {0};
    int used = 0;
    for (int slot = 0; slot < BAG; slot++)
        if (fight_item(stage->bag[i][slot]))
            bag[used++] = stage->bag[i][slot];
    for (int slot = 0; slot < SUPPLIES && used < BAG; slot++)
        if (rush.carried[i].supplies[slot])
            bag[used++] = rush.carried[i].supplies[slot];
    set_member((uint16_t)(i + 1), level, stage->gear[i], bag);
    memcpy(c->afflictions, rush.carried[i].afflictions, AFFLICTION_GROUP_COUNT);
    c->current_hp = c->current_hp_target = part_of(c->max_hp, rush.carried[i].hp);
    c->current_pp = c->current_pp_target = part_of(c->max_pp, rush.carried[i].pp);
}

static void set_party(const Stage *stage) {
    if (survival())
        survival_wake(stage);
    const RNGState luck = rng_state;
    const bool after_magicant = stage->group == ENEMY_GROUP_BOSS_GIYGAS_PHASE_1_ENTRY;

    memset(party_characters, 0, sizeof(party_characters));
    memset(event_flags, 0, sizeof(event_flags));
    memset(&game_state, 0, sizeof(game_state));
    new_game_defaults();
    event_flag_set(read_u16_le(ASSET_DATA(ASSET_DATA_PSI_TELEPORT_DEST_TABLE_BIN) + RUNAWAY_FIVE));
    if (after_magicant) {
        event_flag_set(FLG_WIN_OSCAR); /* doubles Ness's PP */
        event_flag_set(FLG_PRAYER_SATURN_VALLEY);
        CharStruct *ness = &party_characters[NESS];
        ness->boosted_speed = sea_of_eden[0];
        ness->boosted_guts = sea_of_eden[1];
        ness->boosted_vitality = sea_of_eden[2];
        ness->boosted_iq = sea_of_eden[3];
        ness->boosted_luck = sea_of_eden[4];
    }
    int members = 0;
    for (uint16_t i = 0; i < PARTY; i++) {
        rng_seed(GROWTH_SEED + i);
        const int level = stage->level[i] ? stage->level[i] : i == POO ? stage->joins : 0;
        if (level)
            survival() ? set_survivor(stage, i, level) :
                         set_member((uint16_t)(i + 1), level, stage->gear[i], stage->bag[i]);
        if (stage->level[i])
            game_state.party_members[members++] = (uint8_t)(i + 1);
    }
    if (stage->level[POO] > 46) /* the Star Master teaches him in Deep Darkness */
        learn_special_psi(2);
    if (after_magicant)
        learn_special_psi(3);
    init_all_item_transformations();
    /* Nobody sees the map, but Paula's prayers and Poo's arrival need the party to
     * be somewhere. */
    game_state.leader_x_coord = SOMEWHERE_X;
    game_state.leader_y_coord = SOMEWHERE_Y;
    initialize_overworld_state();
    rng_state = luck;
}

static const Stage *stage_now(void) {
    return &stages[rush.order[rush.fight]];
}

static int fights(void) { return boss_rush_course(boss_rush_active)->fights; }

static void set_order(void) {
    const int count = fights();
    for (int i = 0; i < count; i++)
        rush.order[i] = (uint8_t)course_boss(boss_rush_active, i);
    if (boss_rush_rules != BOSS_RUSH_SHUFFLED)
        return;
    /* Giygas stays the last one */
    const int last = rush.order[count - 1] == BOSS_RUSH_BOSSES - 1 ? count - 1 : count;
    for (int i = 0; i + 1 < last; i++) {
        boss_rush_seed = boss_rush_seed * 6364136223846793005u + 1442695040888963407u;
        const int other = i + (int)((boss_rush_seed >> 33) % (unsigned)(last - i));
        const uint8_t boss = rush.order[i];
        rush.order[i] = rush.order[other];
        rush.order[other] = boss;
    }
}

/* The boss's name, as the game writes it */
static void print_boss_name(void) {
    uint8_t name[ENEMY_NAME_SIZE + CHARACTER_NAME_SIZE + 1];
    const int length = copy_enemy_name(enemy_config_table[bt.enemies_in_battle_ids[0]].name, name,
                                       ENEMY_NAME_SIZE, sizeof(name));
    print_eb_string(name, length);
}

static StepResult ask(const char *go, const char *leave, uint16_t column, uint16_t row) {
    add_menu_item(go, CHOICE_GO, 0, row);
    add_menu_item(leave, CHOICE_LEAVE, column, row);
    print_menu_items();
    memset(&g_mode_push_init, 0, sizeof(g_mode_push_init));
    g_mode_push_init.selection_menu.phase = SM_SETUP;
    return STEP_RESULT_PUSH_INIT(GAME_MODE_SELECTION_MENU, &g_mode_push_init);
}

static void print_time(const char *label, uint32_t frames, uint16_t column, uint16_t row) {
    char time[16];
    set_focus_text_cursor(column, row);
    print_string(label);
    boss_rush_time(frames, time, sizeof(time));
    print_string(time);
}

/* How far ahead of the best run or behind it the bosses beaten so far leave this one */
static void print_pace(uint16_t column, uint16_t row) {
    uint32_t mine = 0, best = 0;
    if (!rush.fight || rush.lost || !boss_rush_record.frames)
        return;
    for (int i = 0; i < rush.fight; i++) {
        mine += rush.each[rush.order[i]];
        best += boss_rush_record.each[rush.order[i]];
    }
    if (!best) /* a record that lost its details */
        return;
    uint32_t apart = (mine < best ? best - mine : mine - best) / 60;
    if (apart > 5999) /* 99:59 is all there is room for */
        apart = 5999;
    char text[24];
    snprintf(text, sizeof(text), "%u:%02u %s", (unsigned)(apart / 60), (unsigned)(apart % 60), mine <= best ? "ahead" : "behind");
    set_focus_text_cursor(column, row);
    print_string(text);
}

/* The next boss on its own background, the party below and the question above,
 * where its battle will have them too. */
static StepResult show_next(void) {
    const Stage *stage = stage_now();
    char title[24];

    set_party(stage);
    battle_show_scene(stage->group);
    redirect_show_hppp_windows();
    change_music(MUSIC_SETUP_SCREEN);

    create_window(WINDOW_TEXT_BATTLE);
    if (fights() > 1)
        snprintf(title, sizeof(title), "Boss %d of %d", rush.fight + 1, fights());
    else
        snprintf(title, sizeof(title), "One boss");
    set_window_title(WINDOW_TEXT_BATTLE, title, -1);
    set_instant_printing();
    set_focus_text_cursor(0, 0);
    print_boss_name();
    print_time("", rush.frames, 17, 0);
    print_pace(14, 1);
    return ask(rush.lost ? "Try again" : "Fight", "Leave", 7, 1);
}

static int earned_medal(void) {
    const uint32_t gold = boss_rush_gold_time(boss_rush_active, boss_rush_rules);
    return !gold ? MEDAL_NONE : MEDAL_BRONZE + (rush.frames <= gold) + (rush.losses == 0);
}

static StepResult show_results(void) {
    static const char *const medals[] = {"", "Bronze medal", "Silver medal", "Gold medal"};
    const uint32_t before = boss_rush_record.frames;
    const bool over = rush.lost; /* only survival ends like that */
    const bool best = !over && (!before || rush.frames < before);
    const int medal = over ? MEDAL_NONE : earned_medal();
    if (best) {
        boss_rush_record.frames = rush.frames;
        memcpy(boss_rush_record.each, rush.each, sizeof(rush.each));
    }
    const bool better = medal > boss_rush_record.medal;
    if (better)
        boss_rush_record.medal = medal;
    if ((best || better) && boss_rush_finished)
        boss_rush_finished();

    set_party(stage_now());
    battle_show_scene(over ? stage_now()->group : 0);
    redirect_show_hppp_windows();
    change_music(over ? MUSIC_SETUP_SCREEN : MUSIC_YOU_WON3);

    create_window(WINDOW_FILE_SELECT_MAIN);
    set_window_title(WINDOW_FILE_SELECT_MAIN, boss_rush_course(boss_rush_active)->name, -1);
    set_instant_printing();
    char text[48];
    if (over) {
        snprintf(text, sizeof(text), "Boss %d of %d was too strong", rush.fight + 1, fights());
        set_focus_text_cursor(0, 0);
        print_string(text);
        print_time("Your time  ", rush.frames, 0, 1);
    } else {
        print_time(best ? "New best time!  " : "Your time  ", rush.frames, 0, 0);
        set_focus_text_cursor(18, 0);
        print_string(medals[medal]);
        if (before)
            print_time(best ? "Before  " : "Best time  ", before, 0, 1);
        snprintf(text, sizeof(text), "Fights lost: %d", rush.losses);
        set_focus_text_cursor(before ? 18 : 0, 1);
        if (!survival() && (fights() > 1 || rush.losses))
            print_string(rush.losses ? text : "No fight lost!");
    }
    return ask("Play again", "Main menu", 11, 2);
}

static void leave(void) {
    fade_out(1, 1);
    rush.phase = RUSH_LEFT;
    if (boss_rush_leave)
        boss_rush_leave();
}

StepResult boss_rush_step(void) {
    for (;;) {
        switch (rush.phase) {
        case RUSH_BOOT:
            load_event_script_data();
            text_system_init();
            text_setup_bg3();
            text_upload_font_tiles();
            text_load_window_gfx();
            window_system_init();
            load_sprite_data();
            audio_set_channels(0); /* stereo */
            rush.phase = RUSH_START;
            continue;

        case RUSH_START:
            rush.fight = 0;
            rush.losses = 0;
            rush.lost = false;
            rush.frames = 0;
            memset(rush.each, 0, sizeof(rush.each));
            set_order();
            survival_start();
            rush.phase = RUSH_NEXT;
            continue;

        case RUSH_NEXT:
            rush.phase = RUSH_ASKED;
            return show_next();

        case RUSH_ASKED:
            if (mode_child_result() != CHOICE_GO) {
                leave();
                continue;
            }
            initialize_battle_ui_state();
            rush.started = core.play_timer;
            rush.phase = RUSH_FOUGHT;
            memset(&g_mode_push_init, 0, sizeof(g_mode_push_init));
            g_mode_push_init.battle_scripted.phase = BS_ENTER;
            g_mode_push_init.battle_scripted.battle_group = stage_now()->group;
            return STEP_RESULT_PUSH_INIT(GAME_MODE_BATTLE_SCRIPTED, &g_mode_push_init);

        case RUSH_FOUGHT:
            rush.frames += core.play_timer - rush.started;
            rush.each[rush.order[rush.fight]] += core.play_timer - rush.started;
            rush.lost = mode_child_result() != 0;
            if (rush.lost)
                rush.losses++;
            else
                survival_keep(stage_now());
            if (!rush.lost && rush.fight + 1 < fights())
                rush.fight++;
            else if (!rush.lost || survival()) {
                rush.phase = RUSH_RESULTS;
                continue;
            }
            rush.phase = RUSH_NEXT;
            continue;

        case RUSH_RESULTS:
            rush.phase = RUSH_RESULTS_ASKED;
            return show_results();

        case RUSH_RESULTS_ASKED:
            if (mode_child_result() == CHOICE_GO)
                rush.phase = RUSH_START;
            else
                leave();
            continue;

        case RUSH_LEFT:
        default:
            return STEP_RESULT_CONTINUE();
        }
    }
}
