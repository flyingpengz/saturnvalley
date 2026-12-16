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

#endif
