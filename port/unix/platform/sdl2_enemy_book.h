#ifndef SDL2_ENEMY_BOOK_H
#define SDL2_ENEMY_BOOK_H

#include "game/enemy_book.h"
#include "sdl2_profile.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The enemies beaten in each game, in enemies.txt in that game's folder: every
 * save file and randomizer adventure of a game shares one book. */
void enemy_book_read(const GameProfile *from, uint16_t counts[ENEMY_BOOK_SIZE]);
/* Load the running game's book */
void enemy_book_init(void);
/* Once a frame: save it after a battle that changed it */
void enemy_book_frame(void);
/* Save it now if it changed */
void enemy_book_save(void);

#ifdef __cplusplus
}
#endif

#endif
