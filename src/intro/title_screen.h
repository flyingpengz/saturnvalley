#ifndef INTRO_TITLE_SCREEN_H
#define INTRO_TITLE_SCREEN_H

#include "core/types.h"
#include <stddef.h>

/* Load title screen graphics into VRAM/CGRAM.
   Ported from LOAD_TITLE_SCREEN_GRAPHICS (C0EBE0.asm) +
   LOAD_TITLE_SCREEN_PALETTE (C0ECB7.asm) */
void load_title_screen_graphics(void);

/* Yield-free one-shot setup for the title screen (PPU/BG/OAM config, graphics
   load, entity wipe, and the non-quick sprite-palette fade prep). Run before
   pushing GAME_MODE_TITLE_SCREEN (init_intro's title scene and CC_1F_41 case 10,
   GAME_MODE_SPECIAL_EVENT). The title screen pops 0 = timed out (attract mode),
   1 = user pressed Start/A/B. Ported from SHOW_TITLE_SCREEN (show_title_screen.asm). */
void title_screen_setup(uint16_t quick_mode);

/* EarthBound's title screen for Redux (qol_original_title). The pictures and
 * scripts come from the player's EarthBound pack: title_original_keep() notes
 * them while that pack is the one ASSET_DATA reads, and they must stay loaded.
 * title_screen_setup() then picks the title to show. */
typedef enum {
    TITLE_GFX, TITLE_ARRANGEMENT, TITLE_LETTERS, TITLE_PALETTE, TITLE_LETTERS_PALETTE,
    TITLE_LETTERS_GLOW, TITLE_LOGO_GLOW, TITLE_SCRIPTS, TITLE_SCRIPT_POINTERS, TITLE_SPRITEMAPS, TITLE_ASSET_COUNT
} TitleAsset;
void title_original_keep(void);
bool title_original_kept(void);
/* An asset of the title being shown */
const uint8_t *title_asset(TitleAsset which, size_t *size);

#endif /* INTRO_TITLE_SCREEN_H */
