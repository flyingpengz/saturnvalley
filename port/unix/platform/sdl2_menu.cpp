/* In-game settings menu, drawn with Dear ImGui (vendor/imgui) on the port's
 * SDL_Renderer. See sdl2_menu.h. The menu lists the options of the settings
 * registry (sdl2_settings.h) by tab, so a new option only needs a registry
 * entry to appear here. */

#include "sdl2_menu.h"
#include <sys/stat.h>
#include <ctime>
#include <utility>
extern "C" void platform_savestate_set_path(const char *prefix);

extern "C" {
#include "sdl2_screenshot.h"
#include "sdl2_settings.h"
#include "sdl2_profile.h"
#include "sdl2_randomizer.h"
#include "sdl2_boss_rush.h"
#include "sdl2_mods.h"
#include "sdl2_bindings.h"
#include "sdl2_input.h"
#include "sdl2_video.h"
#include "core/types.h"
#include "platform/platform.h"
#include "core/viewport.h"
#include "game/text.h"
#include "game/audio.h"
#include "game/boss_rush.h"
#include "game/cheats.h"
#include "music_generated.h"
#include "sdl2_audio.h"
#include "sdl2_portrait.h"
#include "sdl2_characters.h"
#include "sdl2_museum.h"
#include "sdl2_backups.h"
#include "sdl2_autosave.h"
#include "sdl2_update.h"
#include "sdl2_achievements.h"
#include "sdl2_version.h"
#include "core/rewind.h"
extern "C" {
#include "game_main.h"
}
}

#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"

#include <stdio.h>

static SDL_Window *menu_window;
static SDL_Renderer *menu_renderer;
static bool ready;
static bool menu_open;
static bool restart_requested;

bool menu_restart_requested(void) { return restart_requested; }
void menu_leave_game(void) {
    restart_requested = !platform_headless && SDL_setenv("SATURNVALLEY_SELECT_ONCE", "1", 1) == 0;
    platform_request_quit();
}
static bool focus_on_open;
static bool close_requested; /* the pad's Back on the menu itself */
/* The pointer is in use in the menu: false once a pad button or stick is used
 * (the pointer hides and stops hovering items), true again when the mouse
 * moves or clicks. */
static bool pointer_active = true;
static Uint32 hint_until;      /* SDL_GetTicks() deadline of the first-launch hint */
static float applied_scale;
static ImGuiStyle base_style;

static const char *const tabs[] = {
    "Video", "Audio", "Controls", "Enhancements", "Cheats",
#if defined(EB_RUNTIME_ASSETS) && !defined(SV_ANDROID_MENU)
    "Mods",
#endif
    "Saves", "More",
};
static int current_tab;
static int confirm_slot, pending_slot, finished_slot;
static bool confirm_load;
static bool picking_item, focus_picker, focus_give_row; /* Cheats > Give item */
static void item_picker_close(void);
static bool setting_level, focus_level, focus_level_row; /* Cheats > Set level */
static bool party_healed; /* since the menu opened */
static void level_page_close(void);
static bool choosing_effects, focus_effects, focus_effects_row; /* Video > Screen effects */
static void effects_page_close(void);
static bool picking_backup, focus_backups, focus_backups_row; /* Saves > Save backups */
static void backups_close(void);
static bool changing_buttons, focus_buttons, focus_buttons_row; /* Controls > Change buttons */
static void buttons_close(void);
static bool seeing_achievements, focus_achievements, focus_achievements_row, focus_sign_out; /* More > Achievements */
static void achievements_close(void);
static bool enter_page;   /* put the cursor on the page's first row */
static bool focus_tabs;   /* put it back on the open tab */
static bool tabs_focused; /* it is in the list of tabs */
static bool narrow, page_open; /* a narrow window shows the tabs or a page, not both */
enum { PAGE_ROWS = 8 }; /* every page is this tall, so the menu never jumps */

/* What the line at the bottom of the menu says about the row the cursor is on */
static const char **page_help;

static void row_help(const char *text) {
    if (page_help && text && ImGui::IsItemHovered())
        *page_help = text;
}

/* ---- EarthBound window colours ----
 * The menu uses the colours of the game's text windows for the current
 * flavour: light (border, text), shadow (inner line, dim text) and background.
 * The game side reads them from the window palette, so a different flavour in
 * the game also changes the menu. */
struct MenuTheme {
    ImVec4 light, shadow, bg;
};

static ImVec4 bgr555_to_float(uint16_t c) {
    float r = (float)((BGR555_R(c) << 3) | (BGR555_R(c) >> 2)) / 255.0f;
    float g = (float)((BGR555_G(c) << 3) | (BGR555_G(c) >> 2)) / 255.0f;
    float b = (float)((BGR555_B(c) << 3) | (BGR555_B(c) >> 2)) / 255.0f;
    return ImVec4(r, g, b, 1.0f);
}

static ImVec4 mix(ImVec4 a, ImVec4 b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, 1.0f);
}

static MenuTheme menu_theme(void) {
    uint16_t c[3] = {0x7BDE, 0x4A51, 0x0842}; /* Plain: white, grey, near-black */
    text_window_colours(c);
    MenuTheme t;
    t.light = bgr555_to_float(c[0]);
    t.shadow = bgr555_to_float(c[1]);
    t.bg = bgr555_to_float(c[2]);
    return t;
}

/* Paints the ImGui style in the window colours. Called each frame because the
 * flavour can change while the game runs. */
static void apply_theme(void) {
    ImGuiStyle &s = ImGui::GetStyle();
    ImVec4 *c = s.Colors;
    ImVec4 clear(0, 0, 0, 0);
    MenuTheme t = menu_theme();
    ImVec4 dim = mix(t.bg, t.shadow, 0.5f);
    c[ImGuiCol_Text] = t.light;
    c[ImGuiCol_TextDisabled] = t.shadow;
    c[ImGuiCol_WindowBg] = t.bg;
    c[ImGuiCol_ChildBg] = clear;
    c[ImGuiCol_PopupBg] = t.bg;
    c[ImGuiCol_Border] = t.shadow;
    c[ImGuiCol_BorderShadow] = clear;
    c[ImGuiCol_FrameBg] = mix(t.bg, t.shadow, 0.16f);
    c[ImGuiCol_FrameBgHovered] = dim;
    c[ImGuiCol_FrameBgActive] = t.shadow;
    c[ImGuiCol_TitleBg] = t.bg;
    c[ImGuiCol_TitleBgActive] = t.bg;
    c[ImGuiCol_TitleBgCollapsed] = t.bg;
    c[ImGuiCol_MenuBarBg] = t.bg;
    c[ImGuiCol_ScrollbarBg] = t.bg;
    c[ImGuiCol_ScrollbarGrab] = t.shadow;
    c[ImGuiCol_ScrollbarGrabHovered] = t.light;
    c[ImGuiCol_ScrollbarGrabActive] = t.light;
    c[ImGuiCol_Button] = clear;
    c[ImGuiCol_ButtonHovered] = dim;
    c[ImGuiCol_ButtonActive] = t.shadow;
    c[ImGuiCol_Header] = clear; /* the triangle cursor marks the selected tab */
    c[ImGuiCol_HeaderHovered] = dim;
    c[ImGuiCol_HeaderActive] = t.shadow;
    c[ImGuiCol_Separator] = t.shadow;
    c[ImGuiCol_SeparatorHovered] = t.light;
    c[ImGuiCol_SeparatorActive] = t.light;
    c[ImGuiCol_ResizeGrip] = clear;
    c[ImGuiCol_TableHeaderBg] = t.bg;
    c[ImGuiCol_TableBorderStrong] = t.shadow;
    c[ImGuiCol_TableBorderLight] = dim;
    c[ImGuiCol_TableRowBg] = clear;
    c[ImGuiCol_TableRowBgAlt] = clear;
    c[ImGuiCol_NavCursor] = clear;
}

/* Mirror the same three tiles as render_window_frame. Stretch the uniform
 * middle strips so the outer corners always land on whole pixels. */
static void draw_window_frame(ImDrawList *dl, ImVec2 a, ImVec2 b, float scale, float light = 1) {
    MenuTheme t = menu_theme();
    t.light = mix(t.bg, t.light, light);
    t.shadow = mix(t.bg, t.shadow, light);
    ImU32 colors[] = {0, ImGui::GetColorU32(t.light), ImGui::GetColorU32(t.shadow),
                      ImGui::GetColorU32(t.bg)};
    const uint8_t *tiles = text_window_border_tiles();
    float u = SDL_floorf(2 * scale + 0.5f);
    dl->PushClipRect(a, b, false);
    if (!tiles) {
        dl->AddRectFilled(a, b, colors[3]);
        dl->AddRect(a, b, colors[1]);
    } else {
        dl->AddRectFilled(ImVec2(a.x + 8*u, a.y + 8*u), ImVec2(b.x - 8*u, b.y - 8*u), colors[3]);
        for (int y = 0; y < 17; ++y) {
            for (int x = 0; x < 17; ++x) {
                if (x == 8 && y == 8)
                    continue;
                int tile = x == 8 ? 1 : y == 8 ? 2 : 0;
                int row = y > 8 ? 16 - y : y % 8;
                int bit = x > 8 ? x - 9 : 7 - x % 8;
                const uint8_t *planes = tiles + tile * 16 + row * 2;
                int ink = ((planes[0] >> bit) & 1) | (((planes[1] >> bit) & 1) << 1);
                if (!ink)
                    continue;
                float left = x <= 8 ? a.x + x*u : b.x - (17-x)*u;
                float top = y <= 8 ? a.y + y*u : b.y - (17-y)*u;
                dl->AddRectFilled(ImVec2(left, top),
                                  ImVec2(x == 8 ? b.x - 8*u : left + u,
                                         y == 8 ? b.y - 8*u : top + u), colors[ink]);
            }
        }
    }
    dl->PopClipRect();
}

/* Use the selection menu's two frames at ten 60 Hz ticks per frame.
 * The game clock is paused while settings are open. */
static void draw_game_arrow(ImDrawList *dl, ImVec2 pos, float u, ImU32 light, ImU32 shadow, bool still) {
    const uint8_t *tiles = text_window_cursor_tiles(still || ((uint64_t)SDL_GetTicks() * 6 / 1000) % 2);
    if (!tiles)
        return;
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 8; ++x) {
            int bit = 7 - x;
            int ink = ((tiles[2*y] >> bit) & 1) | (((tiles[2*y+1] >> bit) & 1) << 1);
            if (ink == 1 || ink == 2)
                dl->AddRectFilled(ImVec2(pos.x + x*u, pos.y + y*u),
                                  ImVec2(pos.x + (x+1)*u, pos.y + (y+1)*u), ink == 1 ? light : shadow);
        }
    }
}

static void draw_cursor(ImVec2 pos) {
    /* Inside a child list (Enhancements, key bindings) the arrow sits left
     * of the child's edge: widen the clip so it isn't cut off. */
    ImDrawList *dl = ImGui::GetWindowDrawList();
    float fs = ImGui::GetFontSize();
    dl->PushClipRect(ImVec2(pos.x - fs, pos.y - fs), ImVec2(pos.x + 2 * fs, pos.y + 2 * fs), false);
    draw_game_arrow(dl, pos, fs / 16,
                    ImGui::GetColorU32(ImGuiCol_Text), ImGui::GetColorU32(ImGuiCol_TextDisabled), false);
    dl->PopClipRect();
}

static bool cursor_drawn;

static void focus_row(void);

static void item_cursor(bool inside = false) {
    if (enter_page && !(ImGui::GetItemFlags() & ImGuiItemFlags_Disabled)) {
        enter_page = false;
        focus_row();
    }
    // IsItemHovered follows keyboard/pad focus until the mouse moves.
    if (cursor_drawn || (!ImGui::IsItemHovered() && !ImGui::IsItemActive()))
        return;
    cursor_drawn = true;
    ImVec2 a = ImGui::GetItemRectMin();
    float fs = ImGui::GetFontSize();
    draw_cursor(ImVec2(a.x + (inside ? 0 : -0.6f * fs),
                       a.y + (ImGui::GetItemRectSize().y - fs) * 0.5f));
}

/* ---- Rebinding: the next key or pad button goes to (capture_action, slot) */
enum { SLOT_KEY1, SLOT_KEY2, SLOT_PAD };
static int capture_action = -1;
static int capture_slot;
static Uint32 capture_started;
static bool pad_nav_suspended; /* pad navigation off while a pad button is captured */
static char capture_note[96];  /* why a capture ended without a binding */

static void capture_begin(int action, int slot) {
    capture_action = action;
    capture_slot = slot;
    capture_started = SDL_GetTicks();
    capture_note[0] = 0;
}

static void capture_end(void) {
    capture_action = -1;
}

/* Which pad buttons are held, on any pad (bit per SDL button; bits 62/63
 * the triggers) */
static uint64_t pad_held_mask(void) {
    uint64_t mask = 0;
    /* SDL keeps the state of every open pad: ask each instance */
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        SDL_GameController *pad = SDL_GameControllerFromInstanceID(id);
        if (!pad)
            continue;
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX && b < 62; b++)
            if (SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)b))
                mask |= (uint64_t)1 << b;
        if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000)
            mask |= (uint64_t)1 << 62;
        if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000)
            mask |= (uint64_t)1 << 63;
    }
    return mask;
}

/* Pad navigation waits for the buttons held when it was suspended (the press
 * that opened the menu or was just bound) to be let go. Only those buttons,
 * and at most 1.5 s, so a pad that reports a button stuck down never locks
 * the menu. */
static uint64_t suspend_mask;
static Uint32 suspend_started;

static void suspend_pad_nav(void) {
    suspend_mask = pad_held_mask();
    suspend_started = SDL_GetTicks();
}

static bool suspend_held(void) {
    if (SDL_TICKS_PASSED(SDL_GetTicks(), suspend_started + 1500))
        return false;
    return (pad_held_mask() & suspend_mask) != 0;
}

/* An event while capturing: bind it, or cancel (Esc), or clear (Backspace /
 * Delete). Returns whether the event was used. */
static bool capture_event(const SDL_Event *e) {
    if (capture_action < 0)
        return false;
    InputAction a = (InputAction)capture_action;
    if (e->type == SDL_KEYDOWN) {
        if (e->key.repeat)
            return true;
        SDL_Scancode sc = e->key.keysym.scancode;
        bool menu_key = bindings_key_reserved(sc);
        if (sc == SDL_SCANCODE_ESCAPE) {
            capture_end();
        } else if (sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE) {
            if (a == ACT_MENU && capture_slot != SLOT_PAD &&
                bindings_key(ACT_MENU, 1 - capture_slot) == SDL_SCANCODE_UNKNOWN) {
                snprintf(capture_note, sizeof(capture_note), "Bind another settings key before clearing this one.");
                capture_end();
                return true;
            }
            if (capture_slot == SLOT_PAD)
                bindings_set_pad(a, PADIN_NONE);
            else
                bindings_set_key(a, capture_slot, SDL_SCANCODE_UNKNOWN);
            settings_save();
            capture_end();
        } else if (menu_key && a != ACT_MENU) {
            /* A key that opens the menu stays with it (and closes the capture
             * instead of the menu) */
            snprintf(capture_note, sizeof(capture_note),
                     "%s opens the settings menu. Pick another %s.",
                     bindings_key_name(sc), capture_slot == SLOT_PAD ? "controller button" : "key");
            capture_end();
        } else if (capture_slot != SLOT_PAD) {
            bindings_set_key(a, capture_slot, sc);
            settings_save();
            capture_end();
        } else {
            snprintf(capture_note, sizeof(capture_note),
                     "Press a controller button, or Esc to cancel.");
        }
        return true;
    }
    if (e->type == SDL_KEYUP || e->type == SDL_TEXTINPUT)
        return true;
    if (capture_slot != SLOT_PAD)
        return false;
    int padin = PADIN_NONE;
    SDL_JoystickID which = 0;
    if (e->type == SDL_CONTROLLERBUTTONDOWN) {
        padin = e->cbutton.button;
        which = e->cbutton.which;
    } else if (e->type == SDL_CONTROLLERAXISMOTION && e->caxis.value > 24000 &&
               (e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ||
                e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)) {
        bindings_set_pad(a, e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? PADIN_LEFT_TRIGGER
                                                                             : PADIN_RIGHT_TRIGGER);
        settings_save();
        capture_end();
        return true;
    } else {
        return e->type == SDL_CONTROLLERBUTTONUP || e->type == SDL_CONTROLLERAXISMOTION;
    }
    SDL_GameController *pad = SDL_GameControllerFromInstanceID(which);
    bindings_set_pad(a, bindings_pad_input_from_sdl(padin, pad ? bindings_pad_style(pad) : PADSTYLE_XBOX));
    settings_save();
    capture_end();
    return true;
}

/* ---- Glyphs: button prompts drawn as small shapes ---- */

/* The glyph style prompts use now: the setting, or the last device used */
static GlyphStyle current_glyphs(void) {
    int g = settings_get(SETTING_GLYPHS);
    if (g != GLYPHS_AUTO)
        return (GlyphStyle)g;
    if (input_last_device() == INPUT_DEVICE_KEYBOARD)
        return GLYPHS_KEYBOARD;
    switch (input_last_pad_style()) {
    case PADSTYLE_PLAYSTATION: return GLYPHS_PLAYSTATION;
    case PADSTYLE_NINTENDO: return GLYPHS_NINTENDO;
    default: return GLYPHS_XBOX;
    }
}

static PadStyle pad_style_of(GlyphStyle g) {
    return g == GLYPHS_PLAYSTATION ? PADSTYLE_PLAYSTATION : g == GLYPHS_NINTENDO ? PADSTYLE_NINTENDO : PADSTYLE_XBOX;
}

/* Draws a key cap with `name` centred on the text line at `cur` (keyboard
 * prompts). Does not move the ImGui cursor; returns the size it takes. */
static ImVec2 draw_key_glyph(ImDrawList *dl, ImVec2 cur, const char *name) {
    float fs = ImGui::GetFontSize();
    ImVec2 ts = ImGui::CalcTextSize(name);
    float w = ts.x + fs * 0.7f, h = fs * 1.12f;
    if (w < h) w = h;
    ImVec2 p = cur;
    p.y -= (h - ImGui::GetTextLineHeight()) * 0.5f;
    dl->AddRectFilled(ImVec2(p.x, p.y + fs * 0.08f), ImVec2(p.x + w, p.y + h), IM_COL32(120, 120, 135, 255), fs * 0.2f);
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h - fs * 0.12f), IM_COL32(228, 228, 236, 255), fs * 0.2f);
    dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - fs * 0.12f - ts.y) * 0.5f), IM_COL32(30, 30, 40, 255), name);
    return ImVec2(w, ImGui::GetTextLineHeight());
}

static void glyph_key(const char *name) {
    ImGui::Dummy(draw_key_glyph(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), name));
}

/* Draws pad input `padin` (label space) at `cur`, in the style's look. Does
 * not move the ImGui cursor; returns the size it takes. */
static ImVec2 draw_pad_glyph(ImDrawList *dl, ImVec2 cur, int padin, PadStyle style) {
    float fs = ImGui::GetFontSize();
    float h = fs * 1.12f;
    ImVec2 p = cur;
    p.y -= (h - ImGui::GetTextLineHeight()) * 0.5f;
    int face = padin == SDL_CONTROLLER_BUTTON_A ? 0 : padin == SDL_CONTROLLER_BUTTON_B ? 1
             : padin == SDL_CONTROLLER_BUTTON_X ? 2 : padin == SDL_CONTROLLER_BUTTON_Y ? 3 : -1;
    if (face >= 0) {
        ImVec2 c(p.x + h * 0.5f, p.y + h * 0.5f);
        float r = h * 0.5f;
        if (style == PADSTYLE_PLAYSTATION) {
            static const ImU32 col[4] = {IM_COL32(124, 170, 240, 255), IM_COL32(240, 96, 96, 255),
                                         IM_COL32(230, 140, 210, 255), IM_COL32(80, 210, 175, 255)};
            dl->AddCircleFilled(c, r, IM_COL32(38, 38, 48, 255));
            float s = r * 0.45f, t = fs * 0.12f;
            switch (face) {
            case 0:
                dl->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), col[0], t);
                dl->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x + s, c.y - s), col[0], t);
                break;
            case 1: dl->AddCircle(c, s, col[1], 0, t); break;
            case 2: dl->AddRect(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), col[2], 0.0f, t, ImDrawFlags_None); break;
            default:
                dl->AddTriangle(ImVec2(c.x, c.y - s), ImVec2(c.x + s, c.y + s * 0.75f),
                                ImVec2(c.x - s, c.y + s * 0.75f), col[3], t);
                break;
            }
        } else {
            static const ImU32 xbox[4] = {IM_COL32(96, 176, 72, 255), IM_COL32(214, 64, 64, 255),
                                          IM_COL32(64, 120, 214, 255), IM_COL32(232, 188, 40, 255)};
            ImU32 bg = style == PADSTYLE_XBOX ? xbox[face] : IM_COL32(60, 60, 68, 255);
            dl->AddCircleFilled(c, r, bg);
            const char *name = bindings_pad_input_name(padin, style);
            ImVec2 ts = ImGui::CalcTextSize(name);
            dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), IM_COL32(255, 255, 255, 255), name);
        }
        return ImVec2(h, ImGui::GetTextLineHeight());
    }
    /* Shoulders, triggers, menu buttons, d-pad: a dark pill with the name */
    const char *name = bindings_pad_input_name(padin, style);
    ImVec2 ts = ImGui::CalcTextSize(name);
    float w = ts.x + fs * 0.8f;
    if (w < h) w = h;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(60, 60, 68, 255), h * 0.5f);
    dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f), IM_COL32(255, 255, 255, 255), name);
    return ImVec2(w, ImGui::GetTextLineHeight());
}

static void glyph_pad(int padin, PadStyle style) {
    ImGui::Dummy(draw_pad_glyph(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), padin, style));
}

/* The prompt for an action in the current glyph style; false if unbound */
static bool glyph_action(InputAction a) {
    GlyphStyle g = current_glyphs();
    if (g == GLYPHS_KEYBOARD) {
        for (int s = 0; s < BIND_KEYS; s++) {
            SDL_Scancode sc = bindings_key(a, s);
            if (sc != SDL_SCANCODE_UNKNOWN) {
                glyph_key(bindings_key_name(sc));
                return true;
            }
        }
        return false;
    }
    int padin = bindings_pad(a);
    if (padin == PADIN_NONE)
        return false;
    glyph_pad(padin, pad_style_of(g));
    return true;
}

/* "Open/close the menu": the bound key, or Guide on a pad */
static void glyph_menu_toggle(void) {
    GlyphStyle g = current_glyphs();
    if (g == GLYPHS_KEYBOARD || !glyph_action(ACT_MENU)) {
        if (g == GLYPHS_KEYBOARD) {
            if (!glyph_action(ACT_MENU))
                glyph_key("F1");
        } else {
            glyph_pad(SDL_CONTROLLER_BUTTON_GUIDE, pad_style_of(g));
        }
    }
}

/* One cell of the Controls table: a button showing the binding; click to rebind */
static void binding_cell(int action, int slot, float width) {
    ImGui::PushID(action * 4 + slot);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool capturing = capture_action == action && capture_slot == slot;
    const char *label = "";
    if (slot != SLOT_PAD)
        label = bindings_key_name(bindings_key((InputAction)action, slot));
    if (ImGui::Button(capturing ? "##cap" : "##cell", ImVec2(width, 0)))
        capture_begin(action, slot);
    item_cursor(true);
    row_help(slot == SLOT_PAD ? "Pick it, then press a controller button. Backspace clears it, Esc cancels."
                              : "Pick it, then press a key. Backspace clears it, Esc cancels.");
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 size = ImGui::GetItemRectSize();
    ImVec2 cell_pos(pos.x + ImGui::GetFontSize() * 0.55f, pos.y + ImGui::GetStyle().FramePadding.y);
    dl->PushClipRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), true);
    if (capturing) {
        const char *t = slot == SLOT_PAD ? "Button?" : "Key?";
        ImVec2 ts = ImGui::CalcTextSize(t);
        dl->AddText(ImVec2(pos.x + (size.x - ts.x) * 0.5f, pos.y + (size.y - ts.y) * 0.5f),
                    ImGui::GetColorU32(ImGuiCol_Text), t);
    } else if (slot != SLOT_PAD) {
        if (*label)
            draw_key_glyph(dl, cell_pos, label);
        else
            dl->AddText(cell_pos, ImGui::GetColorU32(ImGuiCol_TextDisabled), "---");
    } else {
        int padin = bindings_pad((InputAction)action);
        if (padin != PADIN_NONE) {
            GlyphStyle g = current_glyphs();
            PadStyle ps = g == GLYPHS_KEYBOARD ? input_last_pad_style() : pad_style_of(g);
            draw_pad_glyph(dl, cell_pos, padin, ps);
        } else {
            dl->AddText(cell_pos, ImGui::GetColorU32(ImGuiCol_TextDisabled), "---");
        }
    }
    dl->PopClipRect();
    ImGui::PopID();
}

/* The settings menu in letter heights, with its two lines of help */
enum { MENU_WIDTH = 29, MENU_HEIGHT = 16 };

/* Text and widgets scale with the window height (1.0 at 720 lines), so the
 * menu is the same size on screen in a window and in fullscreen. */
static void update_scale(void) {
    int w = 0, h = 0;
    /* ImGui lays out in window units and scales up to a high-DPI display itself */
    SDL_GetWindowSize(menu_window, &w, &h);
    float scale = h > 0 ? (float)h / 720.0f : 1.0f;
    scale = SDL_min(scale, (float)w / 768);
    if (scale < 0.5f) scale = 0.5f;
    if (scale > 4.0f) scale = 4.0f;
    scale = (float)(int)(scale * 4.0f + 0.5f) / 4.0f; /* steps of 0.25: crisp text */
#ifdef SV_ANDROID_MENU
    /* A small screen: as big as the whole menu fits, in whole pixels */
    scale = (float)SDL_clamp(SDL_min(w / (16 * MENU_WIDTH), h / (16 * MENU_HEIGHT)), 1, 8) / 2;
#endif
    if (scale == applied_scale)
        return;
    ImGuiStyle &style = ImGui::GetStyle();
    style = base_style;
    style.ScaleAllSizes(scale);
    style.FontScaleMain = scale;
    applied_scale = scale;
}

static void set_style(void) {
    ImGui::StyleColorsLight(); /* neutral base; apply_theme() sets the window colours */
    ImGuiStyle &s = ImGui::GetStyle();
    s.FontSizeBase = 32;
    s.WindowRounding = 8.0f;
    s.ChildRounding = 0.0f;
    s.FrameRounding = 2.0f;
    s.GrabRounding = 2.0f;
    s.PopupRounding = 4.0f;
    s.ScrollbarRounding = 2.0f;
    s.TabRounding = 0.0f;
    s.WindowPadding = ImVec2(40, 20);
    s.FramePadding = ImVec2(6, 3);
    s.ItemSpacing = ImVec2(10, 4);
    s.WindowBorderSize = 0.0f; /* the EarthBound frame is drawn by draw_window_frame */
    s.FrameBorderSize = 0.0f;
    s.PopupBorderSize = 1.0f;
    base_style = s;
}

/* Use ImGui's bitmap loader interface so layout, clipping and actual text
 * all use the same advances. Index zero is reserved for missing glyphs. */
static int menu_glyph_index(ImFontAtlas *, ImFontConfig *, ImWchar ch) {
    return ch >= ' ' && ch <= '~' ? ch - ' ' + 1 : 0;
}

static bool load_menu_glyph(ImFontAtlas *atlas, ImFontConfig *src, ImFontBaked *baked,
                            void *, int index, ImFontGlyph *out, float *advance) {
    const uint8_t *bits = font_get_glyph(FONT_ID_NORMAL, index - 1);
    if (!bits)
        return false;
    int width = SDL_min(16, font_get_width(FONT_ID_NORMAL, index - 1));
    int height = (int)baked->Size;
    int w = (width * height + 8) / 16;
    float step = (float)(((width + 1) * height + 8) / 16);
    if (advance) {
        *advance = step;
        return true;
    }
    out->AdvanceX = step;
    if (!w || index == 1)
        return true;
    ImVector<unsigned char> pixels;
    pixels.resize(w * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < w; ++x) {
            int col = x * width / w;
            // Inverted 1bpp, arranged in 8x16 columns.
            uint8_t row = bits[(col / 8) * 16 + y * 16 / height];
            pixels[y*w + x] = (row & (0x80 >> (col % 8))) ? 0 : 255;
        }
    }
    out->PackId = ImFontAtlasPackAddRect(atlas, w, height);
    if (out->PackId == ImFontAtlasRectId_Invalid)
        return false;
    out->X0 = out->Y0 = 0;
    out->X1 = (float)w;
    out->Y1 = (float)height;
    out->Visible = true;
    ImTextureRect *rect = ImFontAtlasPackGetRect(atlas, out->PackId);
    ImFontAtlasBakedSetFontGlyphBitmap(atlas, baked, src, out, rect, pixels.Data,
                                      ImTextureFormat_Alpha8, w);
    return true;
}

static void install_menu_font(void) {
    static ImFontLoader loader;
    loader.Name = "Game text";
    loader.FontSrcGetGlyphIndexFromCodepoint = menu_glyph_index;
    loader.FontBakedLoadGlyph = load_menu_glyph;
    ImFontConfig cfg;
    cfg.FontLoader = &loader;
    cfg.SizePixels = 32;
    ImGuiIO &io = ImGui::GetIO();
    io.FontDefault = io.Fonts->AddFont(&cfg);
}

bool menu_init(SDL_Window *window, SDL_Renderer *renderer) {
    menu_window = window;
    menu_renderer = renderer;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr; /* window layout is not worth a file */
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    /* A held direction goes on after a moment, slowly enough to stop on a row.
     * ImGui moves the cursor after 0.72 of the delay, at 1.25 times the rate. */
    io.KeyRepeatDelay = 0.6f;
    io.KeyRepeatRate = 0.15f;
    set_style();
    if (!ImGui_ImplSDL2_InitForSDLRenderer(window, renderer) ||
        !ImGui_ImplSDLRenderer2_Init(renderer)) {
        ImGui::DestroyContext();
        return false;
    }
    /* Any connected pad drives the menu, not only the first one SDL lists
     * (a Switch 2 pad or a second controller can sit behind another). */
    ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_AutoAll);
    ready = true;
    if (!settings_get(SETTING_MENU_HINT_SHOWN))
        hint_until = SDL_GetTicks() + 8000;
    return true;
}

void menu_shutdown(void) {
    if (!ready)
        return;
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    ready = false;
}

bool menu_is_open(void) {
    return menu_open;
}

void menu_set_open(bool want) {
    confirm_slot = 0;
    if (!ready || menu_open == want)
        return;
    menu_open = want;
#ifdef __ANDROID__
    android_call("menuShown", want, "");
#endif
    focus_on_open = focus_tabs = want;
    page_open = party_healed = false;
    picking_item = focus_give_row = false;
    setting_level = focus_level_row = false;
    picking_backup = focus_backups_row = false;
    changing_buttons = focus_buttons_row = false;
    if (seeing_achievements)
        achievements_close();
    focus_achievements_row = false;
    choosing_effects = focus_effects_row = false;
    /* The pad press that opened the menu (Home, or a held trigger such as
     * fast-forward) must not also move it: no pad navigation until every
     * pad button is let go. */
    if (want) {
        /* Presses made while playing were queued and never read: drop them */
        ImGui::GetIO().ClearEventsQueue();
        ImGui::GetIO().ClearInputKeys();
        pad_nav_suspended = true;
        suspend_pad_nav();
        ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
    }
    capture_end();
    if (want && hint_until) {
        hint_until = 0;
        settings_set(SETTING_MENU_HINT_SHOWN, 1);
    }
}

static bool is_toggle(const SDL_Event *e) {
    if (e->type == SDL_KEYDOWN && !e->key.repeat) {
        SDL_Scancode sc = e->key.keysym.scancode;
        if (bindings_key_is(ACT_MENU, sc))
            return true;
        /* Esc only closes the menu (and not while a dropdown is open: Esc closes that) */
        if (sc == SDL_SCANCODE_ESCAPE)
            return menu_open && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
    }
    if (e->type == SDL_CONTROLLERBUTTONDOWN) {
        if (e->cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE)
            return true;
        SDL_GameController *bound = SDL_GameControllerFromInstanceID(e->cbutton.which);
        int padin = bindings_pad_input_from_sdl(e->cbutton.button,
                                                bound ? bindings_pad_style(bound) : PADSTYLE_XBOX);
        if (bindings_pad(ACT_MENU) != PADIN_NONE && bindings_pad(ACT_MENU) == padin)
            return true;
        if (e->cbutton.button == SDL_CONTROLLER_BUTTON_START ||
            e->cbutton.button == SDL_CONTROLLER_BUTTON_BACK) {
            SDL_GameController *pad = SDL_GameControllerFromInstanceID(e->cbutton.which);
            return pad && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START) &&
                   SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_BACK);
        }
    }
    return false;
}

bool menu_pointer_active(void) {
    return pointer_active;
}

static void note_pointer(const SDL_Event *e) {
    switch (e->type) {
    case SDL_MOUSEMOTION: {
        /* A window that moves or resizes under a still pointer (Window size)
         * reports motion too */
        static int last_x = -1, last_y = -1;
        int x, y;
        SDL_GetGlobalMouseState(&x, &y);
        if (x != last_x || y != last_y)
            pointer_active = true;
        last_x = x;
        last_y = y;
        break;
    }
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEWHEEL:
        pointer_active = true;
        break;
    case SDL_CONTROLLERBUTTONDOWN:
        pointer_active = false;
        break;
    case SDL_CONTROLLERAXISMOTION:
        if (e->caxis.value > input_menu_deadzone() || e->caxis.value < -input_menu_deadzone())
            pointer_active = false;
        break;
    default:
        break;
    }
}

static void menu_back(void);

bool menu_handle_event(const SDL_Event *event) {
    if (!ready)
        return false;
    note_pointer(event);
    /* Latch before capture so assigning a held trigger does not also fire it. */
    int trigger = event->type == SDL_CONTROLLERAXISMOTION ? input_trigger_press(&event->caxis) : PADIN_NONE;
    if (menu_open && capture_event(event))
        return true;
    /* A letter typed into a field is not a shortcut */
    if (menu_open && event->type == SDL_KEYDOWN && ImGui::GetIO().WantTextInput &&
        event->key.keysym.sym >= ' ' && event->key.keysym.sym <= '~') {
        ImGui_ImplSDL2_ProcessEvent(event);
        return true;
    }
    const bool toggle = is_toggle(event) || (trigger != PADIN_NONE && bindings_pad(ACT_MENU) == trigger);
    if (!toggle && input_port_pad(trigger))
        return true;
    // Let handle_press process fullscreen and screenshots even while paused. Keep Alt+Enter
    // out of ImGui so it cannot also activate the focused setting.
    if (menu_open && event->type == SDL_KEYDOWN && !toggle) {
        SDL_Scancode sc = event->key.keysym.scancode;
        if ((sc == SDL_SCANCODE_RETURN && (event->key.keysym.mod & KMOD_ALT)) ||
            input_port_key(sc))
            return false;
    }
    /* Esc goes back from the item list first */
    if (menu_open && picking_item && event->type == SDL_KEYDOWN && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        if (!event->key.repeat)
            item_picker_close();
        return true;
    }
    if (menu_open && setting_level && event->type == SDL_KEYDOWN && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        if (!event->key.repeat)
            level_page_close();
        return true;
    }
    if (menu_open && picking_backup && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
        event->type == SDL_KEYDOWN && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        if (!event->key.repeat)
            backups_close();
        return true;
    }
    if (menu_open && changing_buttons && event->type == SDL_KEYDOWN &&
        event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        if (!event->key.repeat)
            buttons_close();
        return true;
    }
    if (menu_open && seeing_achievements && event->type == SDL_KEYDOWN &&
        event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        if (!event->key.repeat)
            achievements_close();
        return true;
    }
    if (menu_open && !choosing_effects && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
        event->type == SDL_KEYDOWN && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        if (!event->key.repeat)
            menu_back();
        return true;
    }
    if (menu_open && choosing_effects && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
        event->type == SDL_KEYDOWN && event->key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
        if (!event->key.repeat)
            effects_page_close();
        return true;
    }
    ImGui_ImplSDL2_ProcessEvent(event);
    if (toggle) {
        menu_set_open(!menu_open);
        return true;
    }
    if (!menu_open)
        return false;
    switch (event->type) {
    case SDL_KEYDOWN: case SDL_KEYUP: case SDL_TEXTINPUT:
    case SDL_MOUSEMOTION: case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: case SDL_MOUSEWHEEL:
    case SDL_CONTROLLERBUTTONDOWN: case SDL_CONTROLLERBUTTONUP: case SDL_CONTROLLERAXISMOTION:
        return true;
    default:
        return false;
    }
}

static void tooltip(const SettingInfo *info) {
    if (page_help) {
        row_help(info->help);
        return;
    }
    if (info->help && ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 16);
        ImGui::TextUnformatted(info->help);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

static bool focus_marked; /* the arrow marks the focused row, not the one under the mouse */

/* Move to the last item, on a page that just opened. After a click ImGui leaves
 * the mark off, and the first Enter only shows it. */
static void focus_row(void) {
    ImGui::SetFocusID(ImGui::GetItemID(), ImGui::GetCurrentWindow());
    ImGui::SetNavCursorVisible(true);
    ImGui::GetCurrentContext()->NavHighlightItemUnderNav = true;
}

// Keep vertical navigation in ImGui. Horizontal input edits the focused row.
static int row_direction(bool repeat = false) {
    if (!ImGui::IsItemFocused())
        return 0;
    /* A press that brought the cursor here, still held, must not change the
     * setting too: a press repeats only on the row it began on. */
    static ImGuiID row;
    static int seen;
    static double since;
    if (row != ImGui::GetItemID() || seen < ImGui::GetFrameCount() - 1)
        since = ImGui::GetTime();
    row = ImGui::GetItemID();
    seen = ImGui::GetFrameCount();
    auto pressed = [&](ImGuiKey key) {
        return ImGui::IsKeyPressed(key, false) ||
               (repeat && ImGui::IsKeyPressed(key) &&
                ImGui::GetKeyData(key)->DownDuration <= ImGui::GetTime() - since);
    };
    /* A d-pad rolled into a diagonal while moving up or down must not also
     * change the setting: sideways counts only with up and down let go. */
    const bool vertical = ImGui::IsKeyDown(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyDown(ImGuiKey_GamepadDpadDown);
    bool left = pressed(ImGuiKey_LeftArrow) ||
                (!vertical && pressed(ImGuiKey_GamepadDpadLeft)); /* the stick too (backend) */
    bool right = pressed(ImGuiKey_RightArrow) ||
                 (!vertical && pressed(ImGuiKey_GamepadDpadRight));
    if (left || right) {
        ImGui::NavMoveRequestCancel();
        /* That also skips showing the focus, which the mouse may have hidden */
        ImGui::SetNavCursorVisible(true);
        ImGui::GetCurrentContext()->NavHighlightItemUnderNav = focus_marked = true;
    }
    return (int)right - (int)left;
}

static void choice_window(SettingId id, const SettingInfo *info, int value, ImVec2 anchor) {
    float fs = ImGui::GetFontSize();
    float width = ImGui::CalcTextSize(info->label).x;
    for (int i = info->min; i <= info->max; ++i)
        width = SDL_max(width, ImGui::CalcTextSize(info->choices[i]).x);
    ImGuiViewport *vp = ImGui::GetMainViewport();
    float height = (info->max - info->min + 2) * ImGui::GetTextLineHeightWithSpacing()
                   + 2 * ImGui::GetStyle().WindowPadding.y;
    anchor.y = SDL_max(vp->Pos.y, SDL_min(anchor.y, vp->Pos.y + vp->Size.y - height));
    ImGui::SetNextWindowPos(anchor, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(width + 3*fs, 0));
    if (!ImGui::BeginPopup("choices", ImGuiWindowFlags_NoBackground |
                                      ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImVec2 p = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    draw_window_frame(ImGui::GetWindowDrawList(), p, ImVec2(p.x + size.x, p.y + size.y), applied_scale);
    ImGui::TextDisabled("%s", info->label);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(0, 0, 0, 0));
    ImVec2 active = ImGui::GetCursorScreenPos();
    for (int i = info->min; i <= info->max; ++i) {
        if (ImGui::Selectable(info->choices[i], i == value))
            settings_set(id, i);
        if (i == value) {
            ImGui::SetItemDefaultFocus();
            active = ImGui::GetItemRectMin();
        }
        item_cursor();
    }
    if (!cursor_drawn) {
        draw_cursor(ImVec2(active.x - fs * 0.6f, active.y));
        cursor_drawn = true;
    }
    ImGui::PopStyleColor(2);
    ImGui::EndPopup();
}

static void setting_meter(SettingId id, const SettingInfo *info, int value, int step,
                          ImVec2 pos, float width) {
    // The full track is draggable, including the spaces between ticks.
    float fs = ImGui::GetFontSize();
    float track = width - 2.7f * fs;
    int range = info->max - info->min;
    int ticks = id == SETTING_MASTER_VOLUME ? 20 : range + 1;
    float pitch = track / ticks;
    ImGuiIO &io = ImGui::GetIO();
    bool dragging = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    bool released = ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    int shown = SDL_clamp(value + step, info->min, info->max);
    float start = io.MouseClickedPos[0].x;
    if ((dragging || released) && start >= pos.x && start <= pos.x + track) {
        float fraction = (io.MousePos.x - pos.x - pitch/2) / (track - pitch);
        shown = info->min + (int)(SDL_clamp(fraction, 0.0f, 1.0f) * range + 0.5f);
    }
    // Audition volume live, but resize the game window only on release.
    if (shown != value && (!dragging || id == SETTING_MASTER_VOLUME))
        settings_set(id, shown);
    int filled = id == SETTING_MASTER_VOLUME ? (shown * ticks + 99) / 100 : shown - info->min + 1;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < ticks; ++i) {
        float x = SDL_floorf(pos.x + pitch*i);
        float h = i < filled ? fs * 0.42f : fs * 0.12f;
        dl->AddRectFilled(ImVec2(x, pos.y + fs*0.7f - h),
                          ImVec2(SDL_floorf(x + pitch * 0.75f), pos.y + fs*0.7f),
                          ImGui::GetColorU32(i < filled ? ImGuiCol_Text : ImGuiCol_TextDisabled));
    }
    char number[16];
    SDL_snprintf(number, sizeof(number), id == SETTING_MASTER_VOLUME ? "%d%%" : id == SETTING_WINDOW_SCALE ? "%dx" : "%d", shown);
    dl->AddText(ImVec2(pos.x + width - ImGui::CalcTextSize(number).x, pos.y),
                ImGui::GetColorU32(ImGuiCol_Text), number);
}

/* The label toggles the value. Each named choice can also be picked directly. */
static bool on_off(ImVec2 col, bool value, bool pressed, int step) {
    float fs = ImGui::GetFontSize();
    if (pressed) {
        float x = ImGui::GetIO().MousePos.x - col.x;
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && x >= -fs/2 && x < 5*fs)
            value = x < 1.7f * fs;
        else
            value = !value;
    } else if (step) {
        value = step < 0;
    }
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImU32 light = ImGui::GetColorU32(ImGuiCol_Text);
    ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    dl->AddText(col, value ? light : dim, "On");
    dl->AddText(ImVec2(col.x + 2.5f*fs, col.y), value ? dim : light, "Off");
    // Keep selection distinct from the row cursor and hover highlight.
    float x = col.x + (value ? 0 : 2.5f*fs);
    float w = ImGui::CalcTextSize(value ? "On" : "Off").x;
    dl->AddRectFilled(ImVec2(x, col.y + fs - 1), ImVec2(x + w, col.y + fs), light);
    return value;
}

static void setting_widget(SettingId id) {
    const SettingInfo *info = settings_info(id);
    int value = settings_get(id);
    ImGui::PushID((int)id);
    float fs = ImGui::GetFontSize();
    float width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton("row", ImVec2(width, ImGui::GetFrameHeight()),
                                          ImGuiButtonFlags_EnableNav);
    int step = row_direction(info->type == SETTING_INT);
    p.y += ImGui::GetStyle().FramePadding.y;
    ImVec2 col(p.x + SDL_floorf(width * 0.46f), p.y);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImU32 light = ImGui::GetColorU32(ImGuiCol_Text);
    dl->AddText(p, light, info->label);
    switch (info->type) {
    case SETTING_BOOL: {
        bool next = on_off(col, value != 0, pressed, step);
        if (next != value)
            settings_set(id, next);
        break;
    }
    case SETTING_INT:
        setting_meter(id, info, value, step, col, p.x + width - col.x);
        break;
    case SETTING_ENUM:
        if (step) {
            value = SDL_clamp(value + step, info->min, info->max);
            settings_set(id, value);
        }
        dl->AddText(col, light, info->choices[value]);
        if (pressed)
            ImGui::OpenPopup("choices");
        if (ImGui::IsPopupOpen("choices")) {
            choice_window(id, info, value, ImVec2(col.x - 1.25f*fs, col.y - 0.6f*fs));
            ImGui::PopID();
            return;
        }
        break;
    }
    item_cursor();
    tooltip(info);
    ImGui::PopID();
}

static bool link_row(const char *label, const char *value);

/* A row that does something once the party can walk: true when it was pressed */
static bool action_row(const char *label, const char *value, const char *help) {
    const float width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    const bool ready = cheats_can_give();
    ImGui::BeginDisabled(!ready);
    const bool pressed = ImGui::InvisibleButton(label, ImVec2(width, ImGui::GetFrameHeight()), ImGuiButtonFlags_EnableNav);
    p.y += ImGui::GetStyle().FramePadding.y;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImU32 ink = ImGui::GetColorU32(ready ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    dl->AddText(p, ink, label);
    dl->AddText(ImVec2(p.x + SDL_floorf(width * 0.46f), p.y), ink,
                ready ? value : game_in_play() ? "Not right now" : "Load a game first");
    item_cursor();
    row_help(help);
    ImGui::EndDisabled();
    return pressed;
}

static void heal_row(void) {
    if (action_row("Heal party", party_healed ? "Done" : "Heal now",
                   "Fill everyone's HP and PP, cure them and wake up whoever is down."))
        party_healed = cheats_heal_party();
}

/* Cheats: each press puts more in the wallet. Left and Right do nothing. */
static void money_row(void) {
    char text[48];
    float width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    const bool ready = game_in_play();
    ImGui::BeginDisabled(!ready);
    if (ImGui::InvisibleButton("money", ImVec2(width, ImGui::GetFrameHeight()), ImGuiButtonFlags_EnableNav))
        cheats_add_money(1000);
    p.y += ImGui::GetStyle().FramePadding.y;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImU32 ink = ImGui::GetColorU32(ready ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    dl->AddText(p, ink, "Add $1,000");
    if (ready) {
        unsigned money = cheats_money();
        if (money < 1000)
            SDL_snprintf(text, sizeof(text), "You have $%u", money);
        else
            SDL_snprintf(text, sizeof(text), "You have $%u,%03u", money / 1000, money % 1000);
    } else {
        SDL_strlcpy(text, "Load a game first", sizeof(text));
    }
    dl->AddText(ImVec2(p.x + SDL_floorf(width * 0.46f), p.y), ink, text);
    item_cursor();
    row_help("Each press adds another $1,000.");
    ImGui::EndDisabled();
}

/* Cheats > Give item: every item of the running game, by group and name. Left
 * and Right change the group from any row, and typing searches all groups. */
struct CheatItem {
    int id;
    CheatItemGroup group;
    char name[32];
};
static const char *const item_groups[ITEMS_GROUP_COUNT] = {
    "Weapons", "Armor", "Food", "Drinks & spices", "Healing", "Battle items", "Key items", "Other",
};
static ImVector<CheatItem> cheat_items;
static int item_group, item_member;
static char item_search[20], item_note[64];

static int compare_items(const void *a, const void *b) {
    return SDL_strcasecmp(static_cast<const CheatItem *>(a)->name, static_cast<const CheatItem *>(b)->name);
}

static void item_picker_open(void) {
    cheat_items.clear();
    for (int id = 1; id <= 253; ++id) {
        CheatItem item = {};
        item.id = id;
        if (!cheats_item(id, item.name, sizeof(item.name), &item.group))
            continue;
        /* Story and shop copies repeat a name */
        bool seen = false;
        for (const CheatItem &other : cheat_items)
            seen |= SDL_strcmp(other.name, item.name) == 0;
        if (!seen)
            cheat_items.push_back(item);
    }
    SDL_qsort(cheat_items.Data, cheat_items.Size, sizeof(CheatItem), compare_items);
    item_search[0] = item_note[0] = 0;
    picking_item = focus_picker = true;
}

static void item_picker_close(void) {
    picking_item = false;
    focus_give_row = true;
}

static void give_row(void) {
    float width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    const bool ready = cheats_can_give();
    ImGui::BeginDisabled(!ready);
    if (ImGui::InvisibleButton("give", ImVec2(width, ImGui::GetFrameHeight()), ImGuiButtonFlags_EnableNav))
        item_picker_open();
    if (focus_give_row) {
        focus_row();
        focus_give_row = false;
    }
    p.y += ImGui::GetStyle().FramePadding.y;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImU32 ink = ImGui::GetColorU32(ready ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    dl->AddText(p, ink, "Give item");
    dl->AddText(ImVec2(p.x + SDL_floorf(width * 0.46f), p.y), ink,
                ready ? "Choose..." : game_in_play() ? "Not right now" : "Load a game first");
    item_cursor();
    row_help("Put any item in someone's bag.");
    ImGui::EndDisabled();
}

/* "Label   < value >": returns -1 or 1 to step, from Left, Right, A or a click.
 * With `repeat`, holding any of them goes on. */
static int stepper_row(const char *label, const char *value, bool arrows = true, bool repeat = false) {
    float fs = ImGui::GetFontSize();
    float width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, repeat);
    bool pressed = ImGui::InvisibleButton(label, ImVec2(width, ImGui::GetFrameHeight()), ImGuiButtonFlags_EnableNav);
    ImGui::PopItemFlag();
    int step = row_direction(repeat);
    p.y += ImGui::GetStyle().FramePadding.y;
    float col = p.x + SDL_floorf(width * 0.3f);
    if (pressed)
        step = (ImGui::IsMouseReleased(ImGuiMouseButton_Left) || ImGui::IsMouseDown(ImGuiMouseButton_Left)) && ImGui::GetIO().MousePos.x < col + fs ? -1 : 1;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImU32 light = ImGui::GetColorU32(ImGuiCol_Text), dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    dl->AddText(p, light, label);
    dl->AddText(ImVec2(col + fs, p.y), light, value);
    item_cursor();
    if (!arrows)
        return step;
    /* The game's font has no < and > */
    float mid = p.y + fs * 0.5f, a = fs * 0.28f;
    dl->AddTriangleFilled(ImVec2(col + a, mid - a), ImVec2(col, mid), ImVec2(col + a, mid + a), dim);
    float end = p.x + width - fs * 0.25f;
    dl->AddTriangleFilled(ImVec2(end - a, mid - a), ImVec2(end - a, mid + a), ImVec2(end, mid), dim);
    return step;
}

/* Returns true when the search changed. */
static bool search_keys(void) {
    /* Space would press the row under the cursor */
    ImGui::SetKeyOwner(ImGuiKey_Space, ImGui::GetID("search"));
    const size_t before = SDL_strlen(item_search);
    size_t n = before;
    char typed = 0;
    for (int i = 0; i < 26; ++i)
        if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_A + i), false))
            typed = (char)('a' + i);
    if (n && ImGui::IsKeyPressed(ImGuiKey_Space, 0, ImGui::GetID("search")))
        typed = ' ';
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace) && n)
        item_search[--n] = 0;
    if (typed && n + 1 < sizeof(item_search)) {
        item_search[n] = typed;
        item_search[n + 1] = 0;
    }
    return SDL_strlen(item_search) != before;
}

static void draw_item_picker(void) {
    if (search_keys()) {
        focus_picker = true; /* the row the cursor was on may be gone */
        item_note[0] = 0;
    }
    int count = 0;
    while (cheats_member(count))
        ++count;
    if (!count) {
        item_picker_close();
        return;
    }
    item_member = SDL_clamp(item_member, 0, count - 1);
    char who[16], text[64];
    cheats_member_name(cheats_member(item_member), who, sizeof(who));
    SDL_snprintf(text, sizeof(text), "%s (%d free)", who, cheats_free_slots(cheats_member(item_member)));
    if (int step = stepper_row("Give to", text)) {
        item_member = (item_member + step + count) % count;
        item_note[0] = 0;
    }
    int step = 0;
    if (item_search[0]) {
        SDL_snprintf(text, sizeof(text), "\"%s\"", item_search);
        if (stepper_row("Search", text, false)) {
            item_search[0] = 0;
            focus_picker = true;
        }
    } else {
        step = stepper_row("Group", item_groups[item_group]);
    }
    if (focus_picker) {
        focus_row();
        focus_picker = false;
    }
    const ImGuiID group_row = ImGui::GetItemID();
    ImGuiWindow *const window = ImGui::GetCurrentWindow();
    const char *hint = item_note[0]                               ? item_note
                       : input_last_device() == INPUT_DEVICE_PAD ? "Left and Right change the group."
                       : item_search[0]                          ? "Backspace changes the search."
                                                                 : "Type a name to search.";
    if (page_help)
        *page_help = hint;
    else
        ImGui::TextDisabled("%s", hint);
    ImGui::PushID(item_search[0] ? item_search : item_groups[item_group]);
    bool any = false;
    for (const CheatItem &item : cheat_items) {
        if (item_search[0] ? !SDL_strcasestr(item.name, item_search) : item.group != item_group)
            continue;
        any = true;
        ImGui::PushID(item.id);
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool pressed = ImGui::InvisibleButton("item", ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight()),
                                              ImGuiButtonFlags_EnableNav);
        if (int turn = item_search[0] ? 0 : row_direction())
            step = turn;
        ImGui::GetWindowDrawList()->AddText(
            ImVec2(p.x + 0.6f * ImGui::GetFontSize(), p.y + ImGui::GetStyle().FramePadding.y),
            ImGui::GetColorU32(ImGuiCol_Text), item.name);
        item_cursor(true);
        if (pressed) {
            if (cheats_give_item(cheats_member(item_member), item.id))
                SDL_snprintf(item_note, sizeof(item_note), "%s got %s.", who, item.name);
            else
                SDL_snprintf(item_note, sizeof(item_note), "%s's bag is full.", who);
        }
        ImGui::PopID();
    }
    if (!any)
        ImGui::TextDisabled("No item has that name.");
    ImGui::PopID();
    if (step) {
        item_group = (item_group + step + ITEMS_GROUP_COUNT) % ITEMS_GROUP_COUNT;
        ImGui::SetFocusID(group_row, window);
        ImGui::SetScrollY(0);
    }
}

/* ---- Cheats > Set level ---- */
static int level_member, level_wanted; /* 0: the member's own */
static char level_note[64];

static void level_page_close(void) {
    setting_level = false;
    focus_level_row = true;
}

static void level_row(void) {
    if (action_row("Set level", "Choose...", "Give someone any level from 1 to 99.")) {
        setting_level = focus_level = true;
        level_wanted = level_note[0] = 0;
    }
    if (focus_level_row) {
        focus_row();
        focus_level_row = false;
    }
}

static void draw_level_page(void) {
    int count = 0;
    while (cheats_member(count))
        ++count;
    if (!count) {
        level_page_close();
        return;
    }
    level_member = SDL_clamp(level_member, 0, count - 1);
    char who[16], text[64];
    cheats_member_name(cheats_member(level_member), who, sizeof(who));
    SDL_snprintf(text, sizeof(text), "%s (level %d)", who, cheats_level(cheats_member(level_member)));
    if (int step = stepper_row("Who", text)) {
        level_member = (level_member + step + count) % count;
        level_wanted = level_note[0] = 0;
        cheats_member_name(cheats_member(level_member), who, sizeof(who));
    }
    if (focus_level) {
        focus_row();
        focus_level = false;
    }
    if (!level_wanted)
        level_wanted = SDL_clamp(cheats_level(cheats_member(level_member)), 1, 99);
    SDL_snprintf(text, sizeof(text), "%d", level_wanted);
    if (int step = stepper_row("Level", text, true, true)) {
        level_wanted = SDL_clamp(level_wanted + step, 1, 99);
        level_note[0] = 0;
    }
    row_help("Hold Left or Right to go faster.");
    if (link_row("Set it", level_note)) {
        if (cheats_set_level(cheats_member(level_member), level_wanted))
            SDL_snprintf(level_note, sizeof(level_note), "%s is level %d", who, level_wanted);
        else
            SDL_strlcpy(level_note, "Not right now", sizeof(level_note));
    }
    item_cursor();
    row_help("Stats, HP, PP and PSI follow the level. Save in the game first if you may want the old ones back.");
}

/* Start a pop-up on its last button. ImGui leaves the mark off after a click,
 * and Enter does nothing without it. */
static void focus_default_button(void) {
    ImGui::SetItemDefaultFocus();
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetNavCursorVisible(true);
        ImGui::GetCurrentContext()->NavHighlightItemUnderNav = true;
    }
}

static bool allow_setup;
void menu_allow_setup(bool allow) { allow_setup = allow; }

static void restart_button(bool choose_game, bool setup = false) {
    const char *popup = setup ? "Open setup?" : choose_game ? "Change Game?" : "Restart?";
    if (setup ? link_row("Setup & Repair", "Open...") : choose_game ? link_row("Change game", "Choose...")
                                                                    : ImGui::Button("Restart Game"))
        ImGui::OpenPopup(popup);
    item_cursor();
    row_help(setup ? "Rebuild the game data from your ROM. Your saves are kept."
                   : choose_game ? "Go back to the main menu to play the other game. Save in the game first."
                                 : nullptr);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopup(popup, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImVec2 p = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    draw_window_frame(ImGui::GetWindowDrawList(), p, ImVec2(p.x + size.x, p.y + size.y), applied_scale);
    ImGui::TextUnformatted(setup ? "Leave the game for setup?" : choose_game ? "Restart at the game selector?" : "Restart Game?");
    ImGui::TextUnformatted("Unsaved progress will be lost.");
    if (ImGui::Button("Cancel"))
        ImGui::CloseCurrentPopup();
    focus_default_button();
    item_cursor();
    ImGui::SameLine(0, ImGui::GetFontSize());
    if (ImGui::Button(setup ? "Open setup" : "Restart")) {
        ImGui::CloseCurrentPopup();
        if (setup) {
#ifdef __ANDROID__
            bool ok = android_call("openSetup", false, "");
#else
            bool ok = SDL_setenv("SATURNVALLEY_SETUP_ONCE", "1", 1) == 0;
            restart_requested = ok;
#endif
            if (ok) platform_request_quit();
            else SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SaturnValley",
                                          "Could not open setup. Your game is still running.", menu_window);
        } else if (choose_game && SDL_setenv("SATURNVALLEY_SELECT_ONCE", "1", 1) != 0) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SaturnValley",
                                     "Could not request the selector. Your game is still running.", menu_window);
        } else {
            restart_requested = true;
            platform_request_quit();
        }
    }
    item_cursor();
    ImGui::EndPopup();
}

/* EB_MENU_DEBUG=1: log the menu's view of the pad whenever it changes, for
 * pads that move the game but not the menu */
static void debug_pad_nav(void) {
    static int enabled = -1;
    if (enabled < 0)
        enabled = SDL_getenv("EB_MENU_DEBUG") != nullptr;
    if (!enabled)
        return;
    ImGuiContext &g = *ImGui::GetCurrentContext();
    ImGuiIO &io = ImGui::GetIO();
    static const ImGuiKey keys[] = {ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadDpadLeft,
                                    ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadFaceDown, ImGuiKey_GamepadFaceRight,
                                    ImGuiKey_GamepadLStickUp, ImGuiKey_GamepadLStickDown};
    char line[512];
    int n = SDL_snprintf(line, sizeof(line), "MENUPAD has_pad=%d nav_pad=%d nomouse=%d suspended=%d swap=%d src=%d nav_id=%08x win=%s keys=",
                         (io.BackendFlags & ImGuiBackendFlags_HasGamepad) != 0,
                         (io.ConfigFlags & ImGuiConfigFlags_NavEnableGamepad) != 0,
                         (io.ConfigFlags & ImGuiConfigFlags_NoMouse) != 0, pad_nav_suspended,
                         io.ConfigNavSwapGamepadButtons, (int)g.NavInputSource, (unsigned)g.NavId,
                         g.NavWindow ? g.NavWindow->Name : "-");
    for (ImGuiKey k : keys)
        n += SDL_snprintf(line + n, sizeof(line) - n, "%d", ImGui::IsKeyDown(k) ? 1 : 0);
    static char last[512];
    if (SDL_strcmp(line, last) != 0) {
        SDL_strlcpy(last, line, sizeof(last));
        printf("%s\n", line);
        fflush(stdout);
    }
}

static void reset_row(void) {
    if (link_row("Reset all settings", "Reset..."))
        ImGui::OpenPopup("Reset?");
    item_cursor();
    row_help("Put every tab back to how it started, cheats too. Your saves and buttons stay as they are.");
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopup("Reset?", ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImVec2 p = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    draw_window_frame(ImGui::GetWindowDrawList(), p, ImVec2(p.x + size.x, p.y + size.y), applied_scale);
    ImGui::TextUnformatted("Reset every setting?");
    ImGui::TextUnformatted("Your saves and buttons are kept.");
    if (ImGui::Button("Cancel"))
        ImGui::CloseCurrentPopup();
    focus_default_button();
    item_cursor();
    ImGui::SameLine(0, ImGui::GetFontSize());
    if (ImGui::Button("Reset")) {
        ImGui::CloseCurrentPopup();
        for (int i = 0; i < SETTING_COUNT; i++)
            if (settings_info((SettingId)i)->tab)
                settings_set((SettingId)i, settings_default((SettingId)i));
    }
    item_cursor();
    ImGui::EndPopup();
}

static void quit_button(void) {
    if (ImGui::Button("Quit Game"))
        ImGui::OpenPopup("Quit?");
    item_cursor();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopup("Quit?", ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImVec2 p = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    draw_window_frame(ImGui::GetWindowDrawList(), p, ImVec2(p.x + size.x, p.y + size.y), applied_scale);
    ImGui::TextUnformatted("Quit Game?");
    ImGui::TextUnformatted("Unsaved progress will be lost.");
    if (ImGui::Button("Cancel"))
        ImGui::CloseCurrentPopup();
    focus_default_button();
    item_cursor();
    ImGui::SameLine(0, ImGui::GetFontSize());
    if (ImGui::Button("Quit")) {
        ImGui::CloseCurrentPopup();
        platform_request_quit();
    }
    item_cursor();
    ImGui::EndPopup();
}

#ifdef EB_RUNTIME_ASSETS
static void draw_mods(void) {
    if (mods_bypassed()) {
        ImGui::TextWrapped("Mods are off for this launch. Start without --no-mods to manage them.");
        return;
    }
    int count = mods_count();
    if (!count) {
        ImGui::TextUnformatted("No mods found.");
        ImGui::TextWrapped("Put one folder per mod in the mods directory and restart the game.");
        return;
    }
    static int selected;
    static bool save_failed, changed, follow_selection;
    float fs = ImGui::GetFontSize();
    for (int i = 0; i < count; ++i) {
        const DesktopMod *mod = mods_get(i);
        ImGui::PushID(mod->folder);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        bool pressed = ImGui::InvisibleButton("mod", ImVec2(w, ImGui::GetFrameHeight()),
                                             ImGuiButtonFlags_EnableNav);
        if (follow_selection && selected == i) {
            ImGui::SetScrollHereY();
            follow_selection = false;
        }
        int step = row_direction();
        if (pressed || step)
            selected = i;
        item_cursor(true);
        p.y += ImGui::GetStyle().FramePadding.y;
        ImVec2 col(p.x + w - 4*fs, p.y);
        ImDrawList *dl = ImGui::GetWindowDrawList();
        char title[448];
        SDL_snprintf(title, sizeof(title), "%d. %s%s", i + 1,
                     mod->conflicts || mod->skipped ? "! " : "",
                     mod->name[0] ? mod->name : mod->folder);
        dl->PushClipRect(p, ImVec2(col.x - fs/2, p.y + fs), true);
        dl->AddText(ImVec2(p.x + fs*0.6f, p.y),
                    ImGui::GetColorU32(i == selected ? ImGuiCol_Text : ImGuiCol_TextDisabled), title);
        dl->PopClipRect();
        // Moving the mouse to the order buttons must not select intervening rows.
        bool pick = pressed && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
                    ImGui::GetIO().MousePos.x >= col.x - fs/2;
        if (on_off(col, mod->enabled, pick, step) != mod->enabled) {
            save_failed = !mods_toggle(i);
            changed |= !save_failed;
        }
        ImGui::PopID();
    }
    for (int direction = -1; direction <= 1; direction += 2) {
        if (direction > 0)
            ImGui::SameLine(0, fs);
        ImGui::BeginDisabled(!mods_get(selected + direction));
        if (ImGui::Button(direction < 0 ? "Move earlier" : "Move later")) {
            save_failed = !mods_move(selected, direction);
            if (!save_failed) {
                selected += direction;
                follow_selection = true;
                changed = true;
            }
        }
        item_cursor();
        ImGui::EndDisabled();
    }
    const DesktopMod *mod = mods_get(selected);
    ImGui::Separator();
    ImGui::TextWrapped("%s  %s  %s", mod->folder, mod->version, mod->author);
    ImGui::TextWrapped("Loaded %d   Skipped %d   Conflicts %d", mod->applied, mod->skipped, mod->conflicts);
    if (mod->conflict[0])
        ImGui::TextWrapped("%s", mod->conflict);
    if (mod->description[0])
        ImGui::TextWrapped("%s", mod->description);
    if (save_failed)
        ImGui::TextUnformatted("Could not save the mod order.");
    else if (changed)
        ImGui::TextUnformatted("Saved. Restart to apply changes.");
}
#endif

/* The tabs, in a list on the left. Up and Down turn the page, Right or A walks into it. */
static ImVec2 draw_tab_list(void) {
    static int drawn_tab = -1;
    const bool refocus = focus_tabs || (drawn_tab >= 0 && drawn_tab != current_tab);
    const bool from_tabs = tabs_focused;
    const bool appearing = ImGui::IsWindowAppearing(); /* ImGui picks a row by itself first */
    const int count = IM_ARRAYSIZE(tabs);
    const float fs = ImGui::GetFontSize(), u = fs / 16;
    const ImVec2 size(5.5f * fs, ImGui::GetFrameHeight());
    ImVec2 cells[count];
    int highlight = -1, target = current_tab;
    focus_tabs = focus_tabs && appearing;
    tabs_focused = false;
    for (int i = 0; i < count; ++i) {
        cells[i] = ImGui::GetCursorScreenPos();
        const bool pressed = ImGui::InvisibleButton(tabs[i], size, ImGuiButtonFlags_EnableNav);
        if (pressed) {
            target = i;
            page_open = true;
        }
        if (refocus && i == current_tab)
            focus_row();
        if (ImGui::IsItemHovered())
            highlight = i;
        if (!ImGui::IsItemFocused())
            continue;
        tabs_focused = true;
        if (refocus || appearing)
            continue;
        /* Coming from the page or the buttons below: back to the tab that is open, unless a click or a tap is on it */
        if (!from_tabs && i != current_tab && !pressed && !ImGui::IsItemActive()) {
            focus_tabs = true;
            continue;
        }
        target = i;
        const bool vertical = ImGui::IsKeyDown(ImGuiKey_GamepadDpadUp) || ImGui::IsKeyDown(ImGuiKey_GamepadDpadDown);
        if ((pressed && !ImGui::IsMouseReleased(ImGuiMouseButton_Left)) || ImGui::IsKeyPressed(ImGuiKey_RightArrow) ||
            (!vertical && ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight))) {
            ImGui::NavMoveRequestCancel();
            enter_page = page_open = true;
        }
    }
    drawn_tab = current_tab;
    current_tab = target;
    if (highlight < 0)
        highlight = current_tab;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const float drop = SDL_floorf(size.y / 2) - 8 * u;
    for (int i = 0; i < count; ++i)
        dl->AddText(ImVec2(cells[i].x + 9 * u, cells[i].y + drop),
                    ImGui::GetColorU32(i == current_tab || i == highlight ? ImGuiCol_Text : ImGuiCol_TextDisabled), tabs[i]);
    return ImVec2(cells[highlight].x, cells[highlight].y + drop);
}

// Each manual state owns a separate pair of crash-safe files. Scope its
// prefix to the outer loop so quick saves and scripted captures keep theirs.
enum { AUTOSAVE_SLOT = 5 };

static bool slot_name(char *out, size_t size, int slot) {
    if (slot == AUTOSAVE_SLOT)
        return autosave_prefix(out, size);
    int n = SDL_snprintf(out, size, "%s.slot%d", profile.states, slot);
    return n > 0 && (size_t)n < size;
}

void menu_root_boundary(void) {
    char path[1024];
    if (!pending_slot || host_capture_status() != HOST_CAPTURE_PENDING ||
        !slot_name(path, sizeof(path), pending_slot)) {
        pending_slot = 0;
        host_root_boundary();
        autosave_frame();
        return;
    }
    platform_savestate_set_path(path);
    host_root_boundary();
    platform_savestate_set_path(nullptr);
    finished_slot = pending_slot;
    pending_slot = 0;
    autosave_frame();
}

void menu_load_autosave(void) {
    pending_slot = AUTOSAVE_SLOT;
    host_request_load();
}

static void draw_states(void) {
    static int focus_slot; /* its buttons just changed: keep the cursor on them */
    const float width = ImGui::GetContentRegionAvail().x, left = ImGui::GetCursorPosX();
    for (int i = 1; i <= AUTOSAVE_SLOT; ++i) {
        const bool automatic = i == AUTOSAVE_SLOT;
        /* Without one there is nothing to load */
        if (automatic && !autosave_time() && !settings_get(SETTING_AUTOSAVE))
            break;
        char prefix[1024], path[1030], label[32] = "Empty";
        if (!slot_name(prefix, sizeof(prefix), i)) {
            ImGui::TextDisabled("State path too long");
            break;
        }
        time_t newest = 0;
        for (int bank = 0; bank < 2; ++bank) {
            SDL_snprintf(path, sizeof(path), "%s.%d", prefix, bank);
            struct stat info;
            if (stat(path, &info) == 0 && info.st_mtime > newest)
                newest = info.st_mtime;
        }
        if (newest) {
            SDL_strlcpy(label, "Saved", sizeof(label));
            if (tm *when = localtime(&newest))
                strftime(label, sizeof(label), "%Y-%m-%d %H:%M", when);
        }
        ImGui::PushID(i);
        ImGui::AlignTextToFramePadding();
        if (automatic)
            ImGui::TextUnformatted("Auto");
        else
            ImGui::Text("Slot %d", i);
        if (confirm_slot != i) {
            ImGui::SameLine(left + SDL_floorf(width * 0.2f));
            ImGui::TextDisabled("%s", label);
        }
        ImGui::SameLine(left + SDL_floorf(width * (confirm_slot == i ? 0.46f : 0.68f)));
        ImGui::BeginDisabled(host_capture_status() == HOST_CAPTURE_PENDING);
        if (confirm_slot == i) {
            if (ImGui::Button("Cancel"))
                confirm_slot = 0;
            if (focus_slot == i)
                focus_row();
            focus_slot = !confirm_slot ? i : focus_slot == i ? 0 : focus_slot;
            item_cursor();
            ImGui::SameLine();
            if (ImGui::Button(confirm_load ? "Load?" : "Replace?")) {
                pending_slot = i;
                if (confirm_load)
                    host_request_load();
                else
                    host_request_capture();
                close_requested = true;
                confirm_slot = 0;
            }
            item_cursor();
        } else {
            /* The game makes this one, but Load stays in its column */
            if (automatic) {
                ImGui::Dummy(ImVec2(ImGui::CalcTextSize("Save").x + 2 * ImGui::GetStyle().FramePadding.x,
                                    ImGui::GetFrameHeight()));
            } else if (ImGui::Button("Save")) {
                if (newest) {
                    confirm_slot = focus_slot = i;
                    confirm_load = false;
                } else {
                    pending_slot = i;
                    host_request_capture();
                    close_requested = true;
                }
            }
            if (!automatic) {
                if (focus_slot == i && !confirm_slot) {
                    focus_row();
                    focus_slot = 0;
                }
                item_cursor();
                row_help("Keep this exact moment in the slot.");
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(!newest);
            if (ImGui::Button("Load")) {
                confirm_slot = focus_slot = i;
                confirm_load = true;
            }
            if (automatic && focus_slot == i && !confirm_slot) {
                focus_row();
                focus_slot = 0;
            }
            item_cursor();
            row_help("Go back to this moment. You will be asked first.");
            ImGui::EndDisabled();
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
}

/* ---- Saves > Save backups ----
 * Dated copies of the in-game save (sdl2_backups.h). */
static SaveBackup backups[BACKUPS_MAX];
static int backup_count, backup_chosen;

static void backups_close(void) {
    picking_backup = false;
    focus_backups_row = true;
}

/* A row that opens something: a label, and what it is now beside it */
static bool link_row(const char *label, const char *value) {
    const float width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(label, ImVec2(width, ImGui::GetFrameHeight()), ImGuiButtonFlags_EnableNav);
    p.y += ImGui::GetStyle().FramePadding.y;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddText(p, ImGui::GetColorU32(ImGuiCol_Text), label);
    dl->AddText(ImVec2(p.x + SDL_floorf(width * 0.46f), p.y), ImGui::GetColorU32(ImGuiCol_Text), value);
    return pressed;
}

static void backups_row(void) {
    if (link_row("Save backups", "Choose...")) {
        backup_count = backups_list(backups, BACKUPS_MAX);
        picking_backup = focus_backups = true;
    }
    if (focus_backups_row) {
        focus_row();
        focus_backups_row = false;
    }
    item_cursor();
    row_help("Older copies of your in-game save. Pick one to go back to it.");
}

/* ---- Saves > Export save, Import save ---- */
static char import_path[1200], import_label[48];
static bool import_redux, import_ask;
static const char *transfer_note; /* what happened, in place of the help */

void menu_save_exported(bool ok) {
    transfer_note = ok ? "Your save was exported." : "Could not export the save. Nothing was changed.";
}

void menu_save_note(const char *text) {
    transfer_note = text;
}

void menu_save_picked(const char *path) {
    import_ask = save_import_check(path, import_label, sizeof(import_label), &import_redux);
    SDL_strlcpy(import_path, path, sizeof(import_path));
    transfer_note = import_ask ? nullptr : "That file is not a save this game can use. Your save has not changed.";
}

static const char *game_name(bool redux) {
    return redux ? "MaternalBound Redux" : "EarthBound";
}

static void import_popup(void) {
    if (import_ask) {
        ImGui::OpenPopup("Import?");
        import_ask = false;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopup("Import?", ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    const bool redux = game_variant == GAME_REDUX;
    ImVec2 p = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    draw_window_frame(ImGui::GetWindowDrawList(), p, ImVec2(p.x + size.x, p.y + size.y), applied_scale);
    ImGui::Text("Use this save in %s?", game_name(redux));
    ImGui::TextUnformatted(import_label);
    if (redux != import_redux)
        ImGui::Text("Careful: it comes from %s.", game_name(import_redux));
    ImGui::TextUnformatted("It replaces all three files. The game restarts.");
    ImGui::TextUnformatted("Your current save goes to Save backups.");
    if (ImGui::Button("Cancel"))
        ImGui::CloseCurrentPopup();
    focus_default_button();
    item_cursor();
    ImGui::SameLine(0, ImGui::GetFontSize());
    if (ImGui::Button("Import")) {
        ImGui::CloseCurrentPopup();
        if (save_import(import_path)) {
            restart_requested = true;
            platform_request_quit();
        } else {
            transfer_note = "Could not import that save. Your save has not changed.";
        }
    }
    item_cursor();
    ImGui::EndPopup();
}

static void transfer_rows(void) {
    if (link_row("Export save", "Choose where...")) {
        char label[48];
        bool redux;
        transfer_note = nullptr;
        if (save_import_check(profile.save, label, sizeof(label), &redux)) {
            char name[64];
            save_export_name(name, sizeof(name));
            save_pick_export(name);
        } else {
            transfer_note = "Nothing to export yet. Save in the game first.";
        }
    }
    item_cursor();
    row_help(transfer_note ? transfer_note : "Copy your last in-game save to a file, to play on with another device.");
    if (link_row("Import save", "Choose a file...")) {
        transfer_note = nullptr;
        save_pick_import();
    }
    item_cursor();
    row_help(transfer_note ? transfer_note : "Use a save from another device. You see what is in it first.");
    import_popup();
}

static void restore_popup(void) {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopup("Restore?", ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImVec2 p = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    draw_window_frame(ImGui::GetWindowDrawList(), p, ImVec2(p.x + size.x, p.y + size.y), applied_scale);
    ImGui::Text("Go back to %s?", backups[backup_chosen].when);
    ImGui::TextUnformatted("All three files change. The game restarts.");
    ImGui::TextUnformatted("Your current save stays in this list.");
    if (ImGui::Button("Cancel"))
        ImGui::CloseCurrentPopup();
    focus_default_button();
    item_cursor();
    ImGui::SameLine(0, ImGui::GetFontSize());
    if (ImGui::Button("Go back")) {
        ImGui::CloseCurrentPopup();
        if (backups_restore(backups[backup_chosen].file)) {
            restart_requested = true;
            platform_request_quit();
        } else {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SaturnValley",
                                     "Could not restore that backup. Your save has not changed.", menu_window);
        }
    }
    item_cursor();
    ImGui::EndPopup();
}

static void draw_backups(void) {
    if (!backup_count) {
        ImGui::TextWrapped("Nothing here yet. Each time you save in the game, the save before it is kept here.");
        return;
    }
    if (page_help)
        *page_help = "Your in-game saves from before. Pick one to go back to it.";
    const float fs = ImGui::GetFontSize();
    bool open = false;
    for (int i = 0; i < backup_count; ++i) {
        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("backup", ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight()),
                                   ImGuiButtonFlags_EnableNav)) {
            backup_chosen = i;
            open = true;
        }
        if (focus_backups) {
            focus_row();
            focus_backups = false;
        }
        p = ImVec2(p.x + 0.6f * fs, p.y + ImGui::GetStyle().FramePadding.y);
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddText(p, ImGui::GetColorU32(ImGuiCol_Text), backups[i].when);
        dl->AddText(ImVec2(p.x + 8.5f * fs, p.y), ImGui::GetColorU32(ImGuiCol_TextDisabled), backups[i].label);
        item_cursor(true);
        ImGui::PopID();
    }
    if (open)
        ImGui::OpenPopup("Restore?");
    restore_popup();
}

/* The version, and a new one if there is one */
static void update_rows(void) {
    if (update_managed()) {
        ImGui::TextDisabled("RecompLauncher keeps this up to date.");
        return;
    }
    if (!update_supported())
        return;
    const float width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton("updates", ImVec2(width, ImGui::GetFrameHeight()), ImGuiButtonFlags_EnableNav);
    const int step = row_direction();
    p.y += ImGui::GetStyle().FramePadding.y;
    ImGui::GetWindowDrawList()->AddText(p, ImGui::GetColorU32(ImGuiCol_Text), "Check for updates");
    update_set_checks(on_off(ImVec2(p.x + SDL_floorf(width * 0.46f), p.y), update_checks(), pressed, step));
    item_cursor();
    row_help("Look for a new SaturnValley once a day, and tell you when there is one.");
    if (const char *version = update_available()) {
        char text[48];
        SDL_snprintf(text, sizeof(text), "%s is out", version);
        if (link_row("Get the new version", text))
            update_open_page();
        item_cursor();
    }
}

/* ---- Controls > Change buttons ---- */

static void buttons_close(void) {
    changing_buttons = false;
    focus_buttons_row = true;
    capture_end();
    capture_note[0] = 0;
}

static void buttons_row(void) {
    if (link_row("Change buttons", "Choose..."))
        changing_buttons = focus_buttons = true;
    if (focus_buttons_row) {
        focus_row();
        focus_buttons_row = false;
    }
    item_cursor();
    row_help("Pick the keys and controller buttons for every action.");
}

static void draw_buttons_page(void) {
    const float width = ImGui::GetContentRegionAvail().x, cell = width * 0.2f, pad_cell = width * 0.26f;
    /* The page itself scrolls: the pad cursor can't enter a scrolling table */
    if (ImGui::BeginTable("binds", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Key", ImGuiTableColumnFlags_WidthFixed, cell);
        ImGui::TableSetupColumn("Alt key", ImGuiTableColumnFlags_WidthFixed, cell);
        ImGui::TableSetupColumn("Controller", ImGuiTableColumnFlags_WidthFixed, pad_cell);
        ImGui::TableHeadersRow();
        for (int a = 0; a < ACT_COUNT; a++) {
#ifdef __ANDROID__
            if (a == ACT_SCREENSHOT)
                continue; /* Android has its own */
#endif
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(bindings_action((InputAction)a)->label);
            for (int s = 0; s < 3; s++) {
                ImGui::TableNextColumn();
                binding_cell(a, s, s == SLOT_PAD ? pad_cell : cell);
                if (focus_buttons) {
                    focus_row();
                    focus_buttons = false;
                }
            }
        }
        ImGui::EndTable();
    }
}

/* ---- More > Achievements ----
 * RetroAchievements in original EarthBound (sdl2_achievements.h). */
static char sign_in_name[64], sign_in_password[128];

static void forget_password(void) {
    volatile char *p = sign_in_password;
    for (size_t i = 0; i < sizeof(sign_in_password); ++i)
        p[i] = 0;
}

static void achievements_close(void) {
    seeing_achievements = false;
    focus_achievements_row = true;
    if (sign_in_password[0] && ImGui::IsAnyItemActive())
        ImGui::ClearActiveID(); /* ImGui keeps its own copy of the field being typed in */
    forget_password();
}

static void achievements_row(void) {
    if (!achievements_supported())
        return;
    char text[32] = "Sign in...";
    switch (achievements_state()) {
    case ACHIEVEMENTS_SIGNED_OUT: break;
    case ACHIEVEMENTS_OFFLINE: SDL_strlcpy(text, "No connection", sizeof(text)); break;
    case ACHIEVEMENTS_READY: {
        int unlocked, total, unsupported;
        achievements_count(&unlocked, &total, &unsupported);
        SDL_snprintf(text, sizeof(text), "%d of %d", unlocked, total);
        break;
    }
    default: SDL_strlcpy(text, "Signing in...", sizeof(text)); break;
    }
    if (link_row("Achievements", text))
        seeing_achievements = focus_achievements = true;
    if (focus_achievements_row) {
        focus_row();
        focus_achievements_row = false;
    }
    item_cursor();
    row_help("Earn achievements with a free RetroAchievements account.");
}

/* A label and a field to type in. True on Enter. */
static bool text_row(const char *label, char *text, size_t size, ImGuiInputTextFlags flags) {
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float left = ImGui::GetCursorPosX(), width = ImGui::GetContentRegionAvail().x;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(left + SDL_floorf(width * 0.32f));
    ImGui::SetNextItemWidth(-1);
    ImGui::PushID(label);
    const bool done = ImGui::InputText("##field", text, size, flags | ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::PopID();
    /* The arrow goes beside the label, not over the text */
    if (!cursor_drawn && (ImGui::IsItemHovered() || ImGui::IsItemActive())) {
        cursor_drawn = true;
        draw_cursor(ImVec2(start.x - 0.6f * ImGui::GetFontSize(), start.y + ImGui::GetStyle().FramePadding.y));
    }
    return done;
}

static void draw_sign_in(void) {
    static bool to_password;
    if (page_help)
        *page_help = achievements_error()[0]
                         ? achievements_error()
                         : "Your password goes to RetroAchievements once and is not kept on this device.";
    if (text_row("Name", sign_in_name, sizeof(sign_in_name), ImGuiInputTextFlags_CharsNoBlank))
        to_password = true;
    if (focus_achievements) {
        focus_row();
        focus_achievements = false;
    }
    if (to_password)
        ImGui::SetKeyboardFocusHere();
    to_password = false;
    bool go = text_row("Password", sign_in_password, sizeof(sign_in_password), ImGuiInputTextFlags_Password);
    ImGui::BeginDisabled(!sign_in_name[0] || !sign_in_password[0]);
    go |= link_row("Sign in", "");
    item_cursor();
    ImGui::EndDisabled();
    if (link_row("Make a free account", "Open website..."))
        achievements_open_sign_up();
    item_cursor();
    row_help("Opens retroachievements.org in your browser.");
    if (!page_help && achievements_error()[0])
        ImGui::TextWrapped("%s", achievements_error());
    if (go && sign_in_name[0] && sign_in_password[0]) {
        achievements_sign_in(sign_in_name, sign_in_password);
        forget_password();
        focus_achievements = true;
    }
}

static void draw_achievements(void) {
    static AchievementsState shown = ACHIEVEMENTS_SIGNED_OUT;
    static const Achievement *list;
    static int count;
    const AchievementsState now = achievements_state();
    if (now != shown)
        focus_achievements = true;
    if (now != ACHIEVEMENTS_READY) {
        shown = now;
        if (now == ACHIEVEMENTS_SIGNED_OUT) {
            draw_sign_in();
        } else {
            ImGui::TextWrapped("%s", now == ACHIEVEMENTS_OFFLINE
                                         ? "Could not reach RetroAchievements. It will try again in a minute."
                                         : "Signing in...");
        }
        return;
    }
    if (focus_achievements) /* the page just opened */
        count = achievements_refresh(&list);
    shown = now;
    int unlocked, total, unsupported;
    achievements_count(&unlocked, &total, &unsupported);
    static char help[352];
    if (const char *paused = achievements_paused())
        SDL_strlcpy(help, paused, sizeof(help));
    else if (unsupported)
        SDL_snprintf(help, sizeof(help), "%s: %d of %d unlocked. %d can't be earned in SaturnValley yet.",
                     achievements_user(), unlocked, total, unsupported);
    else
        SDL_snprintf(help, sizeof(help), "%s: %d of %d unlocked.", achievements_user(), unlocked, total);
    if (page_help)
        *page_help = help;
    if (!count)
        ImGui::TextWrapped("There are no achievements for this game.");
    const float fs = ImGui::GetFontSize();
    for (int i = 0; i < count; ++i) {
        const Achievement &a = list[i];
        ImGui::PushID(i);
        const float width = ImGui::GetContentRegionAvail().x;
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("achievement", ImVec2(width, ImGui::GetFrameHeight()), ImGuiButtonFlags_EnableNav);
        if (focus_achievements) {
            focus_row();
            focus_achievements = false;
        }
        /* The list is long: up from its first row goes to the buttons below */
        if (!i && ImGui::IsItemFocused() && (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false) ||
                                             ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp, false))) {
            ImGui::NavMoveRequestCancel();
            focus_sign_out = true;
        }
        p = ImVec2(p.x + 0.6f * fs, p.y + ImGui::GetStyle().FramePadding.y);
        char side[32];
        if (a.unlocked)
            SDL_strlcpy(side, "Done", sizeof(side));
        else if (!a.supported)
            SDL_strlcpy(side, "Not yet", sizeof(side));
        else
            SDL_snprintf(side, sizeof(side), "%s", a.progress);
        const float right = p.x + width - 0.8f * fs - ImGui::CalcTextSize(side).x;
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImU32 ink = ImGui::GetColorU32(a.supported && !a.unlocked ? ImGuiCol_Text : ImGuiCol_TextDisabled);
        dl->PushClipRect(p, ImVec2(right - 0.3f * fs, p.y + 1.2f * fs), true);
        dl->AddText(p, ink, a.title);
        dl->PopClipRect();
        dl->AddText(ImVec2(right, p.y), ink, side);
        item_cursor(true);
        if (page_help && ImGui::IsItemHovered() && !achievements_paused()) {
            SDL_snprintf(help, sizeof(help), "%s (%d)%s", a.about, a.points,
                         a.supported ? "" : " Can't be earned in SaturnValley yet.");
        }
        ImGui::PopID();
    }
}

/* ---- Video > Screen effects ----
 * A narrow page at the left edge, so the game shows each change. */

static void effects_page_close(void) {
    choosing_effects = false;
    focus_effects_row = focus_on_open = true;
}

/* The row on the Video page: what is on, and the way to the page */
static void effects_row(void) {
    const float width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("effects", ImVec2(width, ImGui::GetFrameHeight()), ImGuiButtonFlags_EnableNav))
        choosing_effects = focus_effects = true;
    /* A window that comes back picks a row by itself first */
    if (focus_effects_row && !ImGui::IsWindowAppearing()) {
        focus_row();
        focus_effects_row = false;
    }
    const int screen = settings_get(SETTING_EFFECT_SCREEN);
    const bool other = settings_get(SETTING_EFFECT_COLOURS) || settings_get(SETTING_EFFECT_CURVE) ||
                       settings_get(SETTING_EFFECT_MINIATURE);
    p.y += ImGui::GetStyle().FramePadding.y;
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const ImU32 light = ImGui::GetColorU32(ImGuiCol_Text);
    dl->AddText(p, light, "Screen effects");
    dl->AddText(ImVec2(p.x + SDL_floorf(width * 0.46f), p.y), light,
                screen ? settings_info(SETTING_EFFECT_SCREEN)->choices[screen] : other ? "On" : "Choose...");
    item_cursor();
    row_help("Make the picture look like an old TV, an arcade or a handheld, or change its colors.");
}

static void draw_effects_page(void) {
    ImGuiViewport *vp = ImGui::GetMainViewport();
    const float fs = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + fs * 0.5f, vp->GetCenter().y), ImGuiCond_Always, ImVec2(0, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(SDL_min(vp->Size.x - fs, fs * 15.5f), 0), ImGuiCond_Always);
    if (focus_effects)
        ImGui::SetNextWindowFocus();
    if (ImGui::Begin("Screen effects", nullptr,
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
        draw_window_frame(ImGui::GetWindowDrawList(), wp, ImVec2(wp.x + ws.x, wp.y + ws.y), applied_scale);
        cursor_drawn = false;
        ImGui::TextDisabled("Screen effects");
        ImGui::Separator();
        ImGui::Spacing();
        static const char *help = "";
        page_help = &help;
        for (int i = SETTING_EFFECT_SCREEN; i <= SETTING_EFFECT_MINIATURE; ++i) {
            /* Strength belongs to the screen above it */
            ImGui::BeginDisabled(i == SETTING_EFFECT_STRENGTH && !settings_get(SETTING_EFFECT_SCREEN));
            setting_widget((SettingId)i);
            ImGui::EndDisabled();
            if (focus_effects) {
                focus_row();
                focus_effects = false;
            }
        }
        page_help = nullptr;
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        /* Always three lines, so the page keeps its size */
        const float help_top = ImGui::GetCursorPosY();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", help);
        ImGui::PopStyleColor();
        ImGui::SetCursorPosY(help_top + 3 * ImGui::GetTextLineHeightWithSpacing());
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("Back"))
            effects_page_close();
        item_cursor();
        ImGui::SameLine(0, fs);
        if (ImGui::Button("All off"))
            for (int i = SETTING_EFFECT_SCREEN; i <= SETTING_EFFECT_MINIATURE; ++i)
                settings_set((SettingId)i, settings_default((SettingId)i));
        item_cursor();
        const ImGuiKey pad_back = ImGui::GetIO().ConfigNavSwapGamepadButtons ? ImGuiKey_GamepadFaceDown
                                                                             : ImGuiKey_GamepadFaceRight;
        if (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) && !ImGui::IsAnyItemActive() &&
            (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NavEnableGamepad) && ImGui::IsKeyPressed(pad_back, false))
            effects_page_close();
    }
    ImGui::End();
}

/* Back leaves the page for the tabs, and the tabs for the game. With the mouse it just closes. */
static void menu_back(void) {
    if (narrow ? page_open : focus_marked && !tabs_focused) {
        focus_tabs = true;
        page_open = false;
    }
    else
        close_requested = true;
}

/* What a page is for, shown while the cursor is on its tab */
static const char *tab_help(const char *tab) {
    if (randomizer_active() && !SDL_strcmp(tab, "More")) {
        static char playing[64];
        SDL_snprintf(playing, sizeof(playing), "You are playing randomizer code %s.", randomizer_active_code());
        return playing;
    }
    static const char *const text[][2] = {
        {"Video", "How the picture looks."},
        {"Audio", "Volume, and when the game makes sound."},
        {"Controls", "Keys, controllers and what the buttons do."},
        {"Enhancements", "Optional extras. With them off, it plays like the original."},
        {"Cheats", "Everything here starts off."},
        {"Mods", "Pick a name to move it. Later mods win. Changes apply after a restart."},
        {"Saves", "Save or go back to a moment. Loading replaces what you are playing now."},
        {"More", "This is SaturnValley " SV_VERSION_NAME " (" SV_VERSION ")."},
    };
    for (const auto &entry : text)
        if (SDL_strcmp(entry[0], tab) == 0)
            return entry[1];
    return "";
}

static void draw_menu(void) {
    ImGuiViewport *vp = ImGui::GetMainViewport();
#ifdef SV_ANDROID_MENU
    static float menu_height;
    float top = SDL_max(0.0f, SDL_floorf((vp->Size.y - menu_height) * 0.5f));
#else
    float top = SDL_max(0.0f, (vp->Size.y - 610 * applied_scale) * 0.5f);
#endif
    ImGui::SetNextWindowPos(ImVec2(vp->GetCenter().x, vp->Pos.y + top),
                            ImGuiCond_Always, ImVec2(0.5f, 0));
    ImGui::SetNextWindowSize(ImVec2(SDL_min(vp->Size.x, ImGui::GetFontSize() * MENU_WIDTH), 0), ImGuiCond_Always);
    if (focus_on_open) {
        ImGui::SetNextWindowFocus();
        focus_on_open = false;
    }
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::Begin("SaturnValley Settings", nullptr, flags)) {
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        draw_window_frame(ImGui::GetWindowDrawList(), wp, ImVec2(wp.x + ws.x, wp.y + ws.y), applied_scale);
#ifdef SV_ANDROID_MENU
        menu_height = ws.y;
#endif
        cursor_drawn = false;
        /* Pad: L/R switch tabs from anywhere, and Back closes the menu as Esc
         * does (a dropdown open or a button being bound takes Back first). */
        const bool pad_free = !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
                              capture_action < 0 && !ImGui::IsAnyItemActive();
        const ImGuiKey pad_back = ImGui::GetIO().ConfigNavSwapGamepadButtons ? ImGuiKey_GamepadFaceDown
                                                                             : ImGuiKey_GamepadFaceRight;
        if (pad_free && (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NavEnableGamepad)) {
            const int count = IM_ARRAYSIZE(tabs);
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false))
                current_tab = (current_tab + count - 1) % count;
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false))
                current_tab = (current_tab + 1) % count;
            if (page_open && narrow && (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) ||
                                        ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)))
                enter_page = true;
            if (ImGui::IsKeyPressed(pad_back, false)) {
                if (picking_item)
                    item_picker_close();
                else if (setting_level)
                    level_page_close();
                else if (picking_backup)
                    backups_close();
                else if (changing_buttons)
                    buttons_close();
                else if (seeing_achievements)
                    achievements_close();
                else
                    menu_back();
            }
        }
        ImVec2 tab_cursor = ImGui::GetCursorScreenPos();
        /* The table of buttons needs the whole width sooner than the other pages */
        const float fs = ImGui::GetFontSize();
        narrow = vp->Size.x < 20 * fs;
        const bool show_tabs = narrow ? !page_open : !changing_buttons || vp->Size.x >= 28 * fs;
        if (show_tabs) {
            ImGui::BeginGroup();
            tab_cursor = draw_tab_list();
            ImGui::EndGroup();
            const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            const float x = SDL_floorf(hi.x + 0.3f * fs);
            if (!narrow)
                ImGui::GetWindowDrawList()->AddLine(ImVec2(x, lo.y), ImVec2(x, hi.y),
                                                    ImGui::GetColorU32(ImGuiCol_Separator));
            ImGui::SameLine(0, 1.3f * fs);
        } else {
            tabs_focused = false;
        }
        const bool show_page = !narrow || page_open;
        ImGui::BeginGroup();
        const char *tab = tabs[current_tab];
        const auto on = [tab](const char *name) { return SDL_strcmp(tab, name) == 0; };
        if (!on("Cheats"))
            picking_item = focus_give_row = setting_level = focus_level_row = false;
        if (!on("Saves")) {
            confirm_slot = 0;
            picking_backup = focus_backups_row = false;
        }
        if (!on("Controls"))
            changing_buttons = focus_buttons_row = false;
        if (!on("More")) {
            if (seeing_achievements)
                achievements_close();
            focus_achievements_row = false;
        }
        const bool list = picking_item || setting_level || picking_backup || changing_buttons || seeing_achievements; /* a page inside the tab */

        /* The smallest window has no room for the help: there it pops up beside the row */
        const float row = ImGui::GetFrameHeightWithSpacing(), line = ImGui::GetTextLineHeightWithSpacing();
#ifdef SV_ANDROID_MENU
        const bool compact = vp->Size.y < ImGui::GetFontSize() * MENU_HEIGHT;
#else
        const bool compact = vp->Size.y < ImGui::GetFontSize() * 19;
#endif
        const char *help = tab_help(tab);
        page_help = compact ? nullptr : &help;
        float height = PAGE_ROWS * row;
        if (compact)
            height = SDL_min(height, vp->Size.y - ImGui::GetCursorPosY() - row - 1.3f * ImGui::GetFontSize());
        ImGui::PushID(picking_item ? "items" : setting_level ? "level" : picking_backup ? "backups" : changing_buttons ? "buttons"
                      : seeing_achievements ? "achievements" : tab);
        ImGui::BeginChild("page", ImVec2(0, height), ImGuiChildFlags_NavFlattened); /* the pad cursor walks into it */
        if (!show_page) {
            /* only the tabs */
        } else if (picking_item) {
            draw_item_picker();
        } else if (setting_level) {
            draw_level_page();
        } else if (picking_backup) {
            draw_backups();
        } else if (changing_buttons) {
            draw_buttons_page();
        } else if (seeing_achievements) {
            draw_achievements();
        } else {
            if (on("Saves") && !boss_rush_active)
                draw_states();
            if (on("Saves") && boss_rush_active)
                ImGui::TextWrapped("A boss rush is played in one sitting, so there is nothing to save. Your own games are safe.");
            if (on("More"))
                restart_button(true);
            if (on("Controls"))
                buttons_row();
            if (on("Cheats")) {
                heal_row();
                money_row();
                give_row();
                level_row();
            }
            for (int i = 0; i < SETTING_COUNT; i++) {
                const SettingInfo *info = settings_info((SettingId)i);
#ifdef SV_ANDROID_MENU
                if (i == SETTING_FULLSCREEN || i == SETTING_WINDOW_SCALE)
                    continue;
#endif
                if (settings_used((SettingId)i) && info->tab && on(info->tab))
                    setting_widget((SettingId)i);
            }
            if (on("Video"))
                effects_row();
#ifdef EB_RUNTIME_ASSETS
            if (on("Mods"))
                draw_mods();
#endif
            if (on("Saves") && backups_enabled() && !boss_rush_active)
                backups_row();
            /* An adventure's save belongs to its code */
            if (on("Saves") && backups_enabled() && !randomizer_active() && !boss_rush_active)
                transfer_rows();
            if (on("More")) {
                achievements_row();
                update_rows();
                if (randomizer_active()) {
                    if (link_row("Spoilers", "Open..."))
                        randomizer_open_spoilers();
                    item_cursor();
                    row_help("A text file with everything the randomizer changed in this adventure.");
                }
#ifndef __ANDROID__
                if (link_row("Screenshots", "Open folder..."))
                    screenshot_open_folder();
                item_cursor();
                row_help("See the pictures you saved with the screenshot button.");
#endif
                if (allow_setup)
                    restart_button(false, true);
                reset_row();
            }
        }
        ImGui::EndChild();
        ImGui::PopID();
        ImGui::EndGroup();
        enter_page = false; /* a page without rows */
        page_help = nullptr;
        if (!compact) {
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            char text[160];
            if (changing_buttons && capture_note[0]) {
                help = capture_note;
            } else if (on("Video") && help == settings_info(SETTING_ASPECT)->help) {
                int rw, rh;
                viewport_requested(&rw, &rh);
                if (rw != EB_VIEWPORT_WIDTH || rh != EB_VIEWPORT_HEIGHT) {
                    SDL_snprintf(text, sizeof(text), "Now %dx%d. Next map: %dx%d. Walk through a door to switch.",
                                 EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT, rw, rh);
                    help = text;
                }
            } else if (on("Controls") && help == tab_help(tab) && input_pad_description(0)) {
                SDL_snprintf(text, sizeof(text), "Connected: %s", input_pad_description(0));
                help = text;
            }
            /* Always two lines, so the menu keeps its size */
            const float top_y = ImGui::GetCursorPosY();
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s", help);
            ImGui::PopStyleColor();
            ImGui::SetCursorPosY(top_y + 2 * line);
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (list || (narrow && page_open)) {
            if (ImGui::Button("Back")) {
                if (picking_item)
                    item_picker_close();
                else if (setting_level)
                    level_page_close();
                else if (picking_backup)
                    backups_close();
                else if (changing_buttons)
                    buttons_close();
                else if (seeing_achievements)
                    achievements_close();
                else
                    menu_back();
            }
            item_cursor();
            ImGui::SameLine(0, ImGui::GetFontSize());
        }
#ifndef __ANDROID__
        if (picking_backup) {
            if (ImGui::Button("Open folder"))
                backups_open_folder();
            item_cursor();
            ImGui::SameLine(0, ImGui::GetFontSize());
        }
#endif
        if (seeing_achievements && achievements_state() != ACHIEVEMENTS_SIGNED_OUT &&
            achievements_state() != ACHIEVEMENTS_SIGNING_IN) {
            if (ImGui::Button("Sign out")) {
                achievements_sign_out();
                focus_achievements = true;
            }
            if (focus_sign_out)
                focus_row();
            focus_sign_out = false;
            item_cursor();
            ImGui::SameLine(0, ImGui::GetFontSize());
        }
        if (changing_buttons) {
            if (ImGui::Button("Reset buttons")) {
                bindings_reset();
                settings_save();
                capture_end();
                capture_note[0] = 0;
            }
            item_cursor();
            ImGui::SameLine(0, ImGui::GetFontSize());
        }
#ifdef EB_RUNTIME_ASSETS
        if (on("Mods")) {
            restart_button(false);
            ImGui::SameLine(0, ImGui::GetFontSize());
        }
#endif
        if (ImGui::Button("Close"))
            menu_set_open(false);
        item_cursor();
        ImGui::SameLine(0, ImGui::GetFontSize());
        quit_button();
#ifdef __ANDROID__
        const bool touch = input_last_device() != INPUT_DEVICE_PAD; /* there is no F1 key to press */
#else
        const bool touch = false;
#endif
        if (!touch && ImGui::GetContentRegionAvail().x >= ImGui::GetFontSize() * 20) {
            ImGui::SameLine(0, ImGui::GetFontSize());
            ImGui::AlignTextToFramePadding();
            glyph_menu_toggle();
            ImGui::SameLine();
            ImGui::TextDisabled("closes");
        }
        if (!cursor_drawn)
            draw_cursor(tab_cursor);
    }
    ImGui::End();
}

/* Changing Window size or Fullscreen moves the window under a still pointer.
 * ImGui takes that for a mouse move and stops marking the focused row, so keep
 * the mark until the window has settled. Call after NewFrame. */
static void keep_focus_mark(void) {
    static SDL_Rect last;
    static Uint32 settled_at;
    ImGuiContext &g = *ImGui::GetCurrentContext();
    SDL_Rect now;
    SDL_GetWindowPosition(menu_window, &now.x, &now.y);
    SDL_GetWindowSize(menu_window, &now.w, &now.h);
    if (!SDL_RectEquals(&now, &last))
        settled_at = SDL_GetTicks() + 300;
    last = now;
    if (SDL_TICKS_PASSED(SDL_GetTicks(), settled_at))
        focus_marked = g.NavHighlightItemUnderNav;
    else if (focus_marked)
        g.NavHighlightItemUnderNav = true;
}

/* A short notice after a quick save or load, so F6/F7 show what happened */
static char notice_text[96];
static Uint32 notice_until;
static uint32_t notice_seen;

static void poll_notice(void) {
    if (int shot = screenshot_result()) {
        SDL_strlcpy(notice_text, shot > 0 ? "Screenshot saved" : "Screenshot failed", sizeof(notice_text));
        notice_until = SDL_GetTicks() + 2500;
    }
    static uint32_t autosaves_seen;
    if (autosave_count() != autosaves_seen) {
        autosaves_seen = autosave_count();
        SDL_strlcpy(notice_text, "Autosaved", sizeof(notice_text));
        notice_until = SDL_GetTicks() + 1500;
    }
    uint32_t done = host_capture_finished();
    if (done == notice_seen)
        return;
    notice_seen = done;
    bool ok = host_capture_status() == HOST_CAPTURE_COMMITTED;
    const char *text = host_capture_last_was_load()
                           ? (ok ? "Quick save loaded" : "No quick save to load. Older versions' quick saves can't be loaded.")
                           : (ok ? "Quick saved" : "Quick save failed");
    if (finished_slot) {
        const char *result = host_capture_last_was_load()
            ? (ok ? "Loaded" : "Load failed") : (ok ? "Saved" : "Save failed");
        if (finished_slot == AUTOSAVE_SLOT)
            SDL_snprintf(notice_text, sizeof(notice_text), "Autosave - %s", result);
        else
            SDL_snprintf(notice_text, sizeof(notice_text), "Slot %d - %s", finished_slot, result);
        finished_slot = 0;
    } else {
        SDL_strlcpy(notice_text, text, sizeof(notice_text));
    }
    notice_until = SDL_GetTicks() + 2500;
}

/* Once per launch, for players who skip the main menu */
static void poll_update(void) {
    static bool told;
    const char *version = told ? nullptr : update_available();
    if (!version || notice_until || hint_until || menu_open)
        return;
    told = true;
    SDL_snprintf(notice_text, sizeof(notice_text), "SaturnValley %s is out. Get it in settings, More", version);
    notice_until = SDL_GetTicks() + 6000;
}

static void draw_notice(void) {
    ImGuiViewport *vp = ImGui::GetMainViewport();
    float pad = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + pad, vp->Pos.y + vp->Size.y - pad), ImGuiCond_Always,
                            ImVec2(0.0f, 1.0f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("notice", nullptr, flags)) {
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        draw_window_frame(ImGui::GetWindowDrawList(), wp, ImVec2(wp.x + ws.x, wp.y + ws.y), applied_scale);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(notice_text);
    }
    ImGui::End();
}

/* An unlocked achievement, with its picture */
static AchievementPopup popup;
static SDL_Texture *popup_badge;
static Uint32 popup_until;

static bool poll_popup(void) {
    if (popup_until && SDL_TICKS_PASSED(SDL_GetTicks(), popup_until)) {
        popup_until = 0;
        if (popup_badge)
            SDL_DestroyTexture(popup_badge);
        popup_badge = nullptr;
    }
    if (popup_until || menu_open || !achievements_popup(&popup))
        return popup_until != 0;
    popup_until = SDL_GetTicks() + 5000;
    if (popup.badge) {
        popup_badge = SDL_CreateTexture(menu_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC,
                                        popup.badge_w, popup.badge_h);
        if (popup_badge)
            SDL_UpdateTexture(popup_badge, nullptr, popup.badge, popup.badge_w * 4);
        SDL_free(popup.badge);
        popup.badge = nullptr;
    }
    return true;
}

static void draw_popup(void) {
    ImGuiViewport *vp = ImGui::GetMainViewport();
    const float fs = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + fs, vp->Pos.y + fs), ImGuiCond_Always);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("achievement", nullptr, flags)) {
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        draw_window_frame(ImGui::GetWindowDrawList(), wp, ImVec2(wp.x + ws.x, wp.y + ws.y), applied_scale);
        if (popup_badge) {
            const float side = SDL_floorf(2 * ImGui::GetTextLineHeightWithSpacing());
            ImGui::Image((ImTextureID)(intptr_t)popup_badge, ImVec2(side, side));
            ImGui::SameLine();
        }
        ImGui::BeginGroup();
        ImGui::TextDisabled("%s", popup.heading);
        ImGui::TextUnformatted(popup.title);
        ImGui::EndGroup();
    }
    ImGui::End();
}

static bool paused_banner;

void menu_set_paused(bool paused) {
    paused_banner = paused;
}

static void draw_paused(void) {
    ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("paused", nullptr, flags)) {
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        draw_window_frame(ImGui::GetWindowDrawList(), wp, ImVec2(wp.x + ws.x, wp.y + ws.y), applied_scale);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Paused");
    }
    ImGui::End();
}

static void draw_hint(void) {
    ImGuiViewport *vp = ImGui::GetMainViewport();
    float pad = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x - pad, vp->Pos.y + vp->Size.y - pad),
                            ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("hint", nullptr, flags)) {
        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();
        draw_window_frame(ImGui::GetWindowDrawList(), wp, ImVec2(wp.x + ws.x, wp.y + ws.y), applied_scale);
        ImGui::AlignTextToFramePadding();
#ifdef __ANDROID__
        if (input_last_device() != INPUT_DEVICE_PAD) {
            ImGui::TextUnformatted("Tap Menu for settings");
            ImGui::End();
            return;
        }
#endif
        ImGui::TextUnformatted("Press");
        ImGui::SameLine();
        glyph_menu_toggle();
        ImGui::SameLine();
        ImGui::TextUnformatted("for settings");
    }
    ImGui::End();
}

#include "sdl2_selector.inl"

#ifdef __ANDROID__
void menu_companion_states(void) {
    if (capture_action >= 0 || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;
    current_tab = IM_ARRAYSIZE(tabs) - 2; /* Saves */
    menu_set_open(true);
}
#endif

void menu_render(void) {
    if (!ready)
        return;
#ifdef __ANDROID__
    companion_tick(true);
    save_pick_update();
#endif
    bool hint = hint_until != 0;
    if (hint && SDL_TICKS_PASSED(SDL_GetTicks(), hint_until)) {
        hint_until = 0;
        hint = false;
        settings_set(SETTING_MENU_HINT_SHOWN, 1);
    }
    poll_notice();
    poll_update();
    bool notice = notice_until != 0;
    if (notice && SDL_TICKS_PASSED(SDL_GetTicks(), notice_until)) {
        notice_until = 0;
        notice = false;
    }
    const bool unlocked = poll_popup();
    const bool fast = game_is_fast_forward() && !menu_open && !paused_banner;
    const bool back = host_rewinding() && !menu_open && !paused_banner;
    if (!menu_open && !hint && !notice && !unlocked && !paused_banner && !fast && !back)
        return;
    if (!ImGui::GetIO().FontDefault && font_get_glyph(FONT_ID_NORMAL, 0))
        install_menu_font();
    update_scale();
    apply_theme();
    /* No pad navigation while a pad button is being captured, and until every
     * button is let go after (the press would also move the menu) */
    const bool capturing_pad = capture_action >= 0 && capture_slot == SLOT_PAD;
    if (capturing_pad)
        suspend_pad_nav(); /* after it, wait for the bound button to be let go */
    bool want_suspend = capturing_pad ||
                        (pad_nav_suspended && suspend_held());
    if (want_suspend != pad_nav_suspended) {
        pad_nav_suspended = want_suspend;
        if (want_suspend)
            ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
        else
            ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    }
    if (capture_action >= 0 && SDL_TICKS_PASSED(SDL_GetTicks(), capture_started + 6000))
        capture_end(); /* nothing pressed: give up */
    /* Confirm with the button the game confirms with: on Nintendo pads A is
     * on the right, so swap ImGui's bottom = activate, right = back. */
    ImGui::GetIO().ConfigNavSwapGamepadButtons = input_last_pad_style() == PADSTYLE_NINTENDO;
    if (pointer_active)
        ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    else
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouse;
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
    keep_focus_mark();
    if (fast || back) {
        char label[32] = "Fast Forward";
        if (back) {
            const unsigned left = rewind_steps_left() * REWIND_INTERVAL / 60;
            SDL_snprintf(label, sizeof(label), "Rewind %u:%02u", left / 60, left % 60);
        }
        ImGuiViewport *vp = ImGui::GetMainViewport();
        float pad = ImGui::GetFontSize() * .3f;
        ImVec2 size = ImGui::CalcTextSize(label);
        ImVec2 pos(vp->Pos.x + vp->Size.x - size.x - 3 * pad, vp->Pos.y + pad);
        ImDrawList *draw = ImGui::GetForegroundDrawList();
        draw->AddRectFilled(pos, ImVec2(pos.x + size.x + 2 * pad, pos.y + size.y + pad),
                            IM_COL32(15, 12, 40, 225), pad);
        draw->AddText(ImVec2(pos.x + pad, pos.y + pad / 2), IM_COL32(255, 233, 165, 255), label);
    }
    if (menu_open)
        debug_pad_nav();
    if (menu_open && choosing_effects)
        draw_effects_page();
    else if (menu_open)
        draw_menu();
    else if (hint)
        draw_hint();
    if (notice && !menu_open)
        draw_notice();
    if (unlocked && !menu_open)
        draw_popup();
    if (paused_banner && !menu_open)
        draw_paused();
    ImGui::Render();
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), menu_renderer);
    if (close_requested) {
        close_requested = false;
        menu_set_open(false);
    }
}
