#include "platform/platform.h"
#include "include/pad.h"
#include "sdl2_video.h"
#include "sdl2_menu.h"
#include "sdl2_settings.h"
#include "sdl2_audio.h"
#include "sdl2_bindings.h"
#include "sdl2_input.h"
#include "game/qol.h"
#include <SDL.h>
#include <signal.h>

static uint16_t pad_state;
static uint16_t pad_prev;
static uint16_t aux_state;
static bool text_mode; /* naming keyboard: modifier keys are typing, not buttons */
static volatile sig_atomic_t quit_requested;

/* ---- Devices ----
 * Game controllers are opened as they are plugged in (SDL sends an ADDED event
 * for each pad present at start-up too). Every open pad drives the same SNES
 * pad, as does the keyboard. */
#define MAX_PADS 8
#define STICK_DEADZONE 16000   /* left stick as a d-pad; triggers as buttons */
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

static void note_pad_used(SDL_JoystickID id) {
    SDL_GameController *pad = SDL_GameControllerFromInstanceID(id);
    last_device = INPUT_DEVICE_PAD;
    if (pad)
        last_pad_style = bindings_pad_style(pad);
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
        if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > STICK_DEADZONE)
            h.triggers |= 1;
        if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > STICK_DEADZONE)
            h.triggers |= 2;
        int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        int y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
        int dx, dy;
        bindings_stick_direction(x, y, STICK_DEADZONE, &dx, &dy);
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
static void port_action_pressed(InputAction a) {
    if (a == ACT_FULLSCREEN)
        platform_video_toggle_fullscreen();
}

/* Any key or pad input: remember which device was used last (button prompts) */
static void note_device(const SDL_Event *e) {
    if (e->type == SDL_KEYDOWN)
        last_device = INPUT_DEVICE_KEYBOARD;
    else if (e->type == SDL_CONTROLLERBUTTONDOWN)
        note_pad_used(e->cbutton.which);
    else if (e->type == SDL_CONTROLLERAXISMOTION &&
             (e->caxis.value > STICK_DEADZONE || e->caxis.value < -STICK_DEADZONE))
        note_pad_used(e->caxis.which);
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
        if (bindings_key_is(ACT_FULLSCREEN, sc))
            port_action_pressed(ACT_FULLSCREEN);
    } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
        SDL_GameController *pad = SDL_GameControllerFromInstanceID(e->cbutton.which);
        int padin = bindings_pad_input_from_sdl(e->cbutton.button,
                                                pad ? bindings_pad_style(pad) : PADSTYLE_XBOX);
        if (padin != PADIN_NONE && bindings_pad(ACT_FULLSCREEN) == padin)
            port_action_pressed(ACT_FULLSCREEN);
    }
}

void input_handle_device_event(const SDL_Event *e) {
    if (e->type == SDL_CONTROLLERDEVICEADDED)
        pad_added(e->cdevice.which);
    else if (e->type == SDL_CONTROLLERDEVICEREMOVED)
        pad_removed(e->cdevice.which);
}

/* The settings menu is open: the game is paused here (no frame advances, audio
 * stopped) and only the menu runs, until it is closed or the window is. Held
 * game buttons are released, so nothing carries over when play resumes. */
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
            platform_audio_note_event(&event);
            input_handle_device_event(&event);
            note_device(&event);
            if (menu_handle_event(&event))
                continue; /* the menu's (a key being captured for a binding, too) */
            handle_press(&event);
        }
        platform_video_present_again();
        if (!settings_get(SETTING_VSYNC))
            SDL_Delay(8); /* vsync paces the loop otherwise */
    }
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
    int want = menu_open || !SDL_TICKS_PASSED(now, cursor_moved_at + CURSOR_IDLE_MS);
    if (want != shown) {
        SDL_ShowCursor(want ? SDL_ENABLE : SDL_DISABLE);
        shown = want;
    }
}

void platform_input_poll(void) {
    SDL_Event event;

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
        platform_audio_note_event(&event);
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
    if (mouse_back_held && (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_RMASK))
        pad |= PAD_B;
    else
        mouse_back_held = false; /* released outside the window or while focus was elsewhere */
    if (held.stick_x < 0) pad |= PAD_LEFT;
    if (held.stick_x > 0) pad |= PAD_RIGHT;
    if (held.stick_y < 0) pad |= PAD_UP;
    if (held.stick_y > 0) pad |= PAD_DOWN;
    uint16_t aux = 0;
    if (action_held(ACT_FAST_FORWARD, kb, alt, &held)) aux |= AUX_FAST_FORWARD;
    if (action_held(ACT_QUICK_SAVE, kb, alt, &held)) aux |= AUX_SAVESTATE;
    if (action_held(ACT_QUICK_LOAD, kb, alt, &held)) aux |= AUX_LOAD_STATE;
    /* Debug keys (fixed): F3 FPS, F5 debug mode, F8/F9 PPU/VRAM dumps */
    if (kb[SDL_SCANCODE_F3]) aux |= AUX_FPS_TOGGLE;
    if (kb[SDL_SCANCODE_F5]) aux |= AUX_DEBUG_TOGGLE;
    if (kb[SDL_SCANCODE_F8]) aux |= AUX_DEBUG_DUMP;
    if (kb[SDL_SCANCODE_F9]) aux |= AUX_VRAM_DUMP;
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

    if (input_script_active()) {
        uint16_t script_aux = 0;
        pad_state = input_script_next(&script_aux);
        aux_state = script_aux;
    }

    /* QOL run button: the bound Run action, only when the option is on. An
     * input script can hold it with the 'run on' command. */
    bool run = action_held(ACT_RUN, kb, alt, &held);
    if (run_injected)
        run = run_injected_held;
    qol_run_held = settings_get(SETTING_RUN_BUTTON) && run;
}

void platform_input_run_inject(bool held) {
    run_injected = true;
    run_injected_held = held;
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
