/* A second screen shows the menu the game has open as buttons (Android's
 * companion, android_companion.c). A tap becomes a click on the option in the
 * game's own window, so the game's menus decide everything else. */
#include "sdl2_touch_menu.h"
#include <SDL.h>
#include <string.h>
#include "sdl2_input.h"
#include "core/memory.h"
#include "core/mode_stack.h"
#include "game/battle.h"
#include "game/display_text.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/text.h"
#include "game/window.h"
#include "include/pad.h"

enum { HOLD_FRAMES = 20, PICK_FRAMES = 40 };

static TouchMenu shown;
static uint16_t shown_at;
static int pick = -1, pick_frames;

/* The menu that waits for a choice: the topmost mode, below any frame a menu
 * is only waiting for. */
static const ModeState *menu_mode(GameMode *mode) {
    for (int i = g_mode_stack.depth - 1; i > 0; i--) {
        *mode = (GameMode)g_mode_stack.mode[i];
        if (*mode == GAME_MODE_SELECTION_MENU || *mode == GAME_MODE_CHAR_SELECT ||
            *mode == GAME_MODE_BATTLE_ENEMY_SELECT || *mode == GAME_MODE_BATTLE_ROW_SELECT)
            return &g_mode_stack.state[i];
        if (*mode != GAME_MODE_ACTIONSCRIPT_FRAME && *mode != GAME_MODE_WAIT_FRAMES)
            break;
    }
    return NULL;
}

static const ModeState *in_stack(GameMode mode) {
    for (int i = g_mode_stack.depth - 1; i > 0; i--)
        if (g_mode_stack.mode[i] == mode)
            return &g_mode_stack.state[i];
    return NULL;
}

/* A label in this file's letters. */
static void add_text(char *out, const char *in) {
    size_t n = strlen(out);
    for (; *in && n < TOUCH_LABEL_SIZE - 1; in++) {
        const uint8_t eb = ascii_to_eb_char(*in);
        out[n++] = *in == EB_CHAR_EQUIPPED ? TOUCH_EQUIPPED : eb >= 0x50 && eb < 0xAF ? (char)(eb - 0x50 + ' ') : '?';
    }
    out[n] = '\0';
}

/* Text in the game's own encoding, without the spaces around it */
static void add_game_text(char *out, const uint8_t *eb, int size) {
    char text[TOUCH_LABEL_SIZE];
    int n = 0;
    for (int i = 0; i < size && n < TOUCH_LABEL_SIZE - 1 && eb[i]; i++)
        text[n++] = eb_char_to_ascii(eb[i]);
    text[n] = '\0';
    add_text(out, text);
}

static void trim(char *s) {
    size_t n = strlen(s), lead = strspn(s, " ");
    memmove(s, s + lead, n - lead + 1);
    for (n -= lead; n && s[n - 1] == ' ';)
        s[--n] = '\0';
}

/* The Equip menu prints what is worn beside its options */
static void add_worn(char *label, int slot) {
    const ModeState *ms = in_stack(GAME_MODE_EQUIP_MENU);
    const int who = ms ? ms->equip_menu.equip_char : 0;
    if (who < 1 || who > 4 || slot < 1 || slot > EQUIP_COUNT)
        return;
    const uint8_t at = party_characters[who - 1].equipment[slot - 1];
    const ItemConfig *item = at ? get_item_entry(party_characters[who - 1].items[at - 1]) : NULL;
    trim(label);
    add_text(label, ": ");
    if (item)
        add_game_text(label, item->name, ITEM_NAME_LEN);
    else
        add_text(label, "-");
}

static void read_list(TouchMenu *m, const WindowInfo *w, const SelectionMenuState *st) {
    m->kind = TOUCH_LIST;
    m->can_cancel = st->allow_cancel != 0;
    const bool psi = w->cursor_move_callback_id == CURSOR_CB_PSI_TARGET_COST ||
                     w->cursor_move_callback_id == CURSOR_CB_PSI_DESCRIPTION;
    for (int i = 0; i < w->menu_count && m->count < TOUCH_MENU_ITEMS; i++) {
        const MenuItem *item = window_menu_item((WindowInfo *)w, (uint16_t)i);
        if (item->page && item->page != w->menu_page_number)
            continue;
        if (i == w->current_option)
            m->current = m->count;
        char *label = m->label[m->count];
        if (psi) { /* the options are only the levels, after a name printed once */
            char name[32];
            get_psi_name_label(item->userdata, name, sizeof(name));
            add_text(label, name);
        }
        add_text(label, item->label);
        if (w->id == WINDOW_EQUIP_MENU)
            add_worn(label, item->userdata);
        trim(label);
        m->option[m->count++] = (uint8_t)i;
    }
}

static void read_foes(TouchMenu *m, const BattleEnemySelectState *st) {
    m->kind = TOUCH_FOE;
    m->can_cancel = st->allow_cancel != 0;
    for (int row = 1; row >= 0; row--) /* as they stand on screen */
        for (int i = 0; i < 16 && m->count < TOUCH_MENU_ITEMS; i++) {
            uint8_t name[ENEMY_NAME_SIZE + 4];
            if (!battle_target_name((uint16_t)row, (uint16_t)i, st->action_param, name, sizeof(name)))
                continue;
            if (row == st->current_row && i == st->current_enemy)
                m->current = m->count;
            add_game_text(m->label[m->count], name, sizeof(name));
            m->option[m->count++] = (uint8_t)(row << 4 | i);
        }
}

static void read_rows(TouchMenu *m, const BattleRowSelectState *st) {
    m->kind = TOUCH_FOE;
    m->can_cancel = st->allow_cancel != 0;
    for (int row = 1; row >= 0; row--) {
        if (!(row ? bt.num_battlers_in_back_row : bt.num_battlers_in_front_row))
            continue;
        if (row == st->current_row)
            m->current = m->count;
        add_text(m->label[m->count], row ? "Back row" : "Front row");
        m->option[m->count++] = (uint8_t)(row << 4);
    }
}

static void read_who(TouchMenu *m, const CharSelectState *st) {
    m->kind = TOUCH_WHO;
    m->can_cancel = st->allow_cancel == 1;
    const int party = SDL_min(4, game_state.player_controlled_party_count & 0xFF);
    for (int i = 0; i < party; i++) {
        const int id = game_state.party_members[i];
        if (st->check_valid_id != CS_CHECKVALID_NONE && !cs_invoke_check_valid(st->check_valid_id, (uint16_t)id))
            continue;
        if (i == st->current_index)
            m->current = m->count;
        char name[16] = "";
        if (id >= 1 && id <= 4)
            character_name_ascii((uint16_t)(id - 1), name);
        add_text(m->label[m->count], name);
        m->option[m->count++] = (uint8_t)i;
    }
}

/* Whether the menu will look at a click this frame */
static bool listening(const ModeState *ms, GameMode mode) {
    if (mode == GAME_MODE_BATTLE_ENEMY_SELECT)
        return ms->battle_enemy_select.phase == ET_INPUT && !ms->battle_enemy_select.flush;
    if (mode == GAME_MODE_BATTLE_ROW_SELECT)
        return ms->battle_row_select.phase == BR_INPUT && !ms->battle_row_select.flush;
    if (mode == GAME_MODE_CHAR_SELECT)
        return ms->char_select.phase == CSP_INPUT && !ms->char_select.resume && !ms->char_select.cs_flush;
    return ms->selection_menu.phase == SM_MAIN && ms->selection_menu.primed == 1 && !ms->selection_menu.sm_flush;
}

const TouchMenu *touch_menu_update(void) {
    TouchMenu now;
    memset(&now, 0, sizeof(now));
    GameMode mode;
    const bool playing = g_mode_stack.depth > 1 && g_mode_stack.mode[0] == GAME_MODE_OVERWORLD;
    const ModeState *ms = playing ? menu_mode(&mode) : NULL;
    if (ms && mode == GAME_MODE_CHAR_SELECT) {
        read_who(&now, &ms->char_select);
    } else if (ms && mode == GAME_MODE_BATTLE_ENEMY_SELECT) {
        read_foes(&now, &ms->battle_enemy_select);
    } else if (ms && mode == GAME_MODE_BATTLE_ROW_SELECT) {
        read_rows(&now, &ms->battle_row_select);
    } else if (ms && ms->selection_menu.phase != SM_SETUP) {
        const WindowInfo *w = get_window(ms->selection_menu.menu_window);
        if (w && w->menu_count) {
            char title[TOUCH_LABEL_SIZE] = "";
            add_text(title, w->title);
            SDL_strlcpy(now.title, title, sizeof(now.title));
            read_list(&now, w, &ms->selection_menu);
        }
    }
    if (!now.kind && playing) {
        if (shown.kind && shown.kind != TOUCH_TEXT && (uint16_t)(core.frame_counter - shown_at) < HOLD_FRAMES)
            return &shown;
        if (in_stack(GAME_MODE_DISPLAY_TEXT))
            now.kind = TOUCH_TEXT;
    }
    shown_at = (uint16_t)core.frame_counter;
    shown = now;
    return &shown;
}

void touch_menu_pick(int item) {
    pick = item;
    pick_frames = PICK_FRAMES;
}

uint16_t touch_menu_apply(void) {
    if (pick < 0)
        return 0;
    if (!pick_frames--) {
        pick = -1;
        return 0;
    }
    GameMode mode = GAME_MODE_NONE;
    const ModeState *ms = g_mode_stack.depth > 1 ? menu_mode(&mode) : NULL;
    int x, y;
    if (pick == TOUCH_MENU_NEXT) {
        pick = -1;
        if (!ms)
            platform_input_mouse_inject(-1, -1, true); /* any click moves text along */
        return 0;
    }
    if (!ms || !listening(ms, mode))
        return 0;
    const int item = pick;
    pick = -1;
    if (item == TOUCH_MENU_BACK)
        return shown.can_cancel ? PAD_B : 0;
    if (item >= shown.count)
        return 0;
    const int option = shown.option[item], row = option >> 4;
    bool found = false;
    if (mode == GAME_MODE_CHAR_SELECT) {
        found = hppp_slot_point(option, &x, &y);
    } else if (mode == GAME_MODE_BATTLE_ENEMY_SELECT) {
        found = battle_target_point((uint16_t)row, option & 15, ms->battle_enemy_select.action_param, &x, &y);
    } else if (mode == GAME_MODE_BATTLE_ROW_SELECT) {
        for (uint16_t i = 0; i < 16 && !found; i++)
            found = battle_target_point((uint16_t)row, i, 0xFFFF, &x, &y);
    } else {
        found = menu_option_point(get_window(ms->selection_menu.menu_window), option, &x, &y);
    }
    if (found)
        platform_input_mouse_inject(x, y, true);
    return 0;
}
