#include "sdl2_bindings.h"
#include "include/pad.h"
#include <string.h>

static const ActionInfo actions[ACT_COUNT] = {
    [ACT_UP] = {"up", "Up", PAD_UP},
    [ACT_DOWN] = {"down", "Down", PAD_DOWN},
    [ACT_LEFT] = {"left", "Left", PAD_LEFT},
    [ACT_RIGHT] = {"right", "Right", PAD_RIGHT},
    [ACT_A] = {"a", "A (confirm, talk)", PAD_A},
    [ACT_B] = {"b", "B (cancel)", PAD_B},
    [ACT_X] = {"x", "X (town map)", PAD_X},
    [ACT_Y] = {"y", "Y", PAD_Y},
    [ACT_L] = {"l", "L (check, talk)", PAD_L},
    [ACT_R] = {"r", "R (bicycle bell)", PAD_R},
    [ACT_START] = {"start", "Start", PAD_START},
    [ACT_SELECT] = {"select", "Select", PAD_SELECT},
    [ACT_FAST_FORWARD] = {"fast_forward", "Fast-forward", 0},
    [ACT_RUN] = {"run", "Run", 0},
    [ACT_MENU] = {"menu", "Settings menu", 0},
    [ACT_FULLSCREEN] = {"fullscreen", "Fullscreen", 0},
    [ACT_QUICK_SAVE] = {"quick_save", "Quick save", 0},
    [ACT_QUICK_LOAD] = {"quick_load", "Quick load", 0},
    [ACT_SCREENSHOT] = {"screenshot", "Screenshot", 0},
    [ACT_REWIND] = {"rewind", "Rewind (hold)", 0},
};

/* The keys the port has always used, and an SNES-like pad layout by label */
/* Arrows or WASD move; Z X C V are B A X Y in a row, Q and E the shoulders. */
static const SDL_Scancode default_keys[ACT_COUNT][BIND_KEYS] = {
    [ACT_UP] = {SDL_SCANCODE_UP, SDL_SCANCODE_W},
    [ACT_DOWN] = {SDL_SCANCODE_DOWN, SDL_SCANCODE_S},
    [ACT_LEFT] = {SDL_SCANCODE_LEFT, SDL_SCANCODE_A},
    [ACT_RIGHT] = {SDL_SCANCODE_RIGHT, SDL_SCANCODE_D},
    [ACT_A] = {SDL_SCANCODE_X},
    [ACT_B] = {SDL_SCANCODE_Z},
    [ACT_X] = {SDL_SCANCODE_C},
    [ACT_Y] = {SDL_SCANCODE_V},
    [ACT_L] = {SDL_SCANCODE_Q},
    [ACT_R] = {SDL_SCANCODE_E},
    [ACT_START] = {SDL_SCANCODE_RETURN},
    [ACT_SELECT] = {SDL_SCANCODE_RSHIFT},
    [ACT_FAST_FORWARD] = {SDL_SCANCODE_TAB},
    [ACT_RUN] = {SDL_SCANCODE_LSHIFT},
    [ACT_MENU] = {SDL_SCANCODE_F1},
    [ACT_FULLSCREEN] = {SDL_SCANCODE_F11},
    [ACT_QUICK_SAVE] = {SDL_SCANCODE_F6},
    [ACT_QUICK_LOAD] = {SDL_SCANCODE_F7},
    [ACT_SCREENSHOT] = {SDL_SCANCODE_F12},
    [ACT_REWIND] = {SDL_SCANCODE_R},
};

static const int default_pad[ACT_COUNT] = {
    [ACT_UP] = SDL_CONTROLLER_BUTTON_DPAD_UP,
    [ACT_DOWN] = SDL_CONTROLLER_BUTTON_DPAD_DOWN,
    [ACT_LEFT] = SDL_CONTROLLER_BUTTON_DPAD_LEFT,
    [ACT_RIGHT] = SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
    [ACT_A] = SDL_CONTROLLER_BUTTON_A,
    [ACT_B] = SDL_CONTROLLER_BUTTON_B,
    [ACT_X] = SDL_CONTROLLER_BUTTON_X,
    [ACT_Y] = SDL_CONTROLLER_BUTTON_Y,
    [ACT_L] = SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
    [ACT_R] = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
    [ACT_START] = SDL_CONTROLLER_BUTTON_START,
    [ACT_SELECT] = SDL_CONTROLLER_BUTTON_BACK,
    [ACT_FAST_FORWARD] = PADIN_RIGHT_TRIGGER,
    [ACT_RUN] = PADIN_LEFT_TRIGGER,
    [ACT_MENU] = SDL_CONTROLLER_BUTTON_LEFTSTICK,
    [ACT_FULLSCREEN] = PADIN_NONE,
    [ACT_QUICK_SAVE] = PADIN_NONE,
    [ACT_QUICK_LOAD] = PADIN_NONE,
    [ACT_SCREENSHOT] = PADIN_NONE,
    [ACT_REWIND] = SDL_CONTROLLER_BUTTON_RIGHTSTICK,
};

static SDL_Scancode keys[ACT_COUNT][BIND_KEYS];
static int pads[ACT_COUNT];

const ActionInfo *bindings_action(InputAction a) {
    return (unsigned)a < ACT_COUNT ? &actions[a] : NULL;
}

void bindings_reset(void) {
    memcpy(keys, default_keys, sizeof(keys));
    memcpy(pads, default_pad, sizeof(pads));
}

/* Static initialisation: the defaults hold before settings.ini is read */
static bool ready;
static void ensure_ready(void) {
    if (!ready) {
        bindings_reset();
        ready = true;
    }
}

SDL_Scancode bindings_key(InputAction a, int slot) {
    ensure_ready();
    /* Older profiles could clear both menu keys. Keep the displayed
     * fallback and the actual shortcut in agreement. */
    if (a == ACT_MENU && slot == 0 && !keys[a][0] && !keys[a][1])
        return SDL_SCANCODE_F1;
    return (unsigned)a < ACT_COUNT && (unsigned)slot < BIND_KEYS ? keys[a][slot] : SDL_SCANCODE_UNKNOWN;
}

int bindings_pad(InputAction a) {
    ensure_ready();
    return (unsigned)a < ACT_COUNT ? pads[a] : PADIN_NONE;
}

bool bindings_key_is(InputAction a, SDL_Scancode sc) {
    ensure_ready();
    if ((unsigned)a >= ACT_COUNT || sc == SDL_SCANCODE_UNKNOWN)
        return false;
    for (int s = 0; s < BIND_KEYS; s++)
        if (bindings_key(a, s) == sc)
            return true;
    return false;
}

bool bindings_key_reserved(SDL_Scancode sc) {
    return bindings_key_is(ACT_MENU, sc);
}

void bindings_set_key(InputAction a, int slot, SDL_Scancode sc) {
    ensure_ready();
    if ((unsigned)a >= ACT_COUNT || (unsigned)slot >= BIND_KEYS)
        return;
    if (a == ACT_MENU && sc == SDL_SCANCODE_UNKNOWN && !keys[a][1 - slot])
        return;
    if (a != ACT_MENU && bindings_key_reserved(sc))
        return;
    /* A key drives one action: take it from wherever it was. The settings
     * menu's keys stay with it, so the keyboard can always open the menu. */
    if (sc != SDL_SCANCODE_UNKNOWN)
        for (int i = 0; i < ACT_COUNT; i++) {
            if (i == ACT_MENU && a != ACT_MENU)
                continue;
            for (int s = 0; s < BIND_KEYS; s++)
                if (keys[i][s] == sc)
                    keys[i][s] = SDL_SCANCODE_UNKNOWN;
        }
    keys[a][slot] = sc;
}

void bindings_set_pad(InputAction a, int padin) {
    ensure_ready();
    if ((unsigned)a >= ACT_COUNT)
        return;
    /* The menu can lose its button: Guide and Back+Start always open it */
    if (padin != PADIN_NONE)
        for (int i = 0; i < ACT_COUNT; i++)
            if (pads[i] == padin)
                pads[i] = PADIN_NONE;
    pads[a] = padin;
}

PadStyle bindings_pad_style(SDL_GameController *pad) {
    switch (SDL_GameControllerGetType(pad)) {
    case SDL_CONTROLLER_TYPE_PS3:
    case SDL_CONTROLLER_TYPE_PS4:
    case SDL_CONTROLLER_TYPE_PS5:
        return PADSTYLE_PLAYSTATION;
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO:
#if SDL_VERSION_ATLEAST(2, 24, 0)
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
#endif
        return PADSTYLE_NINTENDO;
    default:
        break;
    }
    /* An SDL older than the pad (a Switch 2 Pro Controller on SDL before
     * 3.4, for one) reports it as an unknown type. Nintendo's own Switch
     * pads keep the Nintendo layout by their USB ids. */
    if (SDL_GameControllerGetVendor(pad) == 0x057e) {
        switch (SDL_GameControllerGetProduct(pad)) {
        case 0x2006: case 0x2007: case 0x2008: case 0x2009: /* Switch */
        case 0x2066: case 0x2067: case 0x2068: case 0x2069: /* Switch 2 */
            return PADSTYLE_NINTENDO;
        default:
            break;
        }
    }
    /* Sony makes only PlayStation pads */
    if (SDL_GameControllerGetVendor(pad) == 0x054c)
        return PADSTYLE_PLAYSTATION;
    return PADSTYLE_XBOX;
}

int bindings_pad_input_from_sdl(int button, PadStyle style) {
    if (style != PADSTYLE_NINTENDO)
        return button;
    /* Nintendo labels: A right, B bottom, X top, Y left (the SNES layout) */
    switch (button) {
    case SDL_CONTROLLER_BUTTON_A: return SDL_CONTROLLER_BUTTON_B; /* bottom: labelled B */
    case SDL_CONTROLLER_BUTTON_B: return SDL_CONTROLLER_BUTTON_A; /* right: labelled A */
    case SDL_CONTROLLER_BUTTON_X: return SDL_CONTROLLER_BUTTON_Y; /* left: labelled Y */
    case SDL_CONTROLLER_BUTTON_Y: return SDL_CONTROLLER_BUTTON_X; /* top: labelled X */
    default: return button;
    }
}

void bindings_stick_direction(int x, int y, int deadzone, int *dx, int *dy) {
    *dx = *dy = 0;
    /* Round deadzone, then eight equal 45-degree sectors, so a stick pushed
     * mostly sideways walks straight instead of drifting into a diagonal. */
    int64_t ax = x < 0 ? -(int64_t)x : x, ay = y < 0 ? -(int64_t)y : y;
    if (ax * ax + ay * ay <= (int64_t)deadzone * deadzone)
        return;
    /* An axis counts when the stick is within 67.5 degrees of it:
     * other / axis < tan(67.5), i.e. axis > other * tan(22.5) ~= 0.41421 */
    bool horizontal = ax * 100000 > ay * 41421;
    bool vertical = ay * 100000 > ax * 41421;
    if (horizontal)
        *dx = x < 0 ? -1 : 1;
    if (vertical)
        *dy = y < 0 ? -1 : 1;
}

StickDirection bindings_menu_stick(StickDirection held, int x, int y, int deadzone) {
    const int push[] = {0, -x, x, -y, y};
    if (held && push[held] > deadzone / 2)
        return held;
    int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    if (ax <= deadzone && ay <= deadzone)
        return STICK_NONE;
    if (ax >= ay)
        return x < 0 ? STICK_LEFT : STICK_RIGHT;
    return y < 0 ? STICK_UP : STICK_DOWN;
}

int bindings_trigger_press(uint8_t *held, Uint8 axis, Sint16 value) {
    if (axis != SDL_CONTROLLER_AXIS_TRIGGERLEFT && axis != SDL_CONTROLLER_AXIS_TRIGGERRIGHT)
        return PADIN_NONE;
    bool left = axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT;
    uint8_t bit = left ? 1 : 2;
    /* Separate thresholds prevent noise or a held trigger from toggling twice. */
    if (value < 16000)
        *held &= ~bit;
    if (value <= 24000 || (*held & bit))
        return PADIN_NONE;
    *held |= bit;
    return left ? PADIN_LEFT_TRIGGER : PADIN_RIGHT_TRIGGER;
}

const char *bindings_pad_input_name(int padin, PadStyle style) {
    static const char *const face[PADSTYLE_COUNT][4] = {
        {"A", "B", "X", "Y"},
        {"Cross", "Circle", "Square", "Triangle"},
        {"A", "B", "X", "Y"},
    };
    static const char *const shoulders[PADSTYLE_COUNT][4] = {
        {"LB", "RB", "LT", "RT"},
        {"L1", "R1", "L2", "R2"},
        {"L", "R", "ZL", "ZR"},
    };
    static const char *const menus[PADSTYLE_COUNT][3] = {
        {"View", "Menu", "Guide"},
        {"Share", "Options", "PS"},
        {"-", "+", "Home"},
    };
    if ((unsigned)style >= PADSTYLE_COUNT)
        style = PADSTYLE_XBOX;
    switch (padin) {
    case PADIN_NONE: return "";
    case SDL_CONTROLLER_BUTTON_A: return face[style][0];
    case SDL_CONTROLLER_BUTTON_B: return face[style][1];
    case SDL_CONTROLLER_BUTTON_X: return face[style][2];
    case SDL_CONTROLLER_BUTTON_Y: return face[style][3];
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return shoulders[style][0];
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return shoulders[style][1];
    case PADIN_LEFT_TRIGGER: return shoulders[style][2];
    case PADIN_RIGHT_TRIGGER: return shoulders[style][3];
    case SDL_CONTROLLER_BUTTON_BACK: return menus[style][0];
    case SDL_CONTROLLER_BUTTON_START: return menus[style][1];
    case SDL_CONTROLLER_BUTTON_GUIDE: return menus[style][2];
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return "D-pad Up";
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return "D-pad Down";
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return "D-pad Left";
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return "D-pad Right";
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return style == PADSTYLE_XBOX ? "LS" : "L3";
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return style == PADSTYLE_XBOX ? "RS" : "R3";
    default: {
        const char *n = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)padin);
        return n ? n : "?";
    }
    }
}

const char *bindings_key_name(SDL_Scancode sc) {
    if (sc == SDL_SCANCODE_UNKNOWN)
        return "";
    const char *n = SDL_GetScancodeName(sc);
    return n && *n ? n : "?";
}

/* settings.ini spelling of a pad input: SDL's button names, plus the triggers */
static const char *pad_ini_name(int padin) {
    if (padin == PADIN_LEFT_TRIGGER) return "lefttrigger";
    if (padin == PADIN_RIGHT_TRIGGER) return "righttrigger";
    if (padin == PADIN_NONE) return "";
    const char *n = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)padin);
    return n ? n : "";
}

static int pad_from_ini(const char *s) {
    if (!*s) return PADIN_NONE;
    if (strcmp(s, "lefttrigger") == 0) return PADIN_LEFT_TRIGGER;
    if (strcmp(s, "righttrigger") == 0) return PADIN_RIGHT_TRIGGER;
    SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(s);
    return b == SDL_CONTROLLER_BUTTON_INVALID ? PADIN_NONE : (int)b;
}

/* Which [pad] lines the file had, for bindings_load_done() */
static bool pad_lines, pad_rewind_line;

/* [keys]: "up=Up" and "up_alt=W" (SDL scancode names, empty for none; a
 * key's name can be "," or ";", so each key has its own line). [pad]: SDL
 * button names. */
bool bindings_load_line(const char *section, const char *key, const char *value) {
    ensure_ready();
    bool is_keys = strcmp(section, "keys") == 0, is_pad = strcmp(section, "pad") == 0;
    if (!is_keys && !is_pad)
        return false;
    for (int a = 0; a < ACT_COUNT; a++) {
        size_t n = strlen(actions[a].key);
        if (strncmp(key, actions[a].key, n) != 0)
            continue;
        int slot = key[n] == 0 ? 0 : strcmp(key + n, "_alt") == 0 ? 1 : -1;
        if (slot < 0)
            continue;
        if (is_pad) {
            if (slot == 0) {
                pad_lines = true;
                pad_rewind_line |= a == ACT_REWIND;
                pads[a] = pad_from_ini(value);
                for (int b = a + 1; pads[a] != PADIN_NONE && b < ACT_COUNT; b++)
                    if (pads[b] == pads[a])
                        pads[b] = PADIN_NONE; /* as for keys, below */
            }
        } else {
            SDL_Scancode sc = *value ? SDL_GetScancodeFromName(value) : SDL_SCANCODE_UNKNOWN;
            keys[a][slot] = sc;
            /* A key the player chose before an action existed is not that action's
             * default too. If the action is in the file, its own line comes later. */
            for (int b = a + 1; sc != SDL_SCANCODE_UNKNOWN && b < ACT_COUNT; b++)
                for (int s = 0; s < BIND_KEYS; s++)
                    if (keys[b][s] == sc)
                        keys[b][s] = SDL_SCANCODE_UNKNOWN;
        }
        return true;
    }
    return true; /* an unknown action in a known section: ignore it */
}

static bool pad_free(int padin) {
    for (int a = 0; a < ACT_COUNT; a++)
        if (pads[a] == padin)
            return false;
    return true;
}

/* Settings saved before rewind existed: the menu had no button, or the right
 * stick on Android. Move it to the left stick and give rewind the right one,
 * unless the player uses those sticks for something else. */
void bindings_load_done(void) {
    if (!pad_lines || pad_rewind_line)
        return;
    if ((pads[ACT_MENU] == PADIN_NONE || pads[ACT_MENU] == SDL_CONTROLLER_BUTTON_RIGHTSTICK) &&
        pad_free(SDL_CONTROLLER_BUTTON_LEFTSTICK))
        pads[ACT_MENU] = SDL_CONTROLLER_BUTTON_LEFTSTICK;
    if (pads[ACT_REWIND] == PADIN_NONE && pad_free(SDL_CONTROLLER_BUTTON_RIGHTSTICK))
        pads[ACT_REWIND] = SDL_CONTROLLER_BUTTON_RIGHTSTICK;
}

void bindings_save(FILE *f) {
    ensure_ready();
    fprintf(f, "\n[keys]\n");
    for (int a = 0; a < ACT_COUNT; a++) {
        fprintf(f, "%s=%s\n", actions[a].key,
                keys[a][0] != SDL_SCANCODE_UNKNOWN ? SDL_GetScancodeName(keys[a][0]) : "");
        fprintf(f, "%s_alt=%s\n", actions[a].key,
                keys[a][1] != SDL_SCANCODE_UNKNOWN ? SDL_GetScancodeName(keys[a][1]) : "");
    }
    fprintf(f, "\n[pad]\n");
    for (int a = 0; a < ACT_COUNT; a++)
        fprintf(f, "%s=%s\n", actions[a].key, pad_ini_name(pads[a]));
}
