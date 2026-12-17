#ifndef GAME_QOL_H
#define GAME_QOL_H

#include <stdbool.h>

/* Quality-of-life options (port extras that change how the game plays).
 * Every one is off by default and the original game is what you get without
 * it. The desktop port sets these from its settings registry
 * (port/unix/platform/sdl2_settings.c); the game reads them where needed. */

/* Run button: the bound Run key or pad button is held this frame and the
 * option is on. Doubles the normal walking step. */
extern bool qol_run_held;

/* Faster text: print dialogue text at once instead of letter by letter. */
extern bool qol_faster_text;

/* A talks or checks nearby targets. Otherwise it opens the menu. Y always opens the menu. */
extern bool qol_context_action;

/* Choose Use on gear to equip it. The previous item stays in Goods. */
extern bool qol_equip_goods;

/* Skip Dad's two-hour break reminder. Story calls and calls you make still work. */
extern bool qol_skip_reminder_calls;

/* Show Dusty Dunes in PSI Teleport once its destination is unlocked. */
extern bool qol_expanded_travel;

/* Label direct conversations with recognized speakers. */
extern bool qol_speaker_names;

extern bool qol_defender_guts;
extern bool qol_enemy_crying;
extern bool qol_brain_stone;
#endif
