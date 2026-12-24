/* Rumble for big hits and earthquakes. */
#pragma once
#include <stdbool.h>

/* Once for each frame of the game. Reads the game and never changes it. */
void rumble_frame(void);

/* For the setting: a short one, to feel what it is like. */
void rumble_sample(void);

/* Rumbles so far and the strength (1-100) and time of the last, for tests. */
int rumble_count(int *strength, int *ms);

/* sdl2_input.c: on the controllers. False when none of them can. */
bool input_rumble(int strength, int ms);
