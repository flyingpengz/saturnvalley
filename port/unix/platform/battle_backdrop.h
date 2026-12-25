#ifndef BATTLE_BACKDROP_H
#define BATTLE_BACKDROP_H

#include <stdbool.h>
#include <stdint.h>

enum { BACKDROP_WIDTH = 256, BACKDROP_HEIGHT = 224 };

/* The moving background of the battle on screen, by itself, as 0xAARRGGBB for a
 * second screen. It leaves out the flashes and shakes of attacks. False when
 * there is no battle. */
bool battle_backdrop(uint32_t out[BACKDROP_WIDTH * BACKDROP_HEIGHT]);

#endif
