#ifndef SDL2_MUSEUM_H
#define SDL2_MUSEUM_H

#include <stdbool.h>
#include "core/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* What the selector's Museum shows. Pictures, enemy names and songs are read
 * from the player's own game pack; nothing here ships with the port. */
typedef enum {
    /* map sprites, sorted by the lists in sdl2_museum.c */
    MUSEUM_PARTY, MUSEUM_PEOPLE, MUSEUM_CREATURES, MUSEUM_OBJECTS,
    MUSEUM_ENEMIES,
    MUSEUM_BOOK, /* the enemies there are to beat, by name */
    MUSEUM_MUSIC, MUSEUM_KINDS,
    /* The selector shows those of sdl2_characters.h and the boss rush's the same way */
    MUSEUM_CHARACTERS = MUSEUM_KINDS, MUSEUM_BOSSES, MUSEUM_ALL_KINDS
} MuseumKind;
#define MUSEUM_SONG_GROUPS 5

typedef struct {
    int width, height;
    uint8_t pixels[128 * 128]; /* row by row, width pixels each; 0 is clear */
    uint16_t palette[16];      /* BGR555 */
} MuseumPicture;

/* A page of the enemy book */
typedef struct {
    int beaten; /* how often; at 0 nobody should see the rest */
    int hp, pp, offense, defense, speed, guts, luck, exp, money;
    char drop[48];     /* empty: it never drops anything */
    int drop_odds;     /* one time in this many */
    char weak[48];     /* what always hits it in full: "Fire, Freeze" */
} MuseumEnemy;

/* Read one game's pack and list what it holds. Another game than the running
 * one is only visited: museum_leave() puts the running game's pack back.
 * Both may move the audio data, so the caller restarts the audio. */
bool museum_visit(bool redux);
void museum_leave(void);
int museum_count(MuseumKind kind);
const char *museum_name(MuseumKind kind, int index);
/* Songs come sorted into groups (0 to MUSEUM_SONG_GROUPS-1), none empty */
int museum_song_group(int index);
const char *museum_song_group_name(int group);
/* The sprite, enemy or song number in the game's data */
int museum_id(MuseumKind kind, int index);
/* Without a visit, for any number. False if nobody named it. name holds 48. */
bool museum_sprite_name(int id, bool redux, char *name);
/* The list a map sprite is on, also without a visit */
MuseumKind museum_sprite_kind(int id, bool redux);
void museum_song_name(int id, bool redux, char *name);
/* facing (0 up, 1 right, 2 down, 3 left) and step (0, 1) only turn map sprites */
bool museum_enemy(int index, MuseumEnemy *out);
/* The first enemy of a battle in the visited game's data. name holds 48. */
bool museum_fight(int group, char *name, MuseumPicture *out);
int museum_beaten(void); /* how many enemies in the book are */
/* An enemy of the book that nobody beat yet comes out all white, to be tinted. */
bool museum_picture(MuseumKind kind, int index, int facing, int step, MuseumPicture *out);

#ifdef __cplusplus
}
#endif

#endif
