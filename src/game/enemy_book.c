#include "game/enemy_book.h"

uint16_t enemy_book[ENEMY_BOOK_SIZE];
bool enemy_book_changed;

void enemy_book_beaten(uint16_t enemy_id) {
    if (enemy_id >= ENEMY_BOOK_SIZE || enemy_book[enemy_id] >= ENEMY_BOOK_MAX)
        return;
    enemy_book[enemy_id]++;
    enemy_book_changed = true;
}
