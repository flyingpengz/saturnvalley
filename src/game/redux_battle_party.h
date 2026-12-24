#ifndef GAME_REDUX_BATTLE_PARTY_H
#define GAME_REDUX_BATTLE_PARTY_H

#include <stdint.h>

/* Redux shows the acting party member standing behind their HP box
 * (redux/m3sprites.ccs, built on Bowspr.ccs) instead of raising the box.
 * Every function here does nothing in EarthBound. */
void redux_battle_party_reset(void);              /* the scene's sprites are gone */
void redux_battle_party_raise(uint16_t slot);     /* this member's turn */
void redux_battle_party_lower(void);
void redux_battle_party_restore(void);            /* a quick state was loaded */
void redux_battle_party_won(void);                /* "YOU WON": all living members */
void redux_battle_party_render(void);             /* once a frame, before the enemies */

#ifdef EB_REWIND
#include "core/state_dump.h"
StateBlock redux_battle_party_block(void);
#endif

#endif
