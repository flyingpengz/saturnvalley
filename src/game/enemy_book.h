#ifndef GAME_ENEMY_BOOK_H
#define GAME_ENEMY_BOOK_H

#include <stdbool.h>
#include "core/types.h"

/* How often each enemy was beaten, by its number in the enemy table, for the
 * Museum's enemy book. It belongs to the player and not to a save file: save
 * files, savestates and rewind leave it alone. The platform keeps it. */
#define ENEMY_BOOK_SIZE 256
#define ENEMY_BOOK_MAX 9999
extern uint16_t enemy_book[ENEMY_BOOK_SIZE];
extern bool enemy_book_changed;

void enemy_book_beaten(uint16_t enemy_id);

#endif
