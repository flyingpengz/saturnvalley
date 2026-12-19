/*
 * Smooth camera eligibility and party-sprite identification (see
 * smooth_camera.h). Presentation only; nothing here writes game state.
 */
#include "game/smooth_camera.h"

#ifdef EB_SMOOTH_CAMERA

#include "core/mode_stack.h"
#include "game/game_state.h"
#include "game/window.h"
#include "include/binary.h"
#include "include/constants.h"
#include "snes/ppu.h"

#include <string.h>

bool smooth_camera_enabled;
uint8_t smooth_camera_oam_owner[128];
uint8_t smooth_camera_draw_owner;

/* Modes that only put windows over a still overworld (menus, text, the
 * HP/PP display). While these run the camera keeps following the leader, so
 * the scenery keeps its sub-pixel offset instead of snapping back to whole
 * pixels whenever a window opens. Anything else on the stack (battles, fades,
 * doors, teleports, the town map) keeps the stock integer camera. */
static bool window_only_mode(uint8_t mode) {
    switch (mode) {
    case GAME_MODE_PAUSE_MENU:
    case GAME_MODE_SELECTION_MENU:
    case GAME_MODE_TEXT_PROMPT:
    case GAME_MODE_TEXT_DELAY:
    case GAME_MODE_DISPLAY_TEXT:
    case GAME_MODE_HPPP_DISPLAY:
    case GAME_MODE_QUICK_CHECKTALK:
    case GAME_MODE_STATUS_MENU:
    case GAME_MODE_EQUIP_MENU:
    case GAME_MODE_PSI_MENU:
    case GAME_MODE_USE_ITEM:
    case GAME_MODE_TELEPORT_MENU:
    case GAME_MODE_CHAR_SELECT:
    case GAME_MODE_NUMBER_SELECT:
    case GAME_MODE_PROCESS_INTERACTION:
    case GAME_MODE_TEXT_WAIT_FADE:
    case GAME_MODE_HP_ALERT:
    case GAME_MODE_BICYCLE_DISMOUNT: /* stationary message and sprite swap */
    case GAME_MODE_STORE_MENU:
    case GAME_MODE_ESCARGO_MENU:
    case GAME_MODE_TELEPHONE_MENU:
    case GAME_MODE_WAIT_FRAMES:
    case GAME_MODE_WINDOW_BORDER_ANIM:
    case GAME_MODE_DETERMINE_TARGETING: /* overworld "Whom?" for items and PSI */
        return true;
    default:
        return false;
    }
}

bool smooth_camera_prepare(SmoothCameraFrame *f) {
    if (!smooth_camera_enabled)
        return false;

    /* Overworld walking, past boot, with at most menus or text on top. */
    if (g_mode_stack.depth < 1 || g_mode_stack.mode[0] != GAME_MODE_OVERWORLD)
        return false;
    if (g_mode_stack.state[0].overworld.phase >= OWP_BOOT_SETUP)
        return false;
    for (int i = 1; i < g_mode_stack.depth; i++) {
        uint8_t mode = g_mode_stack.mode[i];
        if (window_only_mode(mode))
            continue;

        /* Closing a window presents one or two more frames through shared
         * wait modes. Only accept a leaf wait under a known window, never
         * an overworld event or an actual battle effect. */
        if (i == 1 || i != g_mode_stack.depth - 1)
            return false;
        if (mode == GAME_MODE_ENTITY_FADE_WAIT)
            continue;
        if (mode == GAME_MODE_BATTLE_WAIT) {
            uint8_t kind = g_mode_stack.state[i].battle_wait.kind;
            if (kind == BW_VBLANK || kind == BW_TICK_PRESENT)
                continue;
        }
        return false;
    }
    /* Open windows live on BG3, which the host draws unshifted with the
     * party so text and frames stay pixel-exact. */
    f->windows = g_mode_stack.depth > 1 || any_window_open();
    /* camera_mode 0 = the camera follows the leader (no scripted pan/shake). */
    if (game_state.camera_mode != 0)
        return false;

    /* A plain, fully lit mode-1 overworld frame whose BG1 scroll is the
     * leader-derived camera. Anything else (fades, flashes, mosaic, scripted
     * scroll, battle swirls) keeps the stock integer camera for that frame. */
    if ((ppu.inidisp & 0x80) || (ppu.inidisp & 0x0F) != 0x0F)
        return false;
    if ((ppu.bgmode & BGMODE_MODE_MASK) != 1 || (ppu.mosaic >> MOSAIC_SIZE_SHIFT))
        return false;
    if (ppu.bg_hofs[0] != (uint16_t)(game_state.leader_x_coord - EB_VIEWPORT_CENTER_X) ||
        ppu.bg_vofs[0] != (uint16_t)(game_state.leader_y_coord - EB_VIEWPORT_CENTER_Y))
        return false;

    f->frac_x = game_state.leader_x_frac;
    f->frac_y = game_state.leader_y_frac;
    if (f->frac_x == 0 && f->frac_y == 0)
        return false; /* nothing to shift: the normal pass is already exact */

    /* Party members (followers included) stay fixed on screen; everything
     * else (NPCs, enemies, objects) belongs to the shifted scenery. */
    bool is_party[MAX_ENTITIES];
    memset(is_party, 0, sizeof(is_party));
    int count = game_state.party_count;
    if (count > TOTAL_PARTY_COUNT)
        count = TOTAL_PARTY_COUNT;
    for (int i = 0; i < count; i++) {
        uint16_t slot = read_u16_le(&game_state.party_entity_slots[i * 2]);
        if (slot < MAX_ENTITIES)
            is_party[slot] = true;
    }
    bool have_party = false;
    for (int i = 0; i < MAX_ENTITIES; i++)
        have_party |= is_party[i];
    for (int i = 0; i < 128; i++) {
        uint8_t owner = smooth_camera_oam_owner[i];
        f->party_oam[i] = owner != 0 && is_party[owner - 1];
    }
    /* Keep shifting while the party blinks after a battle: on frames where
     * no party sprite is drawn the scenery must not snap to whole pixels, or
     * the whole screen shakes with the blink. */
    return have_party;
}

#endif /* EB_SMOOTH_CAMERA */
