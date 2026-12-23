#include "sdl2_effects.h"
#include "sdl2_settings.h"
#include "core/mode_stack.h"
#include "core/viewport.h"
#include "game/cheats.h"
#include "game/overworld.h"
#include "game/window.h"
#include <stdlib.h>
#include <string.h>

#define CURVE_X 0.035f /* how far a corner is pulled in, as a share of half the picture */
#define CURVE_Y 0.050f
#define GRID_X 32
#define GRID_Y 20

/* What one kind of screen looks like, at Normal strength */
typedef struct {
    float lines;    /* darkness between rows */
    float columns;  /* darkness between columns (the grid of a handheld screen) */
    float mask;     /* depth of the red, green and blue stripes */
    float soft;     /* sideways blur, in game pixels */
    float glow;     /* light spilling from bright areas */
    float lift;     /* brightens the picture to make up for the dark lines */
    float corners;  /* darkening towards the edges */
} Screen;

static const Screen screens[SCREEN_COUNT] = {
    [SCREEN_OLD_TV] = {.lines = .34f, .mask = .07f, .soft = .6f, .glow = .38f, .lift = .30f, .corners = .10f},
    [SCREEN_ARCADE] = {.lines = .60f, .mask = .16f, .glow = .24f, .lift = .70f},
    [SCREEN_HANDHELD] = {.lines = .30f, .columns = .30f, .lift = .16f},
};
static const float strengths[] = {.6f, 1, 1.4f};

static float strength(void) {
    return strengths[settings_get(SETTING_EFFECT_STRENGTH)];
}

static bool curved(void) {
    return settings_get(SETTING_EFFECT_CURVE) != 0;
}

bool effects_active(void) {
    return settings_get(SETTING_EFFECT_SCREEN) || settings_get(SETTING_EFFECT_COLOURS) ||
           settings_get(SETTING_EFFECT_MINIATURE) || curved();
}

/* ---- Miniature: only while walking around ----------------------------------
 * Blur over a window would make its text hard to read, and a battle or the
 * title screen has no near and far. */
static float miniature_fade;

void effects_frame(void) {
    const bool walking = game_in_play() && g_mode_stack.depth == 1 && !ow.battle_mode &&
                         !ow.battle_swirl_countdown && !any_window_open();
    miniature_fade += walking ? 1 / 12.0f : -1 / 6.0f;
    miniature_fade = SDL_clamp(miniature_fade, 0.0f, 1.0f);
}

/* ---- Colours ---------------------------------------------------------------- */

static void grade(float c[3], int look, float lift, bool miniature) {
    const float luma = .299f * c[0] + .587f * c[1] + .114f * c[2];
    float saturation = miniature ? 1.2f : 1;
    switch (look) {
    case COLOURS_VIVID: saturation *= 1.4f; break;
    case COLOURS_WARM: saturation *= 1.05f; break;
    case COLOURS_MUTED: saturation *= .6f; break;
    case COLOURS_GREY: case COLOURS_GREEN: saturation = 0; break;
    default: break;
    }
    static const float warm[3] = {1.05f, .98f, .8f};
    static const float dark_green[3] = {.06f, .17f, .10f}, light_green[3] = {.70f, .80f, .30f};
    for (int i = 0; i < 3; i++) {
        c[i] = luma + (c[i] - luma) * saturation;
        if (look == COLOURS_WARM)
            c[i] *= warm[i];
        else if (look == COLOURS_MUTED)
            c[i] = .05f + c[i] * .92f;
        else if (look == COLOURS_GREEN)
            c[i] = dark_green[i] + (light_green[i] - dark_green[i]) * luma;
        c[i] = SDL_clamp(c[i], 0.0f, 1.0f);
    }
    /* Brighten all three alike, so light colours keep their hue */
    const float top = SDL_max(c[0], SDL_max(c[1], c[2]));
    if (lift > 0 && top > 0) {
        const float gain = (1 - SDL_powf(1 - top, 1 + lift)) / top;
        for (int i = 0; i < 3; i++)
            c[i] *= gain;
    }
}

static uint8_t to_byte(float v) {
    return (uint8_t)(SDL_clamp(v, 0.0f, 1.0f) * 255 + .5f);
}

const uint32_t *effects_colours(const uint32_t *base) {
    static uint32_t *table;
    static int made_look = -1, made_screen, made_strength, made_miniature;
    const int look = settings_get(SETTING_EFFECT_COLOURS), screen = settings_get(SETTING_EFFECT_SCREEN);
    const int level = settings_get(SETTING_EFFECT_STRENGTH), miniature = settings_get(SETTING_EFFECT_MINIATURE);
    if (!base || (!look && !screen && !miniature))
        return base;
    if (!table && !(table = malloc(65536 * sizeof(uint32_t))))
        return base;
    if (look != made_look || screen != made_screen || level != made_strength || miniature != made_miniature) {
        const float lift = screens[screen].lift * strength();
        for (int i = 0; i < 65536; i++) {
            float c[3] = {(base[i] >> 16 & 255) / 255.0f, (base[i] >> 8 & 255) / 255.0f, (base[i] & 255) / 255.0f};
            grade(c, look, lift, miniature);
            table[i] = 0xFF000000u | (uint32_t)to_byte(c[0]) << 16 | (uint32_t)to_byte(c[1]) << 8 | to_byte(c[2]);
        }
        made_look = look;
        made_screen = screen;
        made_strength = level;
        made_miniature = miniature;
    }
    return table;
}

/* ---- Curved screen ----------------------------------------------------------
 * Positions run from -1 to 1 across the picture. bend() is where a point of
 * the window looks into the picture; unbend() is the way back. */

static void bend(float *x, float *y) {
    const float px = *x, py = *y;
    *x = px * (1 + CURVE_X * py * py);
    *y = py * (1 + CURVE_Y * px * px);
}

static void unbend(float *x, float *y) {
    const float sx = *x, sy = *y;
    for (int i = 0; i < 6; i++) {
        const float px = *x, py = *y;
        *x = sx / (1 + CURVE_X * py * py);
        *y = sy / (1 + CURVE_Y * px * px);
    }
}

bool effects_unbend(float *x, float *y) {
    if (!curved())
        return true;
    float px = *x * 2 - 1, py = *y * 2 - 1;
    bend(&px, &py);
    *x = (px + 1) / 2;
    *y = (py + 1) / 2;
    return *x >= 0 && *x < 1 && *y >= 0 && *y < 1;
}

/* Draw a texture over the picture's place, bent if the screen is curved. The
 * sample point moves by (dx, dy) game pixels. `light` dims its colours. With
 * `edges`, only the top and bottom show. */
static void draw_layer(SDL_Renderer *r, SDL_Texture *texture, const SDL_Rect *dst, float dx, float dy,
                       uint8_t light, uint8_t alpha, bool edges) {
    static SDL_Vertex points[(GRID_X + 1) * (GRID_Y + 1)];
    static int indices[GRID_X * GRID_Y * 6];
    const bool bent = curved();
    SDL_Vertex *v = points;
    for (int j = 0; j <= GRID_Y; j++) {
        for (int i = 0; i <= GRID_X; i++, v++) {
            const float u = (float)i / GRID_X, w = (float)j / GRID_Y;
            float x = u * 2 - 1, y = w * 2 - 1, show = 1;
            if (edges) {
                const float t = SDL_clamp((SDL_fabsf(y) - .35f) / .55f, 0.0f, 1.0f);
                show = t * t * (3 - 2 * t);
            }
            if (bent)
                unbend(&x, &y);
            v->position.x = dst->x + (x + 1) / 2 * dst->w;
            v->position.y = dst->y + (y + 1) / 2 * dst->h;
            v->tex_coord.x = SDL_clamp(u + dx / EB_VIEWPORT_WIDTH, 0.0f, 1.0f);
            v->tex_coord.y = SDL_clamp(w + dy / EB_VIEWPORT_HEIGHT, 0.0f, 1.0f);
            v->color = (SDL_Color){light, light, light, (uint8_t)(alpha * show + .5f)};
        }
    }
    if (!indices[1]) {
        int *n = indices;
        for (int j = 0; j < GRID_Y; j++)
            for (int i = 0; i < GRID_X; i++) {
                const int a = j * (GRID_X + 1) + i, b = a + GRID_X + 1;
                const int cell[6] = {a, a + 1, b, a + 1, b + 1, b};
                memcpy(n, cell, sizeof(cell));
                n += 6;
            }
    }
    SDL_RenderGeometry(r, texture, points, SDL_arraysize(points), indices, SDL_arraysize(indices));
}

/* ---- Blurred copy, half size: the glow and the miniature look --------------- */

typedef struct {
    SDL_Texture *texture;
    int w, h;
} Blur;
static Blur glow_blur, miniature_blur;
static uint8_t blur_pixels[EB_VIEWPORT_MAX_WIDTH / 2 * (EB_VIEWPORT_MAX_HEIGHT / 2) * 4];

static void blur_line(const uint8_t *src, uint8_t *dst, int count, int stride) {
    static const int weights[7] = {1, 6, 15, 20, 15, 6, 1};
    for (int i = 0; i < count; i++)
        for (int c = 0; c < 3; c++) {
            int sum = 32;
            for (int k = -3; k <= 3; k++)
                sum += weights[k + 3] * src[SDL_clamp(i + k, 0, count - 1) * stride + c];
            dst[i * stride + c] = (uint8_t)(sum >> 6);
        }
}

static bool make_blur(SDL_Renderer *r, Blur *b, const EffectsPicture *p, int passes, bool highlights) {
    static uint8_t other[sizeof(blur_pixels)];
    const int w = EB_VIEWPORT_WIDTH / 2, h = EB_VIEWPORT_HEIGHT / 2;
    if (b->texture && (b->w != w || b->h != h)) {
        SDL_DestroyTexture(b->texture);
        b->texture = NULL;
    }
    if (!b->texture) {
        b->texture = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!b->texture)
            return false;
        SDL_SetTextureScaleMode(b->texture, SDL_ScaleModeLinear);
        b->w = w;
        b->h = h;
    }
    for (int y = 0; y < h; y++) {
        const pixel_t *row = &p->frame[y * 2 * EB_VIEWPORT_WIDTH];
        for (int x = 0; x < w; x++) {
            const uint32_t four[4] = {p->colours[row[x * 2]], p->colours[row[x * 2 + 1]],
                                      p->colours[row[x * 2 + EB_VIEWPORT_WIDTH]],
                                      p->colours[row[x * 2 + EB_VIEWPORT_WIDTH + 1]]};
            for (int c = 0; c < 3; c++) {
                const int bit = 16 - 8 * c;
                float v = ((four[0] >> bit & 255) + (four[1] >> bit & 255) + (four[2] >> bit & 255) +
                           (four[3] >> bit & 255)) / 4.0f;
                v += (p->veil_colour[c] - v) * p->veil;
                if (highlights)
                    v = v * v / 255;
                blur_pixels[(y * w + x) * 4 + c] = (uint8_t)(v + .5f);
            }
        }
    }
    for (int i = 0; i < passes; i++) {
        for (int y = 0; y < h; y++)
            blur_line(&blur_pixels[y * w * 4], &other[y * w * 4], w, 4);
        for (int x = 0; x < w; x++)
            blur_line(&other[x * 4], &blur_pixels[x * 4], h, w * 4);
    }
    void *pixels;
    int pitch;
    if (SDL_LockTexture(b->texture, NULL, &pixels, &pitch) != 0)
        return false;
    for (int y = 0; y < h; y++) {
        uint32_t *out = (uint32_t *)((uint8_t *)pixels + (size_t)y * pitch);
        const uint8_t *in = &blur_pixels[y * w * 4];
        for (int x = 0; x < w; x++, in += 4)
            out[x] = 0xFF000000u | (uint32_t)in[0] << 16 | (uint32_t)in[1] << 8 | in[2];
    }
    SDL_UnlockTexture(b->texture);
    return true;
}

/* ---- Overlays ----------------------------------------------------------------
 * The lines and stripes, and the dark corners and rounded edge, never change
 * from frame to frame. Each is worked out once for every window pixel and
 * multiplied over the picture. The glow goes between the two: it fills the gaps
 * between the lines, as it does on a real tube. The lines follow a cosine, which stays even at a scale that is
 * not a whole number, where sharp lines would beat into wide bands. */
enum { OVERLAY_LINES, OVERLAY_EDGE, OVERLAY_COUNT };
static SDL_Texture *overlays[OVERLAY_COUNT];

#define PHASES 256

/* Darkness across one game pixel, 0 in its middle and 1 between two */
static void fill_wave(float wave[PHASES], float scale) {
    /* Too small to show lines: fade them out before they turn into patterns */
    const float shown = SDL_clamp(scale - 2, 0.0f, 1.0f);
    for (int i = 0; i < PHASES; i++) {
        float v = .5f + .5f * SDL_cosf(2 * (float)M_PI * (i + .5f) / PHASES);
        if (scale >= 4)
            v *= v; /* thinner lines, once there are pixels for them */
        wave[i] = v * shown;
    }
}

static SDL_Texture *get_overlay(SDL_Renderer *r, int kind, int w, int h) {
    typedef struct {
        /* strength is read by the memcmp below */
        /* cppcheck-suppress unusedStructMember */
        int w, h, vw, vh, screen, strength, curve;
    } Key;
    static Key all_made[OVERLAY_COUNT];
    Key *made = &all_made[kind];
    SDL_Texture *overlay = overlays[kind];
    const Key key = {w, h, EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT, settings_get(SETTING_EFFECT_SCREEN),
                     settings_get(SETTING_EFFECT_STRENGTH), curved()};
    if (overlay && memcmp(&key, made, sizeof(key)) == 0)
        return overlay;
    if (overlay)
        SDL_DestroyTexture(overlay);
    overlay = overlays[kind] = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    void *pixels;
    int pitch;
    if (!overlay || SDL_LockTexture(overlay, NULL, &pixels, &pitch) != 0) {
        if (overlay)
            SDL_DestroyTexture(overlay);
        return overlays[kind] = NULL;
    }
    const Screen *screen = &screens[key.screen];
    const float level = strength();
    const float lines = SDL_min(.9f, screen->lines * level), columns = SDL_min(.9f, screen->columns * level);
    const float mask = SDL_min(.6f, screen->mask * level);
    const float corners = SDL_max(screen->corners * level, key.curve ? .12f : 0);
    float rows_wave[PHASES], columns_wave[PHASES];
    fill_wave(rows_wave, (float)h / key.vh);
    fill_wave(columns_wave, (float)w / key.vw);
    const int stripe = SDL_max(1, (h + 540) / 1080);
    const float radius = h * .03f;
    for (int y = 0; y < h; y++) {
        uint32_t *out = (uint32_t *)((uint8_t *)pixels + (size_t)y * pitch);
        const float py = (y + .5f) / h * 2 - 1;
        for (int x = 0; x < w; x++) {
            float sx = (x + .5f) / w * 2 - 1, sy = py;
            float light = 1;
            if (key.curve)
                bend(&sx, &sy);
            if (kind == OVERLAY_EDGE) {
                /* Distance outside a rectangle with round corners, in window pixels */
                const float ex = SDL_max((SDL_fabsf(sx) - 1) * w / 2 + radius, 0.0f);
                const float ey = SDL_max((SDL_fabsf(sy) - 1) * h / 2 + radius, 0.0f);
                light = key.curve ? SDL_clamp(radius - SDL_sqrtf(ex * ex + ey * ey), 0.0f, 1.0f) : 1;
                light *= (1 - corners * sx * sx * sx * sx) * (1 - corners * sy * sy * sy * sy);
                out[x] = 0xFF000000u | (uint32_t)(SDL_max(light, 0.0f) * 255 + .5f) * 0x010101u;
                continue;
            }
            light *= 1 - lines * rows_wave[(int)((sy + 1) / 2 * key.vh * PHASES) & (PHASES - 1)];
            light *= 1 - columns * columns_wave[(int)((sx + 1) / 2 * key.vw * PHASES) & (PHASES - 1)];
            const int lit = x / stripe % 3;
            const uint32_t on = (uint32_t)(light * 255 + .5f), off = (uint32_t)(light * (1 - mask) * 255 + .5f);
            out[x] = 0xFF000000u | (lit == 0 ? on : off) << 16 | (lit == 1 ? on : off) << 8 | (lit == 2 ? on : off);
        }
    }
    SDL_UnlockTexture(overlay);
    SDL_SetTextureBlendMode(overlay, SDL_BLENDMODE_MOD);
    *made = key;
    return overlay;
}

void effects_draw(SDL_Renderer *r, const EffectsPicture *p) {
    const Screen *screen = &screens[settings_get(SETTING_EFFECT_SCREEN)];
    const float level = strength();
    SDL_SetTextureBlendMode(p->picture, SDL_BLENDMODE_NONE);
    draw_layer(r, p->picture, &p->dst, 0, 0, 255, 255, false);
    if (screen->soft > 0) {
        /* Two shifted copies: a half, a quarter and a quarter */
        const float soft = screen->soft * level;
        SDL_SetTextureBlendMode(p->picture, SDL_BLENDMODE_BLEND);
        draw_layer(r, p->picture, &p->dst, -soft, 0, 255, 85, false);
        draw_layer(r, p->picture, &p->dst, soft, 0, 255, 64, false);
        SDL_SetTextureBlendMode(p->picture, SDL_BLENDMODE_NONE);
    }
    if (settings_get(SETTING_EFFECT_MINIATURE) && miniature_fade > 0 && make_blur(r, &miniature_blur, p, 1, false)) {
        SDL_SetTextureBlendMode(miniature_blur.texture, SDL_BLENDMODE_BLEND);
        draw_layer(r, miniature_blur.texture, &p->dst, p->shift_x, p->shift_y, 255,
                   (uint8_t)(miniature_fade * 255), true);
    }
    if (screen->lines > 0 && get_overlay(r, OVERLAY_LINES, p->dst.w, p->dst.h))
        SDL_RenderCopy(r, overlays[OVERLAY_LINES], NULL, &p->dst);
    if (screen->glow > 0 && make_blur(r, &glow_blur, p, 2, true)) {
        const float glow = SDL_min(1.0f, screen->glow * level);
        /* Adds light without washing out what is already bright. Not every
         * renderer has it. */
        const SDL_BlendMode screen_mode = SDL_ComposeCustomBlendMode(
            SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR, SDL_BLENDOPERATION_ADD,
            SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
        if (SDL_SetTextureBlendMode(glow_blur.texture, screen_mode) != 0)
            SDL_SetTextureBlendMode(glow_blur.texture, SDL_BLENDMODE_ADD);
        draw_layer(r, glow_blur.texture, &p->dst, p->shift_x, p->shift_y, (uint8_t)(glow * 255), 255, false);
    }
    if ((screen->corners > 0 || curved()) && get_overlay(r, OVERLAY_EDGE, p->dst.w, p->dst.h))
        SDL_RenderCopy(r, overlays[OVERLAY_EDGE], NULL, &p->dst);
}

void effects_shutdown(void) {
    for (int i = 0; i < OVERLAY_COUNT; i++) {
        if (overlays[i]) SDL_DestroyTexture(overlays[i]);
        overlays[i] = NULL;
    }
    if (glow_blur.texture) SDL_DestroyTexture(glow_blur.texture);
    if (miniature_blur.texture) SDL_DestroyTexture(miniature_blur.texture);
    glow_blur = miniature_blur = (Blur){0};
}
