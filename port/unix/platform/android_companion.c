/* Read a snapshot on the game thread. The Android UI never touches game
 * memory, PPU state or the decompression scratch space used by gameplay. */
#ifdef __ANDROID__
#include <SDL.h>
#include <jni.h>
#include <string.h>
#include "battle_backdrop.h"
#include "sdl2_backups.h"
#include "sdl2_settings.h"
#include "sdl2_menu.h"
#include "sdl2_portrait.h"
#include "core/decomp.h"
#include "core/mode_stack.h"
#include "data/assets.h"
#include "entity/buffer_layout.h"
#include "game/boss_rush.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/position_buffer.h"
#include "game/text.h"
#include "game/town_map.h"
#include "game/window.h"
#include "game/qol.h"
#include "game_main.h"
#include "platform/platform.h"
#include "include/binary.h"

enum { WIDTH = 256, HEIGHT = 224, PARTY_START = 7, PARTY_STRIDE = 11 };
static uint16_t pending_aux;

bool android_call(const char *method, bool flag, const char *text) {
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    if (!env || (*env)->PushLocalFrame(env, 8) < 0) return false;
    bool ok = false;
    jobject game = SDL_AndroidGetActivity();
    jclass cls = game ? (*env)->GetObjectClass(env, game) : NULL;
    jmethodID id = cls ? (*env)->GetMethodID(env, cls, method, "(ZLjava/lang/String;)V") : NULL;
    jstring arg = id ? (*env)->NewStringUTF(env, text) : NULL;
    if (arg) {
        (*env)->CallVoidMethod(env, game, id, (jboolean)flag, arg);
        ok = true;
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        ok = false;
    }
    (*env)->PopLocalFrame(env, NULL);
    if (!ok) SDL_Log("Activity call failed: %s", method);
    return ok;
}

/* ---- The windows that pick a save file (Game.java) ----
 * The player chooses while the game is paused. Java works with a file of ours
 * and calls back on its own thread, so the answer waits for the next frame. */
enum { PICK_NONE, PICK_EXPORTED, PICK_EXPORT_FAILED, PICK_IMPORT, PICK_IMPORT_FAILED };
static SDL_atomic_t pick_answer;

static void transfer_path(char *out, size_t size) {
    SDL_snprintf(out, size, "%s/transfer.srm", SDL_AndroidGetInternalStoragePath());
}

JNIEXPORT void JNICALL Java_com_flyingpengz_saturnvalley_Game_savePicked(JNIEnv *env, jobject game, jint answer) {
    (void)env;
    (void)game;
    SDL_AtomicSet(&pick_answer, answer);
}

void save_pick_export(const char *suggested_name) {
    char path[1024];
    transfer_path(path, sizeof(path));
    if (!save_export(path) || !android_call("pickSave", true, suggested_name))
        menu_save_exported(false);
}

void save_pick_import(void) {
    if (!android_call("pickSave", false, ""))
        menu_save_picked("");
}

void save_pick_update(void) {
    const int answer = SDL_AtomicSet(&pick_answer, PICK_NONE);
    char path[1024] = "";
    if (answer == PICK_EXPORTED || answer == PICK_EXPORT_FAILED)
        menu_save_exported(answer == PICK_EXPORTED);
    if (answer == PICK_IMPORT)
        transfer_path(path, sizeof(path));
    if (answer == PICK_IMPORT || answer == PICK_IMPORT_FAILED)
        menu_save_picked(path);
}

/* Its button is tapped, so with Hold a tap holds and the next one lets go.
 * Without the second screen there is no button, so nothing stays held. */
static bool fast_forward_held;

uint16_t companion_take_aux(void) {
    if (!qol_fast_forward_hold || !settings_get(SETTING_DUAL_SCREEN))
        fast_forward_held = false;
    uint16_t result = pending_aux | (fast_forward_held ? AUX_FAST_FORWARD : 0);
    pending_aux = 0;
    return result;
}

static jint rgb(unsigned color) {
    return 0xff000000u | (((color & 31) * 255 / 31) << 16) |
        ((((color >> 5) & 31) * 255 / 31) << 8) | (((color >> 10) & 31) * 255 / 31);
}

static int pixel(const uint8_t *tile, int x, int y) {
    const uint8_t *p = tile + 2 * (y & 7);
    int bit = 7 - (x & 7);
    return ((p[0] >> bit) & 1) | (((p[1] >> bit) & 1) << 1) |
           (((p[16] >> bit) & 1) << 2) | (((p[17] >> bit) & 1) << 3);
}

/* Same placement list and event gates as render_town_map_icons. The handheld
 * view keeps signs steady and draws its own moving marker above them. */
static void sign(jint *pixels, const uint8_t *tiles, size_t bytes, const uint8_t *entry) {
    const uint8_t *ptrs = ASSET_DATA(ASSET_TOWN_MAPS_ICON_SPRITEMAP_PTRS_BIN);
    const uint8_t *sprites = ASSET_DATA(ASSET_TOWN_MAPS_ICON_SPRITEMAPS_BIN);
    const uint8_t *pal = ASSET_DATA(ASSET_TOWN_MAPS_ICON_PAL);
    size_t index = 2 * entry[2];
    if (!ptrs || !sprites || !pal || index + 2 > ASSET_SIZE(ASSET_TOWN_MAPS_ICON_SPRITEMAP_PTRS_BIN)) return;
    uint16_t ptr = read_u16_le(ptrs + index);
    if (ptr < 0xf203) return;
    size_t base = ptr - 0xf203, off = base;
    for (int piece = 0; piece < 128 && off + 5 <= ASSET_SIZE(ASSET_TOWN_MAPS_ICON_SPRITEMAPS_BIN); piece++) {
        const uint8_t *s = sprites + off;
        if (s[0] == 0x80) {
            off = base + read_u16_le(s+1);
            continue;
        }
        int size = (s[4] & 1) ? 16 : 8;
        int attr = s[2];
        for (int j = 0; j < size; j++) {
            int y = entry[1] + (int8_t)s[0] + j;
            if (y < 0 || y >= HEIGHT) continue;
            for (int i = 0; i < size; i++) {
                int x = entry[0] + (int8_t)s[3] + i;
                if (x < 0 || x >= WIDTH) continue;
                int tx = (attr & 64) ? size - 1 - i : i;
                int ty = (attr & 128) ? size - 1 - j : j;
                int tile = s[1] + ((attr & 1) << 8) + tx/8 + 16*(ty/8);
                if (32u * (tile + 1) > bytes) continue;
                int color = pixel(tiles + 32 * tile, tx, ty);
                size_t offset = 2 * (color + 16 * ((attr >> 1) & 7));
                if (color && offset + 2 <= ASSET_SIZE(ASSET_TOWN_MAPS_ICON_PAL))
                    pixels[y * WIDTH + x] = rgb(read_u16_le(pal + offset));
            }
        }
        if (s[4] & 128) break;
        off += 5;
    }
}

static unsigned signs(int id, jint *pixels) {
    const uint8_t *entries = ASSET_DATA(ASSET_TOWN_MAPS_ICON_PLACEMENT_BIN);
    const uint8_t *labels = ASSET_DATA(ASSET_TOWN_MAPS_LABEL_GFX_LZHAL);
    if (!entries || !labels) return 0;
    size_t length = ASSET_SIZE(ASSET_TOWN_MAPS_ICON_PLACEMENT_BIN);
    uint8_t tiles[0x2400];
    size_t bytes = pixels ? decomp(labels, ASSET_SIZE(ASSET_TOWN_MAPS_LABEL_GFX_LZHAL),
                                   tiles, sizeof(tiles)) : 0;
    unsigned signature = 0;
    int current = 1;
    for (size_t pos = 0; pos < length && current <= id;) {
        if (entries[pos] == 255) {
            current++;
            pos++;
            continue;
        }
        if (pos + 5 > length) break;
        if (current == id) {
            int flag = read_u16_le(entries + pos + 3);
            bool show = event_flag_get(flag & 0x7fff) == !!(flag & 0x8000);
            signature = signature * 31u + show;
            if (show && pixels) sign(pixels, tiles, bytes, entries + pos);
        }
        pos += 5;
    }
    return signature;
}

/* Redux's maps have 768 tiles; EarthBound's have 512 (town_map.c). */
enum { MAP_GFX_SIZE = 0x6000 };

/* Same 2 palettes, 32-column tilemap and planar 4bpp tiles as town_map.c.
 * Cache the bitmap on the display, transferring only the marker while moving. */
static jintArray map_pixels(JNIEnv *env, int id) {
    static uint8_t data[BUF_TOWN_MAP_GFX + MAP_GFX_SIZE];
    memset(data, 0, sizeof(data));
    int asset = ASSET_TOWN_MAPS(id - 1);
    if (!ASSET_DATA(asset) || decomp(ASSET_DATA(asset), ASSET_SIZE(asset), data, sizeof(data)) <= BUF_TOWN_MAP_GFX)
        return NULL;
    jint palette[32];
    for (int i = 0; i < 32; i++) {
        palette[i] = rgb(read_u16_le(data + i * 2));
    }
    jint *pixels = SDL_malloc(WIDTH * HEIGHT * sizeof(jint));
    if (!pixels) return NULL;
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            int entry = read_u16_le(data + BUF_TOWN_MAP_TILEMAP + 2 * (32 * (y / 8) + x / 8));
            int tile = entry & 1023;
            int row = (y & 7) ^ ((entry & 0x8000) ? 7 : 0);
            int column = (x & 7) ^ ((entry & 0x4000) ? 7 : 0);
            int index = tile < MAP_GFX_SIZE / 32 ?
                pixel(data + BUF_TOWN_MAP_GFX + tile * 32, column, row) : 0;
            if (index && (entry & 1024)) index += 16;
            pixels[y * WIDTH + x] = palette[index];
        }
    }
    signs(id, pixels);
    jintArray array = (*env)->NewIntArray(env, WIDTH * HEIGHT);
    if (array) (*env)->SetIntArrayRegion(env, array, 0, WIDTH * HEIGHT, pixels);
    SDL_free(pixels);
    return array;
}

/* What the second screen is drawn with, all of it from the player's ROM: the
 * letters, the frame of a window in its flavor, the party and Mr. Saturn.
 * Companion.java has the same places. */
enum {
    ART_WIDTH = 256, ART_HEIGHT = 176, ART_LETTERS = 95, ART_FRAME_Y = 96, ART_FRAME = 17,
    ART_PEOPLE_Y = 120, ART_PEOPLE_STEP = 40, ART_PEOPLE = 5, ART_SIZES = ART_LETTERS + 2 * ART_PEOPLE,
    SPRITE_NESS = 1, SPRITE_MR_SATURN = 171
};

static void art_person(jint *pixels, jint *sizes, int place, int sprite) {
    OverworldPortrait picture;
    if (!read_overworld_frame((uint16_t)sprite, 2, 0, &picture) ||
        picture.width > ART_PEOPLE_STEP || picture.height > ART_HEIGHT - ART_PEOPLE_Y) return;
    sizes[ART_LETTERS + 2 * place] = picture.width;
    sizes[ART_LETTERS + 2 * place + 1] = picture.height;
    for (int y = 0; y < picture.height; y++)
        for (int x = 0; x < picture.width; x++)
            if (picture.indices[y][x]) {
                unsigned color = picture.palette[picture.indices[y][x]], green = (color >> 5) & 31;
                /* without the green shadow he stands on, as in the main menu */
                if (sprite == SPRITE_MR_SATURN && green > (color & 31) && green > (color >> 10 & 31)) continue;
                pixels[(ART_PEOPLE_Y + y) * ART_WIDTH + place * ART_PEOPLE_STEP + x] = rgb(color);
            }
}

static void send_art(JNIEnv *env, jobject game, jclass cls, const jint *values, int count) {
    static struct { uint16_t colors[3]; int people[4]; bool sent; } last;
    uint16_t colors[3] = {0x7BDE, 0x4A51, 0x0842}; /* as menu_theme() */
    text_window_colours(colors);
    int people[4] = {0};
    for (int i = 0; PARTY_START + (i + 1) * PARTY_STRIDE <= count; i++)
        people[i] = values[PARTY_START + i * PARTY_STRIDE + PARTY_STRIDE - 1];
    const uint8_t *frame = text_window_border_tiles();
    if (!frame || !font_get_glyph(FONT_ID_NORMAL, 0)) return;
    if (last.sent && !memcmp(last.colors, colors, sizeof(colors)) && !memcmp(last.people, people, sizeof(people)))
        return;
    jint *pixels = SDL_calloc(ART_WIDTH * ART_HEIGHT, sizeof(jint));
    if (!pixels) return;
    jint sizes[ART_SIZES] = {0};
    for (int i = 0; i < ART_LETTERS; i++) {
        const uint8_t *bits = font_get_glyph(FONT_ID_NORMAL, i);
        if (!bits) continue;
        sizes[i] = SDL_min(16, font_get_width(FONT_ID_NORMAL, i));
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < sizes[i]; x++)
                if (!(bits[(x / 8) * 16 + y] & (0x80 >> (x % 8)))) /* inverted, in columns of 8x16 */
                    pixels[(i / 16 * 16 + y) * ART_WIDTH + i % 16 * 16 + x] = -1;
    }
    /* A corner of 8 pixels, one to stretch and the corner again, as draw_window_frame() */
    for (int y = 0; y < ART_FRAME; y++)
        for (int x = 0; x < ART_FRAME; x++) {
            int tile = x == 8 ? 1 : y == 8 ? 2 : 0;
            int row = y > 8 ? 16 - y : y % 8, bit = x > 8 ? x - 9 : 7 - x % 8;
            const uint8_t *planes = frame + tile * 16 + row * 2;
            int ink = x == 8 && y == 8 ? 3 : ((planes[0] >> bit) & 1) | (((planes[1] >> bit) & 1) << 1);
            if (ink) pixels[(ART_FRAME_Y + y) * ART_WIDTH + x] = rgb(colors[ink - 1]);
        }
    for (int i = 0; i < 4; i++)
        if (people[i] >= 1 && people[i] <= 4) art_person(pixels, sizes, i, SPRITE_NESS + people[i] - 1);
    art_person(pixels, sizes, 4, SPRITE_MR_SATURN);
    jintArray size_array = (*env)->NewIntArray(env, ART_SIZES);
    jintArray pixel_array = (*env)->NewIntArray(env, ART_WIDTH * ART_HEIGHT);
    jmethodID method = (*env)->GetMethodID(env, cls, "companionArt", "([I[I)V");
    if (size_array && pixel_array && method) {
        (*env)->SetIntArrayRegion(env, size_array, 0, ART_SIZES, sizes);
        (*env)->SetIntArrayRegion(env, pixel_array, 0, ART_WIDTH * ART_HEIGHT, pixels);
        (*env)->CallVoidMethod(env, game, method, size_array, pixel_array);
        memcpy(last.colors, colors, sizeof(colors));
        memcpy(last.people, people, sizeof(people));
        last.sent = true;
    }
    SDL_free(pixels);
}

/* First words: map ID (-1 before obtaining it), marker x/y, run mode, flags,
 * money carried and in the bank. Each party row contains five letters, HP, max
 * HP, PP, max PP, the level and which of the four it is. */
static int snapshot(jint *out, bool playing) {
    /* Redux's own run has no Off */
    out[3] = settings_used(SETTING_RUN_BUTTON) ? settings_get(SETTING_RUN_BUTTON) : 1 + settings_get(SETTING_REDUX_RUN);
    out[4] = (game_is_fast_forward() ? 1 : 0) | (qol_run_held || qol_redux_run == REDUX_RUN_ON || redux_running() ? 2 : 0) |
             (menu_is_open() ? 4 : 0) | (boss_rush_active ? 64 : 0);
    int count = PARTY_START;
    if (!playing) {
        out[4] = 16;
        return count;
    }
    if (!g_mode_stack.depth || g_mode_stack.mode[0] != GAME_MODE_OVERWORLD ||
        g_mode_stack.state[0].overworld.phase >= OWP_BOOT_SETUP) return count;
    out[5] = (jint)game_state.money_carried;
    out[6] = (jint)game_state.bank_balance;
    int members = SDL_min(4, game_state.player_controlled_party_count);
    bool has_map = town_map_in_key_items();
    for (int i = 0; i < members; i++) {
        int id = game_state.party_members[i];
        if (id < 1 || id > TOTAL_PARTY_COUNT) continue;
        const CharStruct *c = &party_characters[id - 1];
        for (int j = 0; j < 5; j++) out[count++] = c->name[j] < 0xB0 ? eb_char_to_ascii(c->name[j]) : '?';
        out[count++] = c->current_hp;
        out[count++] = c->max_hp;
        out[count++] = c->current_pp;
        out[count++] = c->max_pp;
        out[count++] = c->level;
        out[count++] = id;
        if (memchr(c->items, 0xca, sizeof(c->items))) has_map = true;
    }
    if (g_mode_stack.depth == 1) out[4] |= 8;
    if (party_can_use_psi()) out[4] |= 32;
    if (!has_map) {
        out[0] = -1;
        return count;
    }
    const uint8_t *sectors = ASSET_DATA(ASSET_DATA_PER_SECTOR_TOWN_MAP_BIN);
    size_t offset = (game_state.leader_y_coord / 128) * 96 + (game_state.leader_x_coord >> 8) * 3;
    if (sectors && offset + 2 < ASSET_SIZE(ASSET_DATA_PER_SECTOR_TOWN_MAP_BIN)) {
        int id = sectors[offset] & 15;
        if (id >= 1 && id <= 6) {
            out[0] = id;
            out[1] = sectors[offset + 1];
            out[2] = sectors[offset + 2];
        }
    }
    return count;
}

/* Fills the second screen with the battle's moving background, 30 times a second. */
static void send_backdrop(JNIEnv *env, jobject game, jclass cls, bool playing) {
    static uint32_t pixels[BACKDROP_WIDTH * BACKDROP_HEIGHT];
    static jintArray array; /* kept, so that a battle leaves no garbage */
    static bool sent;
    const bool battle = playing && battle_backdrop(pixels);
    if (!battle && !sent) return;
    if (!array) {
        jintArray local = (*env)->NewIntArray(env, BACKDROP_WIDTH * BACKDROP_HEIGHT);
        if (local) array = (*env)->NewGlobalRef(env, local);
        if (!array) return;
    }
    jmethodID method = (*env)->GetMethodID(env, cls, "companionBattle", "([I)V");
    if (!method) return;
    if (battle) (*env)->SetIntArrayRegion(env, array, 0, BACKDROP_WIDTH * BACKDROP_HEIGHT, (const jint *)pixels);
    (*env)->CallVoidMethod(env, game, method, battle ? array : NULL);
    sent = battle;
}

void companion_tick(bool playing) {
    static bool enabled;
    static Uint32 last, last_backdrop;
    bool want = settings_get(SETTING_DUAL_SCREEN) != 0;
    if (!want && !enabled) return;
    Uint32 now = SDL_GetTicks();
    const bool all = want != enabled || now - last >= 125;
    if (!all && now - last_backdrop < 30) return;
    last_backdrop = now;
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    if (!env || (*env)->PushLocalFrame(env, 16) < 0) return;
    jobject game = SDL_AndroidGetActivity();
    if (!game) goto done;
    jclass cls = (*env)->GetObjectClass(env, game);
    if (want) send_backdrop(env, game, cls, playing);
    if (!all || (*env)->ExceptionCheck(env)) goto done;
    last = now;
    jmethodID poll = (*env)->GetMethodID(env, cls, "companionPoll", "(Z)I");
    if (!poll) goto done;
    jint status = (*env)->CallIntMethod(env, game, poll, want);
    if ((*env)->ExceptionCheck(env)) goto done;
    enabled = want;
    if (status < 0) fast_forward_held = false;
    if (!want || status < 0) goto done;
    jint values[PARTY_START + 4 * PARTY_STRIDE] = {0};
    int count = snapshot(values, playing);
    send_art(env, game, cls, values, count);
    if ((*env)->ExceptionCheck(env)) goto done;
    if (!playing) {
        /* The shortcuts belong to the game */
    } else if (status & 256) menu_companion_states();
    else if (!menu_is_open()) {
        if ((status & 512) && (values[4] & 8)) pending_aux |= AUX_GOODS;
        if ((status & 4096) && (values[4] & 8)) pending_aux |= AUX_PSI;
        if ((status & 8192) && (values[4] & 8)) pending_aux |= AUX_EQUIP;
        if (status & 1024) {
            if (qol_fast_forward_hold) fast_forward_held = !fast_forward_held;
            else pending_aux |= AUX_FAST_FORWARD;
        }
        if (status & 2048) pending_aux |= AUX_TOGGLE_RUN;
    }
    jintArray data = (*env)->NewIntArray(env, count);
    if (!data) goto done;
    (*env)->SetIntArrayRegion(env, data, 0, count, values);
    jintArray pixels = NULL;
    static unsigned last_signs;
    if (values[0] > 0) {
        unsigned visible = signs(values[0], NULL);
        if (values[0] != (status & 255) || visible != last_signs) {
            pixels = map_pixels(env, values[0]);
            if (pixels) last_signs = visible;
        }
    }
    if ((*env)->ExceptionCheck(env)) goto done;
    jmethodID update = (*env)->GetMethodID(env, cls, "companionUpdate", "([I[I)V");
    if (update) (*env)->CallVoidMethod(env, game, update, data, pixels);
done:
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        SDL_Log("Companion display update failed");
    }
    (*env)->PopLocalFrame(env, NULL);
}
#endif
