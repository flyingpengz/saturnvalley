#include "sdl2_enemy_book.h"
#include "sdl2_backups.h"
#include "game/battle.h"
#include "platform/platform.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

#define FIRST_LINE "SaturnValley enemy book 1\n"

static char path[1100]; /* empty: this run keeps no book */

static bool book_path(const GameProfile *of, char *out, size_t size) {
    int n = snprintf(out, size, "%senemies.txt", of->dir);
    return n > 0 && (size_t)n < size;
}

void enemy_book_read(const GameProfile *from, uint16_t counts[ENEMY_BOOK_SIZE]) {
    char name[sizeof(path)];
    memset(counts, 0, ENEMY_BOOK_SIZE * sizeof(*counts));
    FILE *f = book_path(from, name, sizeof(name)) ? fopen(name, "rb") : NULL;
    if (!f)
        return;
    char line[64];
    unsigned id, count;
    if (fgets(line, sizeof(line), f) && !strcmp(line, FIRST_LINE))
        while (fgets(line, sizeof(line), f))
            if (sscanf(line, "%u %u", &id, &count) == 2 && id < ENEMY_BOOK_SIZE)
                counts[id] = (uint16_t)SDL_min(count, ENEMY_BOOK_MAX);
    fclose(f);
}

void enemy_book_init(void) {
#ifndef SV_ISOLATED_TEST
    if (platform_headless) /* scripted battles are not the player's */
        return;
#endif
    if (!book_path(&profile, path, sizeof(path)))
        path[0] = '\0';
    enemy_book_read(&profile, enemy_book);
}

void enemy_book_save(void) {
    if (!enemy_book_changed)
        return;
    enemy_book_changed = false; /* after a failure, the next battle tries again */
    if (!path[0])
        return;
    static char text[sizeof(FIRST_LINE) + ENEMY_BOOK_SIZE * 12];
    size_t used = (size_t)snprintf(text, sizeof(text), "%s", FIRST_LINE);
    for (int id = 0; id < ENEMY_BOOK_SIZE; id++)
        if (enemy_book[id])
            used += (size_t)snprintf(text + used, sizeof(text) - used, "%d %d\n", id, enemy_book[id]);
    if (!save_replace_file(path, text, used))
        SDL_Log("Could not save the enemy book: %s", path);
}

void enemy_book_frame(void) {
    if (!bt.battle_mode_flag)
        enemy_book_save();
}
