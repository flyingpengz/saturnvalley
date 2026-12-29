#include "platform/platform.h"
#include "sdl2_profile.h"
#include "sdl2_randomizer.h"
#include "game/boss_rush.h"
#include "sdl2_video.h"
#include "sdl2_effects.h"
#include "sdl2_audio.h"
#include "sdl2_rumble.h"
#include "sdl2_settings.h"
#include "sdl2_menu.h"
#include "sdl2_portrait.h"
#include "sdl2_screenshot.h"
#include "data/asset_pack.h"
#include "intro/title_screen.h"
#include "core/viewport.h"
#include "core/rewind.h"
#include "game/cheats.h"
#include "game/difficulty.h"
#include "game/smooth_camera.h"
#include "game/qol.h"
#include "snes/ppu.h"
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Initial window scale factor (window is resizable) */
#ifndef EB_WINDOW_SCALE
#define EB_WINDOW_SCALE 3
#endif

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static SDL_Texture *effects_tex; /* the frame while a screen effect is on */
static int texture_w, texture_h; /* the size `texture` was made at */

/* ---- Scaling to the window (sharp-bilinear) ----------------------------------
 * The frame is first drawn with nearest-neighbour at a whole-number factor N
 * into prescale_tex (W*N x H*N), then that texture is drawn once with linear
 * filtering to the output rectangle. Every source pixel comes out the same
 * size (to within the one blended edge pixel), with no blur inside pixels:
 * crisp at any window or screen size, where plain nearest-neighbour at a
 * fractional factor makes pixels of uneven width and plain linear blurs. N is
 * the output scale rounded up, so the linear pass only ever shrinks a little;
 * at an exact integer scale it is a 1:1 copy, i.e. plain nearest-neighbour.
 *
 * The output rectangle keeps the frame's aspect ratio, except that it fills
 * the window when the two differ by at most 1% (400x224 on a 16:9 screen is
 * 0.45% wider than 16:9): a sub-1% stretch is invisible, a 2-3 px black band
 * is not. */
static SDL_Texture *prescale_tex;
static int prescale_n = EB_WINDOW_SCALE;
#define PRESCALE_MAX 8
#define FILL_ASPECT_TOLERANCE 1.01f

/* Set between begin_frame and end_frame when there is a frame to draw into */
static pixel_t *locked_pixels;

/* The frame as the game draws it. show_frame() widens it for the window; debug
 * dumps, screen effects and the party of a smoothed frame read it as it is. */
static pixel_t headless_fb[EB_VIEWPORT_MAX_WIDTH * EB_VIEWPORT_MAX_HEIGHT];

/* Count of frames rendered, so scripted screenshots can tell whether the
 * current frame reached the framebuffer (sdl2_input_script.c) */
int video_frames_rendered;

/* ---- Smooth camera (presentation only; game/smooth_camera.h) ----------------
 * The stock camera scrolls BG by the integer leader position, so the scenery
 * judders 0/1/2 px per frame while Ness stays put (the original does this
 * too). With --smooth-camera, an eligible frame is rendered twice: the normal
 * pass (which also records which output pixels the party's sprites won) and a
 * pass with the party's OAM entries parked off-screen (scenery only). The
 * present step then draws the scenery shifted by the leader's sub-pixel
 * fraction, rounded to whole physical pixels, and the party pixels unshifted
 * on top. Game state is never modified (the parked OAM Y is restored before
 * returning).
 *
 * Both images share one ARGB8888 texture (scenery on top, the masked party
 * below), so a smoothed frame still costs one texture upload, which is the
 * expensive step on some renderers (~1 ms on macOS Metal); the normal
 * texture is not touched on those frames. */
static SDL_Texture *smooth_tex;      /* EB_VIEWPORT_WIDTH x 2*EB_VIEWPORT_HEIGHT */
static pixel_t scenery_fb[EB_VIEWPORT_MAX_WIDTH * EB_VIEWPORT_MAX_HEIGHT];
static uint8_t party_mask[EB_VIEWPORT_MAX_WIDTH * EB_VIEWPORT_MAX_HEIGHT];
static bool smooth_pending;          /* this frame presents smoothed */
/* Whether the last presented frame was the smoothed composite (its pixels are
 * in scenery_fb/headless_fb, not in `texture`), for platform_video_present_again. */
static bool last_frame_smooth;
static uint16_t smooth_frac_x, smooth_frac_y;

/* Headless capture of the final scaled output (EB_SMOOTH_CAMERA_CAPTURE=PATH):
 * a software renderer draws each rendered frame exactly as the window would at
 * EB_WINDOW_SCALE, and the result is appended to PATH as raw rgb24. It follows
 * the recorder's pause state (--record-paused, script 'record on|off'); add
 * --record-video /dev/null so headless frame-skip can't drop a frame. */
static FILE *capture_out;
static SDL_Surface *capture_surface;
static SDL_Renderer *capture_renderer;
static SDL_Texture *capture_texture;
static uint8_t capture_rgb[EB_VIEWPORT_MAX_WIDTH * EB_WINDOW_SCALE *
                           EB_VIEWPORT_MAX_HEIGHT * EB_WINDOW_SCALE * 3];

/* Optional timing report (EB_SMOOTH_CAMERA_PROFILE=1) */
static bool smooth_profile;
static uint64_t prof_a_ticks, prof_b_ticks, prof_present_ticks, prof_plain_ticks;
static uint32_t prof_plain_frames;
static uint32_t prof_frames;

/* pixel_t -> ARGB8888, built once with SDL's own conversion so the colours
 * match the normal texture exactly (SDL_ConvertPixels per frame costs
 * ~1 ms per image; the table lookup is a few hundred microseconds). */
static uint32_t *pixel_to_argb;
static const uint32_t *picture_colours; /* it, or a screen effect's version of it */

static bool create_colour_table(void) {
    if (!pixel_to_argb) {
        static uint16_t all[65536];
        for (int i = 0; i < 65536; i++)
            all[i] = (uint16_t)i;
        pixel_to_argb = malloc(65536 * sizeof(uint32_t));
        if (!pixel_to_argb ||
            SDL_ConvertPixels(65536, 1, SDL_PIXELFORMAT_BGR565, all, sizeof(all),
                              SDL_PIXELFORMAT_ARGB8888, pixel_to_argb,
                              65536 * sizeof(uint32_t)) != 0) {
            free(pixel_to_argb);
            pixel_to_argb = NULL;
            return false;
        }
    }
    if (!picture_colours)
        picture_colours = pixel_to_argb;
    return true;
}

/* The frame's own texture. 32-bit, because SDL's renderers have no BGR565 one:
 * SDL would convert it pixel by pixel, a third of the game thread's work. */
static SDL_Texture *create_frame_texture(void) {
    SDL_Texture *t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                       EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT);
    if (t)
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    return t;
}

/* One row of pixels to ARGB8888, in SDL's colours: each channel's top bits
 * repeat below it. Plain shifts, so the compiler does several at a time. */
static void widen_row(uint32_t *restrict out, const pixel_t *restrict in, int count) {
    for (int x = 0; x < count; x++) {
        const uint32_t v = in[x], r = v & 31, g = (v >> 5) & 63, b = v >> 11;
        out[x] = 0xFF000000u | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
    }
}

static void show_frame(void) {
    void *pixels;
    int pitch;
    if (SDL_LockTexture(texture, NULL, &pixels, &pitch) != 0)
        return;
    for (int y = 0; y < EB_VIEWPORT_HEIGHT; y++)
        widen_row((uint32_t *)((uint8_t *)pixels + (size_t)y * pitch), &headless_fb[y * EB_VIEWPORT_WIDTH],
                  EB_VIEWPORT_WIDTH);
    SDL_UnlockTexture(texture);
}

static bool create_smooth_textures(SDL_Renderer *r) {
    if (!create_colour_table())
        return false;
    smooth_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
                                   SDL_TEXTUREACCESS_STREAMING,
                                   EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT * 2);
    if (!smooth_tex)
        return false;
    SDL_SetTextureBlendMode(smooth_tex, SDL_BLENDMODE_BLEND);
    return true;
}

static void open_capture(const char *path) {
    capture_out = fopen(path, "wb");
    if (!capture_out) {
        fprintf(stderr, "smooth camera capture: cannot open %s\n", path);
        return;
    }
    capture_surface = SDL_CreateRGBSurfaceWithFormat(
        0, EB_VIEWPORT_WIDTH * EB_WINDOW_SCALE, EB_VIEWPORT_HEIGHT * EB_WINDOW_SCALE,
        32, SDL_PIXELFORMAT_RGB888); /* 32-bit, so blended fills work; written out as rgb24 */
    if (capture_surface)
        capture_renderer = SDL_CreateSoftwareRenderer(capture_surface);
    if (capture_renderer) {
        SDL_RenderSetLogicalSize(capture_renderer, EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT);
        SDL_RenderSetIntegerScale(capture_renderer, SDL_TRUE);
        capture_texture = SDL_CreateTexture(capture_renderer, SDL_PIXELFORMAT_BGR565,
                                            SDL_TEXTUREACCESS_STREAMING,
                                            EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT);
    }
    if (!capture_texture || !create_smooth_textures(capture_renderer)) {
        fprintf(stderr, "smooth camera capture: renderer setup failed: %s\n", SDL_GetError());
        fclose(capture_out);
        capture_out = NULL;
        return;
    }
    printf("CAPTURE video %dx%d rgb24\n", EB_VIEWPORT_WIDTH * EB_WINDOW_SCALE,
           EB_VIEWPORT_HEIGHT * EB_WINDOW_SCALE);
    fflush(stdout);
}

/* The scale the frame will be presented at (0 = not presented) */
static float present_scale(void) {
    float sx = 0, sy = 0;
    if (!platform_headless)
        return renderer ? (float)prescale_n : 0;
    if (!capture_renderer)
        return 0;
    SDL_RenderGetScale(capture_renderer, &sx, &sy);
    return sx < sy ? sx : sy;
}

static void scenery_send_scanline(int y, const pixel_t *pixels) {
    memcpy(&scenery_fb[y * EB_VIEWPORT_WIDTH], pixels, EB_VIEWPORT_WIDTH * sizeof(pixel_t));
}

static scanline_stamp_cb_t current_stamp_cb;

static void send_scanline_with_stamp(int y, const pixel_t *pixels) {
    current_stamp_cb(y, (pixel_t *)pixels);
    platform_video_send_scanline(y, pixels);
}

static void scenery_send_scanline_with_stamp(int y, const pixel_t *pixels) {
    current_stamp_cb(y, (pixel_t *)pixels);
    scenery_send_scanline(y, pixels);
}

/* Desktop override of src/platform/platform_render.c (linker precedence: this
 * object resolves the symbol, so the library's default member is not pulled).
 * With the smooth camera off this is exactly the default sequence. */
void platform_render_frame(scanline_stamp_cb_t fps_overlay_cb) {
    static SmoothCameraFrame sf;
    current_stamp_cb = fps_overlay_cb;
    scanline_callback_t send = fps_overlay_cb ? send_scanline_with_stamp
                                              : platform_video_send_scanline;

    smooth_pending = smooth_camera_enabled && present_scale() >= 2.0f &&
                     smooth_camera_prepare(&sf);

    platform_video_begin_frame();
    if (!smooth_pending) {
        uint64_t t = smooth_profile ? SDL_GetPerformanceCounter() : 0;
        ppu_render_frame(send);
        if (smooth_profile) {
            prof_plain_ticks += SDL_GetPerformanceCounter() - t;
            prof_plain_frames++;
        }
        platform_video_end_frame();
        return;
    }

    uint64_t t0 = SDL_GetPerformanceCounter();
    /* With windows open, the window layer (BG3) joins the party in the
     * unshifted foreground, so opening a menu doesn't move the scenery. */
    const uint8_t fg_layers = sf.windows ? PPU_LAYER_BG3 : 0;
    ppu_set_obj_mask(sf.party_oam, party_mask, fg_layers);
    ppu_render_frame(send);
    ppu_set_obj_mask(NULL, NULL, 0);
    uint64_t t1 = SDL_GetPerformanceCounter();

    /* Scenery pass: park the party's OAM entries below the screen and hide
     * the foreground BG layers, render, then put everything back so the game
     * sees its PPU state unchanged. */
    int16_t saved_y[128];
    for (int i = 0; i < 128; i++) {
        saved_y[i] = ppu.oam_full_y[i];
        if (sf.party_oam[i])
            ppu.oam_full_y[i] = EB_VIEWPORT_HEIGHT;
    }
    const uint8_t saved_tm = ppu.tm;
    static uint8_t saved_tm_lines[sizeof(ppu.tm_per_scanline)];
    if (fg_layers) {
        memcpy(saved_tm_lines, ppu.tm_per_scanline, sizeof(saved_tm_lines));
        ppu.tm &= (uint8_t)~fg_layers;
        for (size_t i = 0; i < sizeof(saved_tm_lines); i++)
            ppu.tm_per_scanline[i] &= (uint8_t)~fg_layers;
    }
    ppu_render_frame(fps_overlay_cb ? scenery_send_scanline_with_stamp
                                    : scenery_send_scanline);
    if (fg_layers) {
        ppu.tm = saved_tm;
        memcpy(ppu.tm_per_scanline, saved_tm_lines, sizeof(saved_tm_lines));
    }
    memcpy(ppu.oam_full_y, saved_y, sizeof(saved_y));
    uint64_t t2 = SDL_GetPerformanceCounter();

    smooth_frac_x = sf.frac_x;
    smooth_frac_y = sf.frac_y;
    platform_video_end_frame(); /* adds the composite (not vsync) to prof_present_ticks */

    if (smooth_profile) {
        prof_a_ticks += t1 - t0;
        prof_b_ticks += t2 - t1;
        if (++prof_frames == 300) {
            double us = 1e6 / (double)SDL_GetPerformanceFrequency() / prof_frames;
            double plain = prof_plain_frames
                ? 1e6 / (double)SDL_GetPerformanceFrequency() * prof_plain_ticks / prof_plain_frames
                : 0;
            printf("SMOOTHPROF/300fr: masked pass %.0f us, scenery pass %.0f us, "
                   "composite %.0f us (plain single pass %.0f us over %u frames)\n",
                   prof_a_ticks * us, prof_b_ticks * us, prof_present_ticks * us,
                   plain, (unsigned)prof_plain_frames);
            prof_plain_ticks = 0;
            prof_plain_frames = 0;
            fflush(stdout);
            prof_a_ticks = prof_b_ticks = prof_present_ticks = 0;
            prof_frames = 0;
        }
    }
}

/* Draw this frame onto r at k output pixels per frame pixel (rects are
 * scaled here rather than with SDL_RenderSetScale, whose effect on render
 * targets differs between SDL2 and sdl2-compat): the normal texture, or the
 * smoothed composite. */
/* ---- Reduce flashing (presentation only) ------------------------------------
 * Each rendered frame's average colour is compared with the average the
 * player last saw. When the brightness jumps by more than FLASH_STEP, a flat
 * layer of the last seen colour is drawn over the picture, just opaque enough
 * that the seen brightness moves by FLASH_STEP. A flash or a flicker becomes a
 * gentle pulse; ordinary fades move slower than FLASH_STEP and are untouched.
 * Game state, timing and the debug framebuffer are never modified. */
#define FLASH_STEP 12.0f /* brightness change allowed per frame, 0..255 */
static bool flash_have_seen;
static float flash_seen[3];      /* average R, G, B the player last saw */
static float flash_alpha;        /* overlay opacity for the current frame */
static uint8_t flash_colour[3];  /* overlay colour for the current frame */

static float flash_luma(const float c[3]) {
    return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
}

/* Once per rendered frame, from headless_fb (the complete picture in every mode) */
static void flash_update(void) {
    flash_alpha = 0;
    if (!settings_get(SETTING_REDUCE_FLASHING)) {
        flash_have_seen = false;
        return;
    }
    uint32_t sum[3] = {0, 0, 0}, n = 0;
    for (int y = 0; y < EB_VIEWPORT_HEIGHT; y += 4) {
        const pixel_t *row = &headless_fb[y * EB_VIEWPORT_WIDTH];
        for (int x = (y >> 2) & 3; x < EB_VIEWPORT_WIDTH; x += 4) {
            uint16_t p = row[x]; /* BGR565 */
            sum[0] += (p & 0x1f) * 255 / 31;
            sum[1] += ((p >> 5) & 0x3f) * 255 / 63;
            sum[2] += (p >> 11) * 255 / 31;
            n++;
        }
    }
    if (!n)
        return;
    float cur[3] = {(float)sum[0] / n, (float)sum[1] / n, (float)sum[2] / n};
    if (!flash_have_seen) {
        memcpy(flash_seen, cur, sizeof(cur));
        flash_have_seen = true;
        return;
    }
    float delta = SDL_fabsf(flash_luma(cur) - flash_luma(flash_seen));
    if (delta > FLASH_STEP)
        flash_alpha = 1.0f - FLASH_STEP / delta;
    for (int i = 0; i < 3; i++) {
        flash_colour[i] = (uint8_t)SDL_roundf(flash_seen[i]);
        flash_seen[i] = cur[i] + (flash_seen[i] - cur[i]) * flash_alpha;
    }
}

/* The layer's colour as the picture shows it: screen effects change colours */
static void flash_shown_colour(uint8_t out[3]) {
    memcpy(out, flash_colour, 3);
    if (!picture_colours || picture_colours == pixel_to_argb)
        return;
    const uint32_t c = picture_colours[(flash_colour[2] >> 3) << 11 | (flash_colour[1] >> 2) << 5 | flash_colour[0] >> 3];
    out[0] = (uint8_t)(c >> 16);
    out[1] = (uint8_t)(c >> 8);
    out[2] = (uint8_t)c;
}

static void flash_draw(SDL_Renderer *r, const SDL_Rect *full) {
    if (flash_alpha <= 0)
        return;
    uint8_t c[3];
    flash_shown_colour(c);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c[0], c[1], c[2],
                           (uint8_t)SDL_roundf(flash_alpha * 255));
    SDL_RenderFillRect(r, full);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
}

static void present_picture(SDL_Renderer *r, SDL_Texture *normal_tex, int k);

static void present_to(SDL_Renderer *r, SDL_Texture *normal_tex, int k) {
    const SDL_Rect full = {0, 0, EB_VIEWPORT_WIDTH * k, EB_VIEWPORT_HEIGHT * k};
    present_picture(r, normal_tex, k);
    flash_draw(r, &full);
}

static void present_picture(SDL_Renderer *r, SDL_Texture *normal_tex, int k) {
    const SDL_Rect full = {0, 0, EB_VIEWPORT_WIDTH * k, EB_VIEWPORT_HEIGHT * k};
    SDL_RenderClear(r);
    if (!smooth_pending) {
        SDL_RenderCopy(r, normal_tex, NULL, &full);
        return;
    }

    void *pixels;
    int pitch;
    if (SDL_LockTexture(smooth_tex, NULL, &pixels, &pitch) != 0)
        return;
    for (int y = 0; y < EB_VIEWPORT_HEIGHT; y++) {
        uint32_t *scenery_row = (uint32_t *)((uint8_t *)pixels + (size_t)y * pitch);
        uint32_t *party_row =
            (uint32_t *)((uint8_t *)pixels + (size_t)(y + EB_VIEWPORT_HEIGHT) * pitch);
        const pixel_t *s_src = &scenery_fb[y * EB_VIEWPORT_WIDTH];
        const pixel_t *p_src = &headless_fb[y * EB_VIEWPORT_WIDTH];
        const uint8_t *m = &party_mask[y * EB_VIEWPORT_WIDTH];
        for (int x = 0; x < EB_VIEWPORT_WIDTH; x++) {
            scenery_row[x] = picture_colours[s_src[x]];
            party_row[x] = m[x] ? picture_colours[p_src[x]] : 0;
        }
    }
    SDL_UnlockTexture(smooth_tex);

    /* Offset in logical pixels, snapped to whole physical pixels so every
     * source pixel stays exactly `scale` wide. The camera is at
     * integer + frac, so the scenery moves left/up by frac. */
    float scale = present_scale();
    float ox = SDL_roundf((float)smooth_frac_x * scale / 65536.0f) / scale;
    float oy = SDL_roundf((float)smooth_frac_y * scale / 65536.0f) / scale;

    SDL_RenderSetClipRect(r, &full);
    /* Underlay at the integer position: fills the < 1 px strip the shifted
     * copy uncovers at the right/bottom edge with the neighbouring rendered
     * column/row instead of black. */
    const SDL_Rect scenery_src = {0, 0, EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT};
    const SDL_Rect party_src = {0, EB_VIEWPORT_HEIGHT, EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT};
    SDL_RenderCopy(r, smooth_tex, &scenery_src, &full);
    SDL_FRect dst = {-ox * k, -oy * k, (float)full.w, (float)full.h};
    SDL_RenderCopyF(r, smooth_tex, &scenery_src, &dst);
    SDL_RenderCopy(r, smooth_tex, &party_src, &full);
    SDL_RenderSetClipRect(r, NULL);
}

bool record_is_paused(void); /* sdl2_record.c: --record-paused / 'record on|off' */

bool platform_video_capture_active(void) {
    return capture_out != NULL;
}

static void capture_frame(void) {
    if (record_is_paused())
        return;
    if (!smooth_pending)
        SDL_UpdateTexture(capture_texture, NULL, headless_fb, EB_VIEWPORT_WIDTH * sizeof(pixel_t));
    present_to(capture_renderer, capture_texture, 1);
    SDL_RenderPresent(capture_renderer);
    const int w = EB_VIEWPORT_WIDTH * EB_WINDOW_SCALE;
    const int h = EB_VIEWPORT_HEIGHT * EB_WINDOW_SCALE;
    for (int y = 0; y < h; y++) {
        const uint32_t *src = (const uint32_t *)((const uint8_t *)capture_surface->pixels +
                                                 (size_t)y * capture_surface->pitch);
        uint8_t *dst = &capture_rgb[(size_t)y * w * 3];
        for (int x = 0; x < w; x++) {
            dst[x * 3] = (uint8_t)(src[x] >> 16);
            dst[x * 3 + 1] = (uint8_t)(src[x] >> 8);
            dst[x * 3 + 2] = (uint8_t)src[x];
        }
    }
    fwrite(capture_rgb, 1, (size_t)w * h * 3, capture_out);
}

/* The last rendered frame (headless_fb also mirrors windowed frames) */
const pixel_t *video_last_frame(void) {
    return headless_fb;
}

/* Options that Android's own views and services carry out (Game.java) */
static void push_android_options(void) {
#ifdef __ANDROID__
    char text[64];
    SDL_snprintf(text, sizeof(text), "%d,%d,%d,%d,%d,%d", settings_get(SETTING_TOUCH_SIZE),
                 settings_get(SETTING_TOUCH_OPACITY), settings_get(SETTING_SECOND_BRIGHTNESS),
                 settings_get(SETTING_REFRESH), settings_get(SETTING_OTHER_AUDIO), settings_get(SETTING_REWIND));
    android_call("options", !settings_used(SETTING_RUN_BUTTON), text);
#endif
}

/* Redux with EarthBound's title: take it from the player's EarthBound pack,
 * which stays loaded. Without one, Redux's own title shows. */
static void find_original_title(void) {
#ifdef EB_RUNTIME_ASSETS
    GameProfile earthbound;
    if (title_original_kept() || !profile_locate(&earthbound, GAME_EARTHBOUND))
        return;
    if (asset_pack_visit(earthbound.pack, GAME_EARTHBOUND)) {
        title_original_keep();
        asset_pack_visit(NULL, game_variant);
    } else {
        fprintf(stderr, "Original title screen: no EarthBound data at %s\n", earthbound.pack);
    }
#endif
}

static void apply_cheats(void) {
    cheat_infinite_hp = settings_get(SETTING_CHEAT_HP) != 0;
    cheat_infinite_pp = settings_get(SETTING_CHEAT_PP) != 0;
    cheat_walk_walls = settings_get(SETTING_CHEAT_WALLS) != 0;
    cheat_no_enemies = settings_get(SETTING_CHEAT_NO_ENEMIES) != 0;
    cheat_win_on_touch = settings_get(SETTING_CHEAT_WIN_ON_TOUCH) != 0;
    cheat_exp_multiplier = 1 << settings_get(SETTING_CHEAT_EXP);
    cheat_always_drop = settings_get(SETTING_CHEAT_DROPS) != 0;
}

static void apply_fast_forward(void) {
    static const int speeds[] = {2, 3, 4, 6};
    qol_fast_forward_speed = speeds[settings_get(SETTING_FAST_FORWARD_SPEED)];
    qol_fast_forward_hold = settings_get(SETTING_FAST_FORWARD_BUTTON) != 0;
}

#ifdef __ANDROID__
/* Android reports a new screen size on its own thread, and SDL's renderer then
 * works on its render target right there. In the middle of a frame that left
 * the picture upside down, or black once the other thread had the GL context.
 * Hold such an event back and send it again from the game's thread. */
static SDL_threadID game_thread;
static SDL_atomic_t resize_waiting;

static int SDLCALL hold_resize(void *unused, SDL_Event *event) {
    (void)unused;
    if (event->type != SDL_WINDOWEVENT || SDL_ThreadID() == game_thread ||
        (event->window.event != SDL_WINDOWEVENT_SIZE_CHANGED &&
         event->window.event != SDL_WINDOWEVENT_DISPLAY_CHANGED))
        return 1;
    SDL_AtomicSet(&resize_waiting, 1);
    return 0;
}

static void keep_resizes_on_game_thread(void) {
    SDL_Event waiting[64];
    game_thread = SDL_ThreadID();
    /* Setting a filter empties the queue */
    int count = SDL_PeepEvents(waiting, SDL_arraysize(waiting), SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT);
    SDL_SetEventFilter(hold_resize, NULL);
    if (count > 0)
        SDL_PeepEvents(waiting, count, SDL_ADDEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT);
}

static void send_held_resize(void) {
    if (!SDL_AtomicSet(&resize_waiting, 0))
        return;
    SDL_Event event = {.window = {.type = SDL_WINDOWEVENT, .windowID = SDL_GetWindowID(window),
                                  .event = SDL_WINDOWEVENT_SIZE_CHANGED}};
    SDL_GetWindowSize(window, &event.window.data1, &event.window.data2);
    SDL_PushEvent(&event);
}
#endif

bool platform_video_init(void) {
    const char *env = getenv("EB_SMOOTH_CAMERA");
    if (env && env[0] && strcmp(env, "0") != 0)
        smooth_camera_enabled = true;
    if (settings_get(SETTING_SMOOTH_CAMERA))
        smooth_camera_enabled = true;
    env = getenv("EB_REDUCE_FLASHING"); /* scripted checks of the presentation filter */
    if (env && env[0] && strcmp(env, "0") != 0)
        settings_override(SETTING_REDUCE_FLASHING, 1);
    qol_faster_text = settings_get(SETTING_FASTER_TEXT) != 0;
    qol_finish_text = settings_get(SETTING_FINISH_TEXT) != 0;
    qol_skip_reminder_calls = settings_get(SETTING_SKIP_REMINDER_CALLS) != 0;
    qol_context_action = settings_get(SETTING_CONTEXT_ACTION) != 0;
    qol_faster_doors = settings_get(SETTING_FASTER_DOORS) != 0;
    qol_no_homesickness = settings_get(SETTING_NO_HOMESICKNESS) != 0;
    apply_fast_forward();
    hard_mode = settings_get(SETTING_HARD_MODE) != 0;
    qol_run_speed = settings_run_percent();
    apply_cheats();
    rewind_set_enabled(settings_get(SETTING_REWIND) != 0);
    env = getenv("EB_SMOOTH_CAMERA_PROFILE");
    smooth_profile = env && env[0] && strcmp(env, "0") != 0;

    if (platform_headless) {
        env = getenv("EB_SMOOTH_CAMERA_CAPTURE");
        if (env && env[0])
            open_capture(env);
        return true;  /* No window needed */
    }

    char title[80];
    SDL_snprintf(title, sizeof(title), "%s%s%s",
                 game_variant != GAME_REDUX ? "EarthBound" :
                 profile_redux_native() ? "MaternalBound Redux" : "MaternalBound Redux Preview - EarthBound story",
                 randomizer_active() ? " - Randomizer " : boss_rush_active ? " - Boss rush" : "", randomizer_active_code());
    window = SDL_CreateWindow(
        title,
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        EB_VIEWPORT_WIDTH * settings_get(SETTING_WINDOW_SCALE),
        EB_VIEWPORT_HEIGHT * settings_get(SETTING_WINDOW_SCALE),
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE |
#if !defined(_WIN32) && !defined(__ANDROID__)
            SDL_WINDOW_ALLOW_HIGHDPI | /* draw in real pixels on a Retina or scaled display */
#endif
            (settings_get(SETTING_FULLSCREEN) ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0)
    );
    if (!window) return false;

    SDL_DisplayMode mode;
    int display = SDL_GetWindowDisplayIndex(window);
    if (display >= 0 && SDL_GetDesktopDisplayMode(display, &mode) == 0) {
        printf("DISPLAY %d: %dx%d @ %d Hz; viewport %dx%d\n", display, mode.w, mode.h,
               mode.refresh_rate, EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT);
        fflush(stdout);
    }

    renderer = SDL_CreateRenderer(window, -1,
        SDL_RENDERER_ACCELERATED);
#ifdef SV_ISOLATED_TEST
    /* QA runs without a display (SDL_VIDEODRIVER=dummy) draw in software */
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
#endif
    if (!renderer) return false;
#ifdef __ANDROID__
    keep_resizes_on_game_thread();
#endif

    /* VSync (setting) — use runtime call for reliable driver support */
    SDL_RenderSetVSync(renderer, settings_get(SETTING_VSYNC) ? 1 : 0);

    /* Textures default to nearest-neighbour; only prescale_tex is linear */
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");

    texture = create_frame_texture();
    if (!texture) return false;
    texture_w = EB_VIEWPORT_WIDTH;
    texture_h = EB_VIEWPORT_HEIGHT;

    if (smooth_camera_enabled && !create_smooth_textures(renderer))
        return false;

    if (!menu_init(window, renderer))
        fprintf(stderr, "settings menu: init failed\n");

    return true;
}

void platform_video_shutdown(void) {
    screenshot_finish();
    if (capture_renderer) SDL_DestroyRenderer(capture_renderer); /* frees its textures */
    if (capture_surface)  SDL_FreeSurface(capture_surface);
    if (capture_out)      fclose(capture_out);
    capture_renderer = NULL;
    capture_surface = NULL;
    capture_out = NULL;
    free(pixel_to_argb);
    pixel_to_argb = NULL;
    picture_colours = NULL;
    effects_shutdown();
    if (effects_tex) SDL_DestroyTexture(effects_tex);
    effects_tex = NULL;
    menu_shutdown();
    if (prescale_tex) SDL_DestroyTexture(prescale_tex);
    prescale_tex = NULL;
    if (texture)  SDL_DestroyTexture(texture);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window)   SDL_DestroyWindow(window);
    texture = NULL;
    renderer = NULL;
    window = NULL;
}

void platform_video_picture_size(int *w, int *h) {
    int aspect = settings_get(SETTING_ASPECT);
    SDL_DisplayMode screen;
    if (aspect == ASPECT_AUTO &&
        SDL_GetDesktopDisplayMode(window ? SDL_max(SDL_GetWindowDisplayIndex(window), 0) : 0, &screen) == 0 &&
        screen.w > 0 && screen.h > 0) {
        float shape = (float)screen.w / screen.h, closest = 0;
#ifdef __ANDROID__
        if (shape < 1) shape = 1 / shape; /* played sideways, whichever way it is held now */
#endif
        for (int i = 0; i < ASPECT_COUNT; i++) {
            settings_aspect_size(i, w, h);
            float used = (float)*w / *h / shape; /* the part of the screen it fills */
            if (used > 1) used = 1 / used;
            if (used > closest) {
                closest = used;
                aspect = i;
            }
        }
    }
    settings_aspect_size(aspect, w, h);
}

void platform_video_screen_changed(void) {
    static int last_w, last_h;
    int w, h;
    if (platform_headless || settings_get(SETTING_ASPECT) != ASPECT_AUTO)
        return;
    platform_video_picture_size(&w, &h);
    if (last_w && (w != last_w || h != last_h))
        viewport_request(w, h);
    last_w = w;
    last_h = h;
}

/* The Scaling setting, with Auto settled for an out_w x out_h window: exact pixels
 * when the borders would hardly show, else sharp */
static int scaling_mode(int out_w, int out_h) {
    int mode = settings_get(SETTING_SCALING);
    if (mode != SCALING_AUTO)
        return mode;
    float s = fminf((float)out_w / EB_VIEWPORT_WIDTH, (float)out_h / EB_VIEWPORT_HEIGHT);
    return s >= 1 && s <= floorf(s) * 1.02f ? SCALING_INTEGER : SCALING_SHARP_BILINEAR;
}

/* Output rectangle for the frame in an out_w x out_h window (see the comment at
 * prescale_tex). */
static SDL_Rect output_rect(int out_w, int out_h) {
    float sx = (float)out_w / EB_VIEWPORT_WIDTH;
    float sy = (float)out_h / EB_VIEWPORT_HEIGHT;
    float s = sx < sy ? sx : sy;
    float smax = sx < sy ? sy : sx;
    if (scaling_mode(out_w, out_h) == SCALING_INTEGER) {
        int k = (int)s;
        if (k < 1) k = 1;
        s = (float)k;
    } else if (smax <= s * FILL_ASPECT_TOLERANCE) {
        return (SDL_Rect){0, 0, out_w, out_h};
    }
    int w = (int)lroundf(EB_VIEWPORT_WIDTH * s);
    int h = (int)lroundf(EB_VIEWPORT_HEIGHT * s);
    return (SDL_Rect){(out_w - w) / 2, (out_h - h) / 2, w, h};
}

/* The frame in a screen effect's colours. Those can fall between the ones a
 * 16-bit texture has, so it gets a 32-bit texture of its own. */
static SDL_Texture *effects_picture(void) {
    int w = 0, h = 0;
    if (effects_tex)
        SDL_QueryTexture(effects_tex, NULL, NULL, &w, &h);
    if (w != EB_VIEWPORT_WIDTH || h != EB_VIEWPORT_HEIGHT) {
        if (effects_tex)
            SDL_DestroyTexture(effects_tex);
        effects_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                        EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT);
    }
    void *pixels;
    int pitch;
    if (!effects_tex || SDL_LockTexture(effects_tex, NULL, &pixels, &pitch) != 0)
        return texture;
    for (int y = 0; y < EB_VIEWPORT_HEIGHT; y++) {
        uint32_t *row = (uint32_t *)((uint8_t *)pixels + (size_t)y * pitch);
        for (int x = 0; x < EB_VIEWPORT_WIDTH; x++)
            row[x] = picture_colours[headless_fb[y * EB_VIEWPORT_WIDTH + x]];
    }
    SDL_UnlockTexture(effects_tex);
    return effects_tex;
}

void platform_video_scale_mode(SDL_Texture *which, SDL_ScaleMode mode) {
    SDL_ScaleMode now;
    if (SDL_GetTextureScaleMode(which, &now) == 0 && now == mode)
        return;
    SDL_SetTextureScaleMode(which, mode);
    SDL_GL_BindTexture(which, NULL, NULL); /* noted here; other renderers have no such call */
}

/* Draw the frame to the window: nearest-neighbour into prescale_tex at the
 * whole-number factor prescale_n, then one linear pass to the output rect. */
static void draw_game(void) {
#ifdef __ANDROID__
    send_held_resize();
#endif
    int out_w = 0, out_h = 0;
    if (SDL_GetRendererOutputSize(renderer, &out_w, &out_h) != 0 || out_w <= 0 || out_h <= 0)
        return;
    SDL_Rect dst = output_rect(out_w, out_h);

    /* Integer and nearest scaling: one nearest-neighbour copy. The smoothed
     * composite still goes through the prescale target (at the nearest
     * whole-number factor), as it needs a render target to draw into. */
    const bool effects = effects_active() && create_colour_table();
    bool direct = scaling_mode(out_w, out_h) != SCALING_SHARP_BILINEAR && !effects;
    picture_colours = effects ? effects_colours(pixel_to_argb) : pixel_to_argb;

    float need = fmaxf((float)dst.w / EB_VIEWPORT_WIDTH, (float)dst.h / EB_VIEWPORT_HEIGHT);
    int n = (int)ceilf(need - 0.001f);
    if (n < 1) n = 1;
    if (n > PRESCALE_MAX) n = PRESCALE_MAX;
    if (!prescale_tex || n != prescale_n) {
        if (prescale_tex)
            SDL_DestroyTexture(prescale_tex);
        prescale_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                         SDL_TEXTUREACCESS_TARGET,
                                         EB_VIEWPORT_WIDTH * n, EB_VIEWPORT_HEIGHT * n);
        prescale_n = n;
    }
    if (prescale_tex)
        platform_video_scale_mode(prescale_tex, direct ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
    if (direct && !smooth_pending) {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, NULL, &dst);
        flash_draw(renderer, &dst);
        return;
    }

    if (prescale_tex && SDL_SetRenderTarget(renderer, prescale_tex) == 0) {
        present_to(renderer, effects && !smooth_pending ? effects_picture() : texture, n);
        SDL_SetRenderTarget(renderer, NULL);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        if (effects) {
            EffectsPicture p = {.picture = prescale_tex, .dst = dst, .frame = headless_fb, .colours = picture_colours,
                                .veil = flash_alpha};
            flash_shown_colour(p.veil_colour);
            if (smooth_pending) {
                p.shift_x = smooth_frac_x / 65536.0f;
                p.shift_y = smooth_frac_y / 65536.0f;
            }
            effects_draw(renderer, &p);
            return;
        }
        SDL_RenderCopy(renderer, prescale_tex, NULL, &dst);
        return;
    }
    /* No render-target support: nearest-neighbour straight to the rect */
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, &dst);
    flash_draw(renderer, &dst);
}


/* Window pixel (wx, wy) -> game-picture pixel (gx, gy) in viewport
 * coordinates. The window may be any size, fullscreen, and on a high-DPI
 * display (renderer output pixels differ from window points), so the point is
 * mapped through the output pixel size and the picture's output rectangle. */
bool platform_video_pointer_to_game(int wx, int wy, int *gx, int *gy) {
    if (platform_headless || !window || !renderer)
        return false;
    int ww = 0, wh = 0, out_w = 0, out_h = 0;
    SDL_GetWindowSize(window, &ww, &wh);
    if (ww <= 0 || wh <= 0 || SDL_GetRendererOutputSize(renderer, &out_w, &out_h) != 0 || out_w <= 0 || out_h <= 0)
        return false;
    float px = (float)wx * out_w / ww;
    float py = (float)wy * out_h / wh;
    SDL_Rect dst = output_rect(out_w, out_h);
    if (dst.w <= 0 || dst.h <= 0 || px < dst.x || py < dst.y ||
        px >= dst.x + dst.w || py >= dst.y + dst.h)
        return false;
    float fx = (px - dst.x) / dst.w, fy = (py - dst.y) / dst.h;
    if (!effects_unbend(&fx, &fy))
        return false;
    int x = (int)(fx * EB_VIEWPORT_WIDTH);
    int y = (int)(fy * EB_VIEWPORT_HEIGHT);
    if (x >= EB_VIEWPORT_WIDTH) x = EB_VIEWPORT_WIDTH - 1;
    if (y >= EB_VIEWPORT_HEIGHT) y = EB_VIEWPORT_HEIGHT - 1;
    *gx = x;
    *gy = y;
    return true;
}

static void keep_screenshot(void) {
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(renderer, &w, &h);
    SDL_Rect area = output_rect(w, h);
    screenshot_capture(renderer, &area);
}

/* The game picture, then the settings menu at the window's own resolution */
static void present_window(void) {
    last_frame_smooth = smooth_pending;
    draw_game();
    keep_screenshot();
    menu_render();
}

static char window_shot_path[256];

void platform_video_request_window_shot(const char *path) {
    SDL_strlcpy(window_shot_path, path, sizeof(window_shot_path));
}

/* Before a present: write the requested window shot, if any */
static void take_window_shot(void) {
    if (!window_shot_path[0] || !renderer)
        return;
    int w, h;
    SDL_GetRendererOutputSize(renderer, &w, &h);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (s && SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) == 0 &&
        SDL_SaveBMP(s, window_shot_path) == 0)
        printf("WINSHOT %s\n", window_shot_path);
    else
        printf("WINSHOT FAILED %s\n", SDL_GetError());
    fflush(stdout);
    SDL_FreeSurface(s);
    window_shot_path[0] = '\0';
}

void platform_video_present_again(void) {
    if (!renderer)
        return;
    smooth_pending = last_frame_smooth;
    draw_game();
    keep_screenshot();
    menu_render();
    smooth_pending = false;
    take_window_shot();
    SDL_RenderPresent(renderer);
}

/* The viewport size changed (the aspect-ratio setting took effect at a map
 * load): resize the frame textures, and the window when it is not fullscreen,
 * so the window keeps its scale. */
static void follow_viewport_size(void) {
    if (texture_w == EB_VIEWPORT_WIDTH && texture_h == EB_VIEWPORT_HEIGHT)
        return;
    SDL_Texture *t = create_frame_texture();
    if (!t) {
        fprintf(stderr, "video: cannot resize the frame to %dx%d: %s\n",
                EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT, SDL_GetError());
        return;
    }
    SDL_DestroyTexture(texture);
    texture = t;
    texture_w = EB_VIEWPORT_WIDTH;
    texture_h = EB_VIEWPORT_HEIGHT;
    if (prescale_tex) {
        SDL_DestroyTexture(prescale_tex); /* recreated at the new size by draw_game */
        prescale_tex = NULL;
    }
    if (smooth_tex) {
        SDL_DestroyTexture(smooth_tex);
        smooth_tex = NULL;
        if (!create_smooth_textures(renderer))
            smooth_camera_enabled = false;
    }
    smooth_pending = false;
    last_frame_smooth = false;
    platform_video_apply_setting(SETTING_WINDOW_SCALE);
}

void platform_video_begin_frame(void) {
    video_frames_rendered++;
    if (!platform_headless && renderer)
        follow_viewport_size();
    locked_pixels = headless_fb;
    if (!platform_headless && (texture_w != EB_VIEWPORT_WIDTH || texture_h != EB_VIEWPORT_HEIGHT)) {
        /* Resize failed. Keep the old texture untouched and retry next frame. */
        smooth_pending = false;
        locked_pixels = NULL;
    }
}

void platform_video_send_scanline(int y, const pixel_t *pixels) {
    if (locked_pixels)
        memcpy(&locked_pixels[y * EB_VIEWPORT_WIDTH], pixels, EB_VIEWPORT_WIDTH * sizeof(pixel_t));
}

pixel_t *platform_video_get_framebuffer(void) {
    return locked_pixels;
}

void platform_video_end_frame(void) {
    flash_update();
    effects_frame();
    if (platform_headless) {
        if (capture_out) {
            uint64_t t0 = SDL_GetPerformanceCounter();
            capture_frame();
            prof_present_ticks += smooth_pending ? SDL_GetPerformanceCounter() - t0 : 0;
        }
        smooth_pending = false;
        return; /* headless_fb stays readable for the debug dump */
    }
    if (locked_pixels && !smooth_pending)
        show_frame();
    locked_pixels = NULL;
    uint64_t t0 = SDL_GetPerformanceCounter();
    present_window();
    prof_present_ticks += smooth_pending ? SDL_GetPerformanceCounter() - t0 : 0;
    take_window_shot();
    SDL_RenderPresent(renderer);
    smooth_pending = false;
}

void platform_video_toggle_fullscreen(void) {
    if (!window)
        return;
    bool full = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
    settings_set(SETTING_FULLSCREEN, !full);
}

void platform_video_apply_setting(int id) {
    if (id == SETTING_SKIP_SELECTOR) {
        if (!platform_headless)
            profile_remember(game_variant, settings_get(SETTING_SKIP_SELECTOR));
        return;
    }
    if (id == SETTING_ASPECT) {
        /* Taken up at the next map load (core/viewport.h); the frame
         * textures and the window follow in follow_viewport_size() */
        int w, h;
        platform_video_picture_size(&w, &h);
        viewport_request(w, h);
        return;
    }
#ifdef SV_ANDROID_MENU
    if (id == SETTING_AUDIO_BUFFER) {
        platform_audio_buffer_changed();
        return;
    }
    if (id >= SETTING_SECOND_BRIGHTNESS && id <= SETTING_TOUCH_OPACITY) {
        push_android_options();
        return;
    }
#endif
    if (id == SETTING_RUMBLE) {
        if (settings_get(SETTING_RUMBLE))
            rumble_sample();
        return;
    }
    /* Gameplay options need no window (headless scripts set them too) */
    if (id == SETTING_CONTEXT_ACTION) {
        qol_context_action = settings_get(SETTING_CONTEXT_ACTION) != 0;
        return;
    }
    if (id == SETTING_SKIP_REMINDER_CALLS) {
        qol_skip_reminder_calls = settings_get(SETTING_SKIP_REMINDER_CALLS) != 0;
        return;
    }
    if (id == SETTING_RUN_SPEED) {
        qol_run_speed = settings_run_percent();
        return;
    }
    if (id == SETTING_ENDLESS_RUN) {
        qol_endless_run = settings_get(SETTING_ENDLESS_RUN) != 0;
        return;
    }
    if (id == SETTING_FASTER_DOORS) {
        qol_faster_doors = settings_get(SETTING_FASTER_DOORS) != 0;
        return;
    }
    if (id == SETTING_NO_HOMESICKNESS) {
        qol_no_homesickness = settings_get(SETTING_NO_HOMESICKNESS) != 0;
        return;
    }
    if (id == SETTING_FAST_FORWARD_SPEED || id == SETTING_FAST_FORWARD_BUTTON) {
        apply_fast_forward();
        return;
    }
    if (id == SETTING_HARD_MODE) {
        hard_mode = settings_get(SETTING_HARD_MODE) != 0;
        return;
    }
    if (id == SETTING_HIDE_BARS) {
        qol_hide_bars = settings_get(SETTING_HIDE_BARS) != 0;
        return;
    }
    if (id == SETTING_ORIGINAL_TITLE) {
        qol_original_title = settings_get(SETTING_ORIGINAL_TITLE) != 0;
        if (qol_original_title)
            find_original_title();
        return;
    }
    if (id == SETTING_FINISH_TEXT) {
        qol_finish_text = settings_get(SETTING_FINISH_TEXT) != 0;
        return;
    }
    if (id == SETTING_REWIND) {
        rewind_set_enabled(settings_get(SETTING_REWIND) != 0);
        push_android_options(); /* it has a touch button */
        return;
    }
    if (id >= SETTING_CHEAT_HP && id <= SETTING_CHEAT_DROPS) {
        apply_cheats();
        return;
    }
    if (id == SETTING_FASTER_TEXT) {
        qol_faster_text = settings_get(SETTING_FASTER_TEXT) != 0;
        return;
    }
    if (!window)
        return;
    switch (id) {
    case SETTING_FULLSCREEN:
        if (SDL_SetWindowFullscreen(window, settings_get(SETTING_FULLSCREEN)
                                              ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) == 0 &&
            !settings_get(SETTING_FULLSCREEN))
            platform_video_apply_setting(SETTING_WINDOW_SCALE);
        break;
    case SETTING_WINDOW_SCALE:
        if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP)) {
            /* Resize about the window's centre and keep it on the display it is
             * on, so a window moved to a second monitor stays there. */
            int k = settings_get(SETTING_WINDOW_SCALE);
            int x, y, w, h, nw = EB_VIEWPORT_WIDTH * k, nh = EB_VIEWPORT_HEIGHT * k;
            SDL_GetWindowPosition(window, &x, &y);
            SDL_GetWindowSize(window, &w, &h);
            SDL_Rect area;
            int display = SDL_GetWindowDisplayIndex(window);
            x += (w - nw) / 2;
            y += (h - nh) / 2;
            if (display >= 0 && SDL_GetDisplayUsableBounds(display, &area) == 0) {
                if (x + nw > area.x + area.w) x = area.x + area.w - nw;
                if (y + nh > area.y + area.h) y = area.y + area.h - nh;
                if (x < area.x) x = area.x;
                if (y < area.y) y = area.y;
            }
            SDL_SetWindowSize(window, nw, nh);
            SDL_SetWindowPosition(window, x, y);
        }
        break;
    case SETTING_VSYNC:
        SDL_RenderSetVSync(renderer, settings_get(SETTING_VSYNC) ? 1 : 0);
        break;
    case SETTING_SMOOTH_CAMERA:
        if (settings_get(SETTING_SMOOTH_CAMERA) && !smooth_tex &&
            !create_smooth_textures(renderer)) {
            smooth_camera_enabled = false;
            break;
        }
        smooth_camera_enabled = settings_get(SETTING_SMOOTH_CAMERA) != 0;
        break;
    default:
        break;
    }
}

/* The game asks for VSync off while fast-forwarding. On PC that tears badly,
 * so keep the player's VSync setting: fast-forward already draws only one
 * frame in qol_fast_forward_speed and paces the rest itself. */
void platform_video_set_vsync(bool enabled) {
    (void)enabled;
    if (renderer)
        SDL_RenderSetVSync(renderer, settings_get(SETTING_VSYNC) ? 1 : 0);
}

bool platform_video_set_icon(void) {
    OverworldPortrait sprite;
    if (!window || !read_overworld_portrait(171, &sprite)) /* MR_SATURN */
        return false;
    /* Square 64x64 canvas, sprite scaled by whole pixels and centred at the
     * bottom, so it stays crisp when Windows shrinks it for the taskbar. */
    const int size = 64;
    int big = sprite.width > sprite.height ? sprite.width : sprite.height;
    int scale = big > 0 ? size / big : 1;
    if (scale < 1) scale = 1;
    SDL_Surface *icon = SDL_CreateRGBSurfaceWithFormat(0, size, size, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!icon)
        return false;
    SDL_FillRect(icon, NULL, 0);
    Uint32 colors[16] = {0};
    for (int i = 1; i < 16; ++i) {
        uint16_t c = sprite.palette[i];
        int r = (c & 31) * 255 / 31, g = ((c >> 5) & 31) * 255 / 31, b = ((c >> 10) & 31) * 255 / 31;
        colors[i] = 0xFF000000u | (Uint32)r << 16 | (Uint32)g << 8 | (Uint32)b;
    }
    int left = (size - sprite.width * scale) / 2;
    int top = size - sprite.height * scale - (size - sprite.height * scale) / 4;
    Uint32 *px = (Uint32 *)icon->pixels;
    int pitch = icon->pitch / 4;
    for (int y = 0; y < sprite.height; ++y)
        for (int x = 0; x < sprite.width; ++x) {
            int ink = sprite.indices[y][x];
            if (!ink) continue;
            for (int dy = 0; dy < scale; ++dy)
                for (int dx = 0; dx < scale; ++dx)
                    px[(top + y * scale + dy) * pitch + left + x * scale + dx] = colors[ink];
        }
    SDL_SetWindowIcon(window, icon);
    const char *dump = SDL_getenv("EB_ICON_DUMP"); /* tests: save the icon */
    if (dump)
        SDL_SaveBMP(icon, dump);
    SDL_FreeSurface(icon);
    return true;
}
