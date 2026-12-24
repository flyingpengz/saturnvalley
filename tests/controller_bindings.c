/* Build with sdl2_bindings.c and SDL2, no attached controller required. */
#define SDL_MAIN_HANDLED
#include "sdl2_bindings.h"
#include <assert.h>
#include <string.h>

static void load_pads(const char *menu, const char *run, const char *rewind) {
    bindings_reset();
    bindings_load_line("pad", "run", run);
    bindings_load_line("pad", "menu", menu);
    if (rewind)
        bindings_load_line("pad", "rewind", rewind);
    bindings_load_done();
}

int main(void) {
    const int ls = SDL_CONTROLLER_BUTTON_LEFTSTICK, rs = SDL_CONTROLLER_BUTTON_RIGHTSTICK;

    /* Left stick opens the menu, right stick rewinds, also in settings from
     * before rewind (the last case: the "rewind" line is remembered) */
    bindings_reset();
    bindings_load_done(); /* no settings yet */
    assert(bindings_pad(ACT_MENU) == ls && bindings_pad(ACT_REWIND) == rs);
    load_pads("", "lefttrigger", NULL);
    assert(bindings_pad(ACT_MENU) == ls && bindings_pad(ACT_REWIND) == rs);
    load_pads("rightstick", "lefttrigger", NULL);
    assert(bindings_pad(ACT_MENU) == ls && bindings_pad(ACT_REWIND) == rs);
    load_pads("", "leftstick", NULL);
    assert(bindings_pad(ACT_RUN) == ls && bindings_pad(ACT_MENU) == PADIN_NONE);
    load_pads("", "rightstick", NULL);
    assert(bindings_pad(ACT_RUN) == rs && bindings_pad(ACT_MENU) == ls && bindings_pad(ACT_REWIND) == PADIN_NONE);
    load_pads("guide", "lefttrigger", NULL);
    assert(bindings_pad(ACT_MENU) == SDL_CONTROLLER_BUTTON_GUIDE && bindings_pad(ACT_REWIND) == rs);
    load_pads("", "lefttrigger", "");
    assert(bindings_pad(ACT_MENU) == PADIN_NONE && bindings_pad(ACT_REWIND) == PADIN_NONE);

    bindings_reset();
    bindings_set_pad(ACT_RUN, ls);
    assert(bindings_pad(ACT_RUN) == ls && bindings_pad(ACT_MENU) == PADIN_NONE);

    bindings_reset();
    bindings_set_key(ACT_MENU, 0, SDL_SCANCODE_UNKNOWN);
    assert(bindings_key_is(ACT_MENU, SDL_SCANCODE_F1));
    bindings_set_key(ACT_MENU, 1, SDL_SCANCODE_F2);
    bindings_set_key(ACT_MENU, 0, SDL_SCANCODE_UNKNOWN);
    assert(!bindings_key_reserved(SDL_SCANCODE_F1));
    assert(bindings_key_reserved(SDL_SCANCODE_F2));
    bindings_set_key(ACT_A, 0, SDL_SCANCODE_F2);
    assert(!bindings_key_is(ACT_A, SDL_SCANCODE_F2));
    bindings_load_line("keys", "menu_alt", "");
    assert(bindings_key_reserved(SDL_SCANCODE_F1));
    assert(bindings_key(ACT_MENU, 0) == SDL_SCANCODE_F1);

    /* A key saved before Screenshot existed stays with the action the player gave it. */
    bindings_reset();
    assert(bindings_key_is(ACT_SCREENSHOT, SDL_SCANCODE_F12));
    bindings_load_line("keys", "quick_save", "F12");
    assert(bindings_key_is(ACT_QUICK_SAVE, SDL_SCANCODE_F12));
    assert(!bindings_key_is(ACT_SCREENSHOT, SDL_SCANCODE_F12));
    bindings_load_line("keys", "screenshot", "F10");
    assert(bindings_key_is(ACT_SCREENSHOT, SDL_SCANCODE_F10));

    /* Left stick: round deadzone, eight 45-degree sectors */
    int dx, dy;
    bindings_stick_direction(15000, 0, 16000, &dx, &dy);
    assert(dx == 0 && dy == 0);
    bindings_stick_direction(12000, -12000, 16000, &dx, &dy); /* 16970 diagonal */
    assert(dx == 1 && dy == -1);
    bindings_stick_direction(32767, 12000, 16000, &dx, &dy); /* 20 degrees: still right */
    assert(dx == 1 && dy == 0);
    bindings_stick_direction(-32767, -12000, 16000, &dx, &dy);
    assert(dx == -1 && dy == 0);
    bindings_stick_direction(-20000, 30000, 16000, &dx, &dy); /* 56 degrees: down-left */
    assert(dx == -1 && dy == 1);
    bindings_stick_direction(5000, 30000, 16000, &dx, &dy);
    assert(dx == 0 && dy == 1);
    bindings_stick_direction(-32768, -32768, 16000, &dx, &dy);
    assert(dx == -1 && dy == -1);

    /* In a menu: one direction, kept until the stick comes well back */
    assert(bindings_menu_stick(STICK_NONE, 15000, 0, 16000) == STICK_NONE);
    assert(bindings_menu_stick(STICK_NONE, 30000, 20000, 16000) == STICK_RIGHT);
    assert(bindings_menu_stick(STICK_RIGHT, 20000, 30000, 16000) == STICK_RIGHT);
    assert(bindings_menu_stick(STICK_RIGHT, 9000, 0, 16000) == STICK_RIGHT);
    assert(bindings_menu_stick(STICK_RIGHT, 7000, 0, 16000) == STICK_NONE);
    assert(bindings_menu_stick(STICK_RIGHT, 5000, -30000, 16000) == STICK_UP);
    assert(bindings_menu_stick(STICK_UP, 0, 12000, 16000) == STICK_NONE); /* springs past the middle */
    assert(bindings_menu_stick(STICK_NONE, -32768, 0, 16000) == STICK_LEFT);

    uint8_t pad = 0, second = 0;
    int left = SDL_CONTROLLER_AXIS_TRIGGERLEFT;
    assert(bindings_trigger_press(&pad, SDL_CONTROLLER_AXIS_LEFTX, 30000) == PADIN_NONE);
    assert(bindings_trigger_press(&pad, left, 23000) == PADIN_NONE);
    assert(bindings_trigger_press(&pad, left, 25000) == PADIN_LEFT_TRIGGER);
    assert(bindings_trigger_press(&pad, left, 20000) == PADIN_NONE);
    assert(bindings_trigger_press(&pad, left, 31000) == PADIN_NONE);
    assert(bindings_trigger_press(&second, left, 31000) == PADIN_LEFT_TRIGGER);
    assert(bindings_trigger_press(&pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 30000) == PADIN_RIGHT_TRIGGER);
    assert(bindings_trigger_press(&pad, left, 0) == PADIN_NONE);
    assert(bindings_trigger_press(&pad, left, 30000) == PADIN_LEFT_TRIGGER);

    assert(!strcmp(bindings_pad_input_name(PADIN_LEFT_TRIGGER, PADSTYLE_XBOX), "LT"));
    assert(!strcmp(bindings_pad_input_name(PADIN_LEFT_TRIGGER, PADSTYLE_PLAYSTATION), "L2"));
    assert(!strcmp(bindings_pad_input_name(PADIN_LEFT_TRIGGER, PADSTYLE_NINTENDO), "ZL"));
    int bottom = bindings_pad_input_from_sdl(SDL_CONTROLLER_BUTTON_A, PADSTYLE_NINTENDO);
    assert(!strcmp(bindings_pad_input_name(bottom, PADSTYLE_NINTENDO), "B"));
    return 0;
}
