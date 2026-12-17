/* Compatibility probe for the staged Redux data. Never publish these
 * pointers to the running EarthBound session, even on successful parsing. */
#include "sdl2_redux.h"
#include "game/battle.h"
#include "game/inventory.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

enum { ITEMS = 254, ACTIONS = 319, ENEMIES = 231 };

typedef struct {
    uint8_t header[72];
    ItemConfig items[ITEMS];
    BattleAction actions[ACTIONS];
    EnemyData enemies[ENEMIES];
    uint8_t crc[4];
} ReduxTables;
_Static_assert(sizeof(ReduxTables) == 76 + ITEMS * 39 + ACTIONS * 12 + ENEMIES * 94,
               "unexpected Redux stage layout");

static uint32_t le32(const uint8_t *src) {
    uint32_t n;
    memcpy(&n, src, sizeof(n));
    return SDL_SwapLE32(n);
}

static bool rom_pointer(uint32_t address) {
    return !address || (address >= 0xc00000 && address <= 0xffffff);
}

static bool inspect(const ReduxTables *t, bool verbose) {
    static const uint8_t donor[] = {
        0xd6,0x7a,0x8e,0xf3,0x6e,0xf6,0x16,0xbc,0x39,0x30,
        0x6a,0xa1,0xb4,0x86,0xe1,0xbd,0x30,0x47,0x81,0x5a
    };
    const uint8_t *h = t->header;
    if (memcmp(h, "SVRDTB01", 8) || memcmp(h + 8, donor, sizeof donor) ||
        SDL_crc32(0, t, sizeof(*t) - 4) != le32(t->crc))
        return false;
    unsigned items = le32(h + 60), actions = le32(h + 64), enemies = le32(h + 68);
    if (items > ITEMS || actions > ACTIONS || enemies > ENEMIES || !(items | actions | enemies))
        return false;

    unsigned bad_items = 0, bad_enemies = 0, bad_actions = 0, missing = 0;
    for (int i = 0; i < ITEMS; ++i)
        if (SDL_SwapLE16(t->items[i].effect_id) >= ACTIONS ||
            !rom_pointer(SDL_SwapLE32(t->items[i].help_text)))
            ++bad_items;
    for (int i = 0; i < ACTIONS; ++i) {
        uint32_t addr = SDL_SwapLE32(t->actions[i].battle_function_pointer);
        if (!rom_pointer(addr) || !rom_pointer(SDL_SwapLE32(t->actions[i].description_text_pointer)))
            ++bad_actions;
        else if (addr && !battle_has_native_action(addr)) {
            if (verbose) printf("Unmapped action %d at $%06X\n", i, (unsigned)addr);
            ++missing;
        }
    }
    for (int i = 0; i < ENEMIES; ++i) {
        const EnemyData *e = &t->enemies[i];
        bool bad = !rom_pointer(SDL_SwapLE32(e->encounter_text_ptr)) ||
                   !rom_pointer(SDL_SwapLE32(e->death_text_ptr)) ||
                   SDL_SwapLE16(e->final_action) >= ACTIONS;
        for (int j = 0; j < 4; ++j)
            bad |= SDL_SwapLE16(e->actions[j]) >= ACTIONS;
        if (bad) ++bad_enemies;
    }
    if (verbose) {
        printf("Changed rows: items=%u actions=%u enemies=%u\n", items, actions, enemies);
        printf("Invalid rows: items=%u actions=%u enemies=%u. Unmapped actions=%u\n",
               bad_items, bad_actions, bad_enemies, missing);
    }
    return !(bad_items || bad_enemies || bad_actions || missing);
}

bool redux_check_tables(const char *path, bool verbose) {
    SDL_RWops *file = SDL_RWFromFile(path, "rb");
    if (!file) return false;
    ReduxTables *tables = SDL_malloc(sizeof(*tables));
    bool ok = tables && SDL_RWsize(file) == sizeof(*tables) &&
              SDL_RWread(file, tables, sizeof(*tables), 1) == 1 && inspect(tables, verbose);
    SDL_RWclose(file);
    SDL_free(tables);
    return ok;
}
