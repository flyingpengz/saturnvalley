#ifndef SDL2_CHARACTERS_H
#define SDL2_CHARACTERS_H

/* Other people for Ness, Paula, Jeff and Poo in a randomizer adventure. Their
 * pictures are the player's own files, in the folder "characters" that both
 * games share: a folder for each one, with sheets named and laid out like
 * those of eb-randomizer (github.com/stochaztic/eb-randomizer). Its "sprites"
 * folder, or all of its source, can go in there as it is. None come with the port. */

#include <stdbool.h>
#include <stdint.h>
#include "game/randomizer.h"
#include "sdl2_museum.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { CHARACTER_HEROES = 4, CHARACTER_NAME = 64 };
#define CHARACTER_RANDOM "*"

/* Who each of the four looks like: a name, CHARACTER_RANDOM, or "" for nobody else */
typedef struct { char name[CHARACTER_HEROES][CHARACTER_NAME]; } CharacterPicks;

/* Look through the folder, which is made if it isn't there. How many there are. */
int characters_scan(void);
int characters_count(void);
const char *characters_name(int index);
int characters_find(const char *name); /* -1 if not there */
/* "AppleKid" as "Apple Kid" */
void characters_caption(const char *name, char *out, size_t size);
/* Walking about, as museum_picture() has it */
bool characters_picture(int index, int facing, int step, MuseumPicture *out);
void characters_open_folder(void);

/* The picks for new adventures */
void characters_load(CharacterPicks *picks);
void characters_save(const CharacterPicks *picks);

/* The picks of one adventure are kept in its folder. A fresh one takes those
 * for new adventures, and its seed decides who the random ones are. */
void characters_begin(const char *folder, bool fresh, uint32_t seed);
const char *characters_picked(int hero); /* "" for nobody else */
/* The tables of sprites need this many more bytes */
#define CHARACTERS_SPRITE_ROOM 4096
/* Put them in the game: into the tables, and their pictures into the pack */
void characters_apply(RandomizerTables *tables);

#ifdef __cplusplus
}
#endif

#endif
