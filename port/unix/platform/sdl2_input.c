#include "platform/platform.h"
#include "include/pad.h"
#include "sdl2_video.h"
#include "sdl2_menu.h"
#include "sdl2_settings.h"
#include "sdl2_audio.h"
#include "sdl2_achievements.h"
#include "sdl2_bindings.h"
#include "sdl2_input.h"
#include "sdl2_enemy_book.h"
#include "sdl2_rumble.h"
#include "sdl2_screenshot.h"
#include "game/cheats.h"
#include "game/qol.h"
#include "core/mode_stack.h"
#include <SDL.h>
#include <signal.h>

static uint16_t pad_state;
static uint16_t pad_prev;
static uint16_t aux_state;
static uint16_t live_pad; /* this frame's pad from the keyboard and pads, before a script */
static bool text_mode; /* naming keyboard: modifier keys are typing, not buttons */
static volatile sig_atomic_t quit_requested;

/* ---- Devices ----
 * Game controllers are opened as they are plugged in (SDL sends an ADDED event
 * for each pad present at start-up too). Every open pad drives the same SNES
 * pad, as does the keyboard. */
#define MAX_PADS 8
#define TRIGGER_PRESSED 16000  /* triggers as buttons */
static SDL_GameController *pads[MAX_PADS];
static uint8_t trigger_held[MAX_PADS];

/* Scripted playback (sdl2_input_script.c) */
bool input_script_active(void);
uint16_t input_script_next(uint16_t *aux);
/* Headless recording (sdl2_record.c) */
void record_frame(void);

/* Global mode flags */
bool platform_headless = false;
bool platform_skip_intro = false;
int platform_max_frames = 0;

static void signal_handler(int sig) {
    (void)sig;
    quit_requested = 1;
}

bool platform_input_init(void) {
    pad_state = 0;
    pad_prev = 0;
    aux_state = 0;
    text_mode = false;
    quit_requested = 0;
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    /* Pad buttons by position on every pad (Nintendo layouts are handled in
     * sdl2_bindings.c, by label); pads present now arrive as ADDED events */
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
    SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
    return true;
}

void platform_input_shutdown(void) {
    for (int i = 0; i < MAX_PADS; i++) {
        if (pads[i])
            SDL_GameControllerClose(pads[i]);
        pads[i] = NULL;
    }
}

static InputDevice last_device = INPUT_DEVICE_KEYBOARD;
static uint16_t menu_held_pad, menu_held_aux;
static PadStyle last_pad_style = PADSTYLE_XBOX;

/* Mouse pointer, in game-picture pixels (viewport coordinates), and its
 * per-frame edges (sdl2_video.c maps the window pixel to the picture) */
static bool mouse_valid;
static bool mouse_injected; /* scripted playtest pointer (headless) */

/* Scripted playtest Run action ('run on|off' in an input script) */
static bool run_injected, run_injected_held;
static bool rewind_injected; /* 'rewind on|off' */
static int mouse_x, mouse_y;
static bool mouse_moved, mouse_clicked;
/* Right button held over the game picture: works as B (back out of menus) */
static bool mouse_back_held;

/* Text typed this frame (naming keyboard): printable ASCII from SDL_TEXTINPUT
 * and '\b' from the Backspace key. Scripted playtests inject it like the
 * mouse, after the poll's event loop. */
#define TEXT_INPUT_MAX 32
static char text_buf[TEXT_INPUT_MAX + 1];
static int text_len;

static bool text_modifier_key(SDL_Scancode sc) {
    switch (sc) {
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT:
    case SDL_SCANCODE_LCTRL:  case SDL_SCANCODE_RCTRL:
    case SDL_SCANCODE_LALT:   case SDL_SCANCODE_RALT:
    case SDL_SCANCODE_LGUI:   case SDL_SCANCODE_RGUI:
        return true;
    default:
        return false;
    }
}

static void text_append(char c) {
    if (text_len < TEXT_INPUT_MAX)
        text_buf[text_len++] = c;
    text_buf[text_len] = '\0';
}

static void pad_added(int device_index) {
    if (!SDL_IsGameController(device_index))
        return;
    SDL_GameController *pad = SDL_GameControllerOpen(device_index);
    if (!pad)
        return;
    for (int i = 0; i < MAX_PADS; i++) {
        if (pads[i] == pad) {
            /* SDL returns the same pointer with another reference on reopen. */
            SDL_GameControllerClose(pad);
            return;
        }
    }
    for (int i = 0; i < MAX_PADS; i++) {
        if (!pads[i]) {
            trigger_held[i] = 0;
            pads[i] = pad;
            return;
        }
    }
    SDL_GameControllerClose(pad);
}

static void pad_removed(SDL_JoystickID id) {
    for (int i = 0; i < MAX_PADS; i++) {
        if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == id) {
            SDL_GameControllerClose(pads[i]);
            pads[i] = NULL;
        }
    }
}

int input_trigger_press(const SDL_ControllerAxisEvent *axis) {
    SDL_GameController *pad = SDL_GameControllerFromInstanceID(axis->which);
    if (pad)
        for (int i = 0; i < MAX_PADS; i++)
            if (pads[i] == pad)
                return bindings_trigger_press(&trigger_held[i], axis->axis, axis->value);
    return PADIN_NONE;
}

bool input_rumble(int strength, int ms) {
    bool any = false;
    const Uint16 force = (Uint16)(0xFFFF * strength / 100);
    for (int i = 0; i < MAX_PADS; i++)
        if (pads[i] && SDL_GameControllerHasRumble(pads[i]))
            any |= SDL_GameControllerRumble(pads[i], force, force, (Uint32)ms) == 0;
    return any;
}

static void note_pad_used(SDL_JoystickID id) {
    SDL_GameController *pad = SDL_GameControllerFromInstanceID(id);
    last_device = INPUT_DEVICE_PAD;
    if (pad)
        last_pad_style = bindings_pad_style(pad);
}

/* How far the left stick goes before it counts as a D-pad. 5 is halfway. */
static int stick_deadzone(void) {
    return (10 - settings_get(SETTING_STICK_SENSITIVITY)) * 3200;
}

int input_menu_deadzone(void) {
    int deadzone = stick_deadzone();
    return deadzone > 16000 ? deadzone : 16000;
}

StickDirection input_menu_stick(void) {
    static StickDirection held[MAX_PADS];
    StickDirection result = STICK_NONE;
    for (int i = 0; i < MAX_PADS; i++) {
        held[i] = !pads[i] ? STICK_NONE :
            bindings_menu_stick(held[i], SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_LEFTX),
                                SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_LEFTY), input_menu_deadzone());
        if (held[i]) result = held[i];
    }
    return result;
}

/* Which pad inputs (label space) are held on any open pad, as a bit set
 * indexed by pad input (buttons 0..63, triggers 64/65) */
typedef struct { uint64_t buttons; uint8_t triggers; int16_t stick_x, stick_y; } PadHeld;

static PadHeld pads_held(void) {
    PadHeld h = {0, 0, 0, 0};
    for (int i = 0; i < MAX_PADS; i++) {
        SDL_GameController *pad = pads[i];
        if (!pad)
            continue;
        PadStyle style = bindings_pad_style(pad);
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX && b < 64; b++)
            if (SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)b))
                h.buttons |= (uint64_t)1 << bindings_pad_input_from_sdl(b, style);
        if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > TRIGGER_PRESSED)
            h.triggers |= 1;
        if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > TRIGGER_PRESSED)
            h.triggers |= 2;
        int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        int y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
        int dx, dy;
        bindings_stick_direction(x, y, stick_deadzone(), &dx, &dy);
        if (dx) h.stick_x = (int16_t)dx;
        if (dy) h.stick_y = (int16_t)dy;
    }
    return h;
}

static bool padin_held(const PadHeld *h, int padin) {
    if (padin == PADIN_LEFT_TRIGGER) return (h->triggers & 1) != 0;
    if (padin == PADIN_RIGHT_TRIGGER) return (h->triggers & 2) != 0;
    if (padin < 0 || padin >= 64) return false;
    return (h->buttons >> padin) & 1;
}

/* Whether action a is held on the keyboard or a pad */
static bool action_held(InputAction a, const Uint8 *kb, bool alt, const PadHeld *h) {
    for (int s = 0; s < BIND_KEYS; s++) {
        SDL_Scancode sc = bindings_key(a, s);
        if (sc == SDL_SCANCODE_UNKNOWN || !kb[sc])
            continue;
        if (alt && sc == SDL_SCANCODE_RETURN)
            continue; /* Alt+Enter is fullscreen, not this action */
        if (text_mode && text_modifier_key(sc))
            continue; /* Shift/Ctrl/Alt only change typed text */
        return true;
    }
    return padin_held(h, bindings_pad(a));
}

InputDevice input_last_device(void) {
    return last_device;
}

PadStyle input_last_pad_style(void) {
    return last_pad_style;
}

const char *input_pad_description(int index) {
    static char buf[160];
    static const char *const styles[PADSTYLE_COUNT] = {"Xbox layout", "PlayStation layout",
                                                       "Nintendo layout"};
    for (int i = 0, n = 0; i < MAX_PADS; i++) {
        if (!pads[i] || n++ != index)
            continue;
        const char *name = SDL_GameControllerName(pads[i]);
        SDL_snprintf(buf, sizeof buf, "%s (%s)", name ? name : "Controller",
                     styles[bindings_pad_style(pads[i])]);
        return buf;
    }
    return NULL;
}

bool input_pad_connected(void) {
    for (int i = 0; i < MAX_PADS; i++)
        if (pads[i])
            return true;
    return false;
}

/* Edge-triggered port actions (menu toggling is the menu's, sdl2_menu.cpp) */
static const InputAction port_actions[] = {ACT_FULLSCREEN, ACT_SCREENSHOT};

static void port_action_pressed(InputAction a) {
    if (a == ACT_FULLSCREEN)
        platform_video_toggle_fullscreen();
    else if (a == ACT_SCREENSHOT)
        screenshot_request();
}

bool input_port_key(SDL_Scancode sc) {
    for (size_t i = 0; i < SDL_arraysize(port_actions); i++)
        if (bindings_key_is(port_actions[i], sc))
            return true;
    return false;
}

bool input_port_pad(int padin) {
    if (padin == PADIN_NONE)
        return false;
    for (size_t i = 0; i < SDL_arraysize(port_actions); i++) {
        if (bindings_pad(port_actions[i]) == padin) {
            port_action_pressed(port_actions[i]);
            return true;
        }
    }
    return false;
}

/* Any key or pad input: remember which device was used last (button prompts) */
static void note_device(const SDL_Event *e) {
    if (e->type == SDL_KEYDOWN)
        last_device = INPUT_DEVICE_KEYBOARD;
    else if (e->type == SDL_CONTROLLERBUTTONDOWN)
        note_pad_used(e->cbutton.which);
    else if (e->type == SDL_CONTROLLERAXISMOTION) {
        /* A stick that drifts is not in use */
        const bool left_stick = e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTX || e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY;
        const int least = left_stick ? input_menu_deadzone() : TRIGGER_PRESSED;
        if (e->caxis.value > least || e->caxis.value < -least)
            note_pad_used(e->caxis.which);
    }
}

/* A key or pad button went down: the port's own actions */
static void handle_press(const SDL_Event *e) {
    if (e->type == SDL_KEYDOWN) {
        if (e->key.repeat)
            return;
        SDL_Scancode sc = e->key.keysym.scancode;
        if (sc == SDL_SCANCODE_RETURN && (e->key.keysym.mod & KMOD_ALT)) {
            platform_video_toggle_fullscreen(); /* Alt+Enter, always */
            return;
        }
        for (size_t i = 0; i < SDL_arraysize(port_actions); i++)
            if (bindings_key_is(port_actions[i], sc))
                port_action_pressed(port_actions[i]);
    } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
        SDL_GameController *pad = SDL_GameControllerFromInstanceID(e->cbutton.which);
        input_port_pad(bindings_pad_input_from_sdl(e->cbutton.button, pad ? bindings_pad_style(pad) : PADSTYLE_XBOX));
    }
}

void input_handle_device_event(const SDL_Event *e) {
    if (e->type == SDL_CONTROLLERDEVICEADDED)
        pad_added(e->cdevice.which);
    else if (e->type == SDL_CONTROLLERDEVICEREMOVED)
        pad_removed(e->cdevice.which);
}

/* Whether another window has keyboard focus ("Pause when away") */
static bool window_away;

static void note_focus(const SDL_Event *e) {
    platform_audio_note_event(e);
    if (e->type != SDL_WINDOWEVENT)
        return;
    if (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST)
        window_away = true;
    else if (e->window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
        window_away = false;
    else if (e->window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e->window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED)
        platform_video_screen_changed();
}

/* The settings menu is open: the game is paused here (no frame advances, audio
 * stopped) and only the menu runs, until it is closed or the window is. Held
 * game buttons are released, so nothing carries over when play resumes. */
static void update_cursor(bool menu_open, bool pointer_used);

static void run_menu(void) {
    platform_audio_set_paused(true);
    pad_state = 0;
    aux_state = 0;
    while (menu_is_open() && !quit_requested) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                quit_requested = 1;
                break;
            }
            note_focus(&event);
            input_handle_device_event(&event);
            note_device(&event);
            if (menu_handle_event(&event))
                continue; /* the menu's (a key being captured for a binding, too) */
            handle_press(&event);
        }
        if (!platform_headless)
            update_cursor(true, false);
        /* Scripted menu tests: the script keeps stepping (vpad, winshot,
         * wait) while the game is paused under the menu */
        if (input_script_active()) {
            uint16_t script_aux = 0;
            (void)input_script_next(&script_aux);
        }
        Uint64 shown_at = SDL_GetPerformanceCounter();
        achievements_idle();
        platform_video_present_again();
        /* About 60 menu frames a second even when VSync is off or not
         * honoured, so the menu never spins at thousands of frames. */
        Uint64 spent_ms = (SDL_GetPerformanceCounter() - shown_at) * 1000 / SDL_GetPerformanceFrequency();
        if (spent_ms < 15)
            SDL_Delay((Uint32)(16 - spent_ms));
    }
    platform_audio_set_paused(false);
}

/* Start-button pause (F1 > Enhancements, on by default). Only in play: the
 * title and file select use Start. Start again (or the key bound to it)
 * resumes; F1 still opens the settings while paused. */
static bool is_start_press(const SDL_Event *e) {
    if (e->type == SDL_KEYDOWN && !e->key.repeat)
        return bindings_key_is(ACT_START, e->key.keysym.scancode);
    if (e->type == SDL_CONTROLLERBUTTONDOWN) {
        SDL_GameController *pad = SDL_GameControllerFromInstanceID(e->cbutton.which);
        int padin = bindings_pad_input_from_sdl(e->cbutton.button,
                                                pad ? bindings_pad_style(pad) : PADSTYLE_XBOX);
        return padin != PADIN_NONE && bindings_pad(ACT_START) == padin;
    }
    return false;
}

/* away: paused because the player went to another window, until they return */
static void run_pause(bool away) {
    platform_audio_set_paused(true);
    menu_set_paused(true);
    bool resume = false;
    bool start_down = true; /* on a pad, where Start can be a trigger too */
    while (!(away ? !window_away : resume) && !quit_requested) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                quit_requested = 1;
                break;
            }
            note_focus(&event);
            input_handle_device_event(&event);
            note_device(&event);
            if (menu_handle_event(&event))
                continue;
            if (is_start_press(&event))
                resume = true;
            else
                handle_press(&event);
        }
        if (menu_is_open()) {
            menu_set_paused(false);
            run_menu();
            menu_set_paused(true);
            platform_audio_set_paused(true);
            start_down = true;
        }
        const PadHeld held = pads_held();
        const bool start_now = padin_held(&held, bindings_pad(ACT_START));
        resume |= start_now && !start_down;
        start_down = start_now;
        if (input_script_active()) { /* windowed scripted tests step while paused */
            uint16_t script_aux = 0;
            (void)input_script_next(&script_aux);
        }
        Uint64 shown_at = SDL_GetPerformanceCounter();
        achievements_idle();
        platform_video_present_again();
        Uint64 spent_ms = (SDL_GetPerformanceCounter() - shown_at) * 1000 / SDL_GetPerformanceFrequency();
        if (spent_ms < 15)
            SDL_Delay((Uint32)(16 - spent_ms));
    }
    menu_set_paused(false);
    platform_audio_set_paused(false);
}

/* Hide the pointer over the game after it rests for a moment, as most PC
 * games do; any mouse motion or click shows it again, and the F1 menu
 * always shows it. */
#define CURSOR_IDLE_MS 2000
static Uint32 cursor_moved_at;

static void update_cursor(bool menu_open, bool pointer_used) {
    static int shown = -1;
    Uint32 now = SDL_GetTicks();
    if (pointer_used || shown < 0)
        cursor_moved_at = now;
    int want = menu_open ? menu_pointer_active()
                         : !SDL_TICKS_PASSED(now, cursor_moved_at + CURSOR_IDLE_MS);
    if (want != shown) {
        SDL_ShowCursor(want ? SDL_ENABLE : SDL_DISABLE);
        shown = want;
    }
}

void platform_input_poll(void) {
    SDL_Event event;

    rumble_frame();
    enemy_book_frame();
    achievements_frame();
    record_frame(); /* --record-video/--record-audio: this frame is rendered */

    pad_prev = pad_state;
    mouse_moved = false;
    mouse_clicked = false;
    mouse_injected = false;
    text_len = 0;
    text_buf[0] = '\0';

    bool pointer_used = false;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEWHEEL)
            pointer_used = true;
        note_focus(&event);
        input_handle_device_event(&event);
        note_device(&event);
        if (menu_handle_event(&event))
            continue;
        if (event.type == SDL_QUIT) {
            quit_requested = 1;
        } else if (event.type == SDL_MOUSEMOTION) {
            int gx, gy;
            mouse_valid = platform_video_pointer_to_game(event.motion.x, event.motion.y, &gx, &gy);
            if (mouse_valid) {
                mouse_x = gx;
                mouse_y = gy;
                mouse_moved = true;
            }
        } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
            int gx, gy;
            mouse_valid = platform_video_pointer_to_game(event.button.x, event.button.y, &gx, &gy);
            if (mouse_valid) {
                mouse_x = gx;
                mouse_y = gy;
                mouse_clicked = true;
            }
        } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_RIGHT) {
            int gx, gy;
            mouse_back_held = platform_video_pointer_to_game(event.button.x, event.button.y, &gx, &gy);
        } else if (event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_RIGHT) {
            mouse_back_held = false;
        } else if (event.type == SDL_TEXTINPUT) {
            for (const char *p = event.text.text; *p; p++)
                if ((unsigned char)*p >= 0x20 && (unsigned char)*p < 0x7F)
                    text_append(*p);
        } else if (event.type == SDL_KEYDOWN && event.key.keysym.scancode == SDL_SCANCODE_BACKSPACE) {
            text_append('\b');
        } else {
            handle_press(&event);
        }
    }

    if (!platform_headless)
        update_cursor(menu_is_open(), pointer_used);

    bool was_in_menu = false;
    if (menu_is_open()) {
        run_menu();
        was_in_menu = true;
        mouse_moved = false;
        mouse_clicked = false; /* clicks in the menu never reach the game */
        mouse_back_held = false;
        text_len = 0;
        text_buf[0] = '\0';    /* nor do keys typed there */
    }

    /* The SNES pad and the port's held actions, from the keyboard and pads */
    const Uint8 *kb = SDL_GetKeyboardState(NULL);
    bool alt = (SDL_GetModState() & KMOD_ALT) != 0;
    PadHeld held = pads_held();
    uint16_t pad = 0;
    for (int a = 0; a < ACT_COUNT; a++) {
        uint16_t bit = bindings_action((InputAction)a)->pad_bit;
        if (bit && action_held((InputAction)a, kb, alt, &held))
            pad |= bit;
    }
    /* Redux has a run of its own, on Y: Run holds it. */
    if (!settings_used(SETTING_RUN_BUTTON) && action_held(ACT_RUN, kb, alt, &held))
        pad |= PAD_Y;
    if (mouse_back_held && (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_RMASK))
        pad |= PAD_B;
    else
        mouse_back_held = false; /* released outside the window or while focus was elsewhere */
    if (held.stick_x < 0) pad |= PAD_LEFT;
    if (held.stick_x > 0) pad |= PAD_RIGHT;
    if (held.stick_y < 0) pad |= PAD_UP;
    if (held.stick_y > 0) pad |= PAD_DOWN;
    uint16_t aux = 0;
#ifdef __ANDROID__
    uint16_t companion = companion_take_aux();
    if (!was_in_menu) aux |= companion;
#endif
    if (action_held(ACT_FAST_FORWARD, kb, alt, &held)) aux |= AUX_FAST_FORWARD;
    if (action_held(ACT_QUICK_SAVE, kb, alt, &held)) aux |= AUX_SAVESTATE;
    if (action_held(ACT_QUICK_LOAD, kb, alt, &held)) aux |= AUX_LOAD_STATE;
    /* The naming keyboard types R */
    if (!text_mode && action_held(ACT_REWIND, kb, alt, &held)) aux |= AUX_REWIND;
    /* Debug keys (fixed): F3 FPS, F5 debug mode, F8/F9 PPU/VRAM dumps */
    if (kb[SDL_SCANCODE_F3]) aux |= AUX_FPS_TOGGLE;
    if (kb[SDL_SCANCODE_F5]) aux |= AUX_DEBUG_TOGGLE;
    if (kb[SDL_SCANCODE_F8]) aux |= AUX_DEBUG_DUMP;
    if (kb[SDL_SCANCODE_F9]) aux |= AUX_VRAM_DUMP;
    /* Start pauses: the press itself never reaches the game, nor does the
     * Start that resumed (both are held over until let go) */
    static bool start_held;
    bool start_now = (pad & PAD_START) != 0;
    if (start_now && !start_held && !was_in_menu && !platform_headless &&
        settings_get(SETTING_START_PAUSE) && game_in_play()) {
        run_pause(false);
        was_in_menu = true;
        pad = PAD_START; /* this frame: nothing but the (masked) Start */
    }
    if (window_away && !platform_headless && settings_get(SETTING_PAUSE_WHEN_AWAY)) {
        run_pause(true);
        was_in_menu = true;
        pad = 0; /* read before the pause */
        aux = 0;
    }
    start_held = start_now;
    /* Buttons still held from the menu (Enter on "Close", a pad's A) do not
     * reach the game until they are let go */
    if (was_in_menu) {
        menu_held_pad = pad;
        menu_held_aux = aux;
    }
    menu_held_pad &= pad;
    menu_held_aux &= aux;
    pad &= (uint16_t)~menu_held_pad;
    aux &= (uint16_t)~menu_held_aux;
    pad_state = pad;
    aux_state = aux;
    live_pad = pad;

    if (input_script_active()) {
        uint16_t script_aux = 0;
        pad_state = input_script_next(&script_aux);
        aux_state = script_aux | (aux & (AUX_REWIND | AUX_FAST_FORWARD)) | (rewind_injected ? AUX_REWIND : 0);
    }

    /* QOL run button: the bound Run action, only when the option is on. An
     * input script can hold it with the 'run on' command. */
    bool run = action_held(ACT_RUN, kb, alt, &held);
    if (run_injected)
        run = run_injected_held;
    static bool run_down, running;
    int mode = settings_get(SETTING_RUN_BUTTON);
    if (mode != 2)
        running = false;
    else if (((run && !run_down) || (aux & AUX_TOGGLE_RUN)) && !was_in_menu)
        running = !running;
    run_down = run;
    qol_run_held = mode == 2 ? running : mode == 1 && run;

    /* Redux's own run, which is Y whichever button holds it */
    static bool redux_down;
    const bool redux_run = (pad_state & PAD_Y) != 0;
    if (!settings_get(SETTING_REDUX_RUN))
        qol_redux_run = REDUX_RUN_HOLD;
    else if (qol_redux_run == REDUX_RUN_HOLD)
        qol_redux_run = REDUX_RUN_OFF;
    else if (((redux_run && !redux_down) || (aux & AUX_TOGGLE_RUN)) && !was_in_menu)
        qol_redux_run = qol_redux_run == REDUX_RUN_ON ? REDUX_RUN_OFF : REDUX_RUN_ON;
    redux_down = redux_run;
}

/* ---- Scripted controller tests ----
 * A software pad with a real pad's USB ids, so SDL gives it that pad's type
 * (Xbox, PlayStation, Switch). Its buttons reach the game like a real pad's;
 * input_live_pad() shows the result, as a script replaces the game's pad. */
static SDL_JoystickID vpad_id = -1;
static SDL_Joystick *vpad_joy;

static int SDLCALL vpad_rumble(void *unused, Uint16 low, Uint16 high) {
    (void)unused;
    printf("VPAD rumble %d%% %d%%\n", (low * 100 + 0x7FFF) / 0xFFFF, (high * 100 + 0x7FFF) / 0xFFFF);
    return 0;
}

bool input_vpad_add(const char *kind) {
    static const struct { const char *kind, *name; Uint16 vid, pid; } kinds[] = {
        {"xbox", "Xbox One Controller", 0x045e, 0x02ea},
        {"ps4", "PS4 Controller", 0x054c, 0x09cc},
        {"ps5", "DualSense Wireless Controller", 0x054c, 0x0ce6},
        {"switch", "Nintendo Switch Pro Controller", 0x057e, 0x2009},
        {"switch2", "Nintendo Switch 2 Pro Controller", 0x057e, 0x2069},
        {"generic", "Generic Gamepad", 0x1234, 0x5678},
    };
    input_vpad_remove();
    for (size_t i = 0; i < SDL_arraysize(kinds); i++) {
        if (SDL_strcmp(kind, kinds[i].kind) != 0)
            continue;
        SDL_VirtualJoystickDesc d;
        SDL_zero(d);
        d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        d.naxes = SDL_CONTROLLER_AXIS_MAX;
        d.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
        d.vendor_id = kinds[i].vid;
        d.product_id = kinds[i].pid;
        d.name = kinds[i].name;
        d.Rumble = vpad_rumble;
        d.button_mask = (1u << SDL_CONTROLLER_BUTTON_MAX) - 1;
        d.axis_mask = (1u << SDL_CONTROLLER_AXIS_MAX) - 1;
        int index = SDL_JoystickAttachVirtualEx(&d);
        if (index < 0)
            return false;
        vpad_joy = SDL_JoystickOpen(index);
        vpad_id = vpad_joy ? SDL_JoystickInstanceID(vpad_joy) : -1;
        return vpad_joy != NULL;
    }
    return false;
}

void input_vpad_remove(void) {
    if (!vpad_joy)
        return;
    SDL_JoystickClose(vpad_joy);
    for (int i = 0, n = SDL_NumJoysticks(); i < n; i++)
        if (SDL_JoystickGetDeviceInstanceID(i) == vpad_id)
            SDL_JoystickDetachVirtual(i);
    vpad_joy = NULL;
    vpad_id = -1;
}

bool input_vpad_set(const char *control, int value) {
    if (!vpad_joy)
        return false;
    SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(control);
    if (b != SDL_CONTROLLER_BUTTON_INVALID)
        return SDL_JoystickSetVirtualButton(vpad_joy, b, value ? 1 : 0) == 0;
    SDL_GameControllerAxis a = SDL_GameControllerGetAxisFromString(control);
    if (a != SDL_CONTROLLER_AXIS_INVALID)
        return SDL_JoystickSetVirtualAxis(vpad_joy, a, (Sint16)SDL_clamp(value, -32768, 32767)) == 0;
    return false;
}

uint16_t input_live_pad(void) {
    return live_pad;
}

void platform_input_run_inject(bool held) {
    run_injected = true;
    run_injected_held = held;
}

void platform_input_rewind_inject(bool held) {
    rewind_injected = held;
}

uint16_t platform_input_get_pad(void) {
    return pad_state;
}

uint16_t platform_input_get_pad_new(void) {
    return pad_state & ~pad_prev;
}

uint16_t platform_input_get_aux(void) {
    return aux_state;
}

bool platform_input_mouse(int *x, int *y, bool *moved, bool *clicked) {
    if (x) *x = mouse_x;
    if (y) *y = mouse_y;
    if (moved) *moved = mouse_moved;
    if (clicked) *clicked = mouse_clicked;
    return mouse_valid && (!platform_headless || mouse_injected);
}

void platform_input_mouse_inject(int x, int y, bool clicked) {
    mouse_valid = true;
    mouse_injected = true;
    mouse_x = x;
    mouse_y = y;
    mouse_moved = true;
    mouse_clicked = clicked;
}

bool platform_input_mouse_clicked(void) {
    return mouse_valid && mouse_clicked;
}

const char *platform_input_text(void) {
    return text_buf;
}

void platform_input_text_mode(bool on) {
    text_mode = on;
}

void platform_input_text_inject(const char *s) {
    text_len = 0;
    if (s)
        for (; *s && text_len < TEXT_INPUT_MAX; s++)
            text_buf[text_len++] = *s;
    text_buf[text_len] = '\0';
}

bool platform_input_quit_requested(void) {
    return quit_requested != 0;
}

void platform_request_quit(void) {
    quit_requested = 1;
}
