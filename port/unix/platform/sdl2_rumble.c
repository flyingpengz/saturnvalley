/* Follows the shakes the game draws: a hit that shakes the battle, a SMAAAASH,
 * PSI or a prayer that shakes everything, and earthquakes in the world. */
#include "sdl2_rumble.h"
#include <SDL.h>
#include <stdlib.h>
#include "sdl2_menu.h"
#include "sdl2_settings.h"
#include "core/mode_stack.h"
#include "game/battle.h"
#include "game_main.h"
#include "platform/platform.h"
#include "snes/ppu.h"

enum { FRAME_MS = 1000 / 60, QUAKE_MS = 200, QUAKE_TURNS = 4, QUAKE_FRAMES = 5 };

static int count, last_strength, last_ms;

static void rumble(int strength, int ms) {
    static const int percent[] = {0, 40, 70, 100};
    strength = strength * percent[settings_get(SETTING_RUMBLE)] / 100;
    count++;
    last_strength = strength;
    last_ms = ms;
    if (platform_headless || !strength)
        return;
    if (input_rumble(strength, ms))
        return;
#ifdef __ANDROID__
    char text[24];
    SDL_snprintf(text, sizeof(text), "%d %d", strength, ms);
    android_call("rumble", true, text);
#endif
}

int rumble_count(int *strength, int *ms) {
    *strength = last_strength;
    *ms = last_ms;
    return count;
}

void rumble_sample(void) {
    rumble(100, 250);
}

/* An earthquake moves the picture a little one way and back, again and again.
 * Walking never does. */
static bool world_shakes(void) {
    static uint16_t last_x, last_y;
    static int last_way[2], turns, frames;
    const int moved[2] = {(int16_t)(ppu.bg_hofs[0] - last_x), (int16_t)(ppu.bg_vofs[0] - last_y)};
    last_x = ppu.bg_hofs[0];
    last_y = ppu.bg_vofs[0];
    if (frames > 0 && !--frames)
        turns = 0;
    for (int i = 0; i < 2; i++) {
        if (!moved[i])
            continue;
        const int way = abs(moved[i]) > 8 ? 0 : moved[i] < 0 ? -1 : 1;
        if (way && way == -last_way[i]) {
            turns++;
            frames = QUAKE_FRAMES;
        }
        last_way[i] = way;
    }
    return turns >= QUAKE_TURNS;
}

void rumble_frame(void) {
    static uint16_t last_shake, last_long;
    static bool last_smash;
    static int quake_wait;
    const bool playing = g_mode_stack.depth && g_mode_stack.mode[0] == GAME_MODE_OVERWORLD;
    const bool battle = playing && bt.battle_mode_flag;
    const uint16_t shake = battle ? bt.vertical_shake_duration : 0, longer = battle ? bt.shake_duration : 0;
    const bool smash = battle && bt.is_smaaaash_attack;
    const bool still = host_rewinding() || menu_is_open();

    if (!still && smash && !last_smash)
        rumble(80, 250);
    /* A mortal blow holds the shake. Its repeats start again from 10. */
    if (!still && shake > last_shake + 10) {
        if (bt.vertical_shake_hold_duration)
            rumble(100, 700);
        else if (shake > 45) /* an ordinary hit is 42 frames */
            rumble(100, 400);
    }
    if (!still && longer > last_long)
        rumble(70, SDL_min(5000, longer * FRAME_MS));
    last_shake = shake;
    last_long = longer;
    last_smash = smash;

    const bool quake = world_shakes();
    if (quake_wait)
        quake_wait--;
    else if (!still && playing && !battle && quake) {
        rumble(60, QUAKE_MS);
        quake_wait = QUAKE_MS / FRAME_MS - 1;
    }
}
