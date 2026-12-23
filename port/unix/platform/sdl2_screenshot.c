#include "sdl2_screenshot.h"
#include "sdl2_backups.h"
#include "sdl2_png.h"
#include "sdl2_profile.h"
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#define make_folder(path) _mkdir(path)
#else
#define make_folder(path) mkdir(path, 0777)
#endif

typedef struct {
    char path[1200];
    int w, h;
    uint32_t pixels[];
} Shot;

static bool wanted;
static SDL_Thread *writer;
static SDL_atomic_t result;

void screenshot_request(void) {
    wanted = true;
}

int screenshot_result(void) {
    return SDL_AtomicSet(&result, 0);
}

void screenshot_finish(void) {
    SDL_WaitThread(writer, NULL);
    writer = NULL;
}

/* Packing a big picture takes longer than a frame, so it gets a thread. */
static int write_shot(void *data) {
    Shot *shot = data;
    bool ok = png_write(shot->path, shot->pixels, shot->w, shot->h);
    if (!ok)
        SDL_Log("Could not write %s", shot->path);
    SDL_AtomicSet(&result, ok ? 1 : -1);
    SDL_free(shot);
    return 0;
}

static bool screenshot_folder(char *out, size_t size) {
    int n = snprintf(out, size, "%sscreenshots", profile.dir);
    return n > 0 && (size_t)n < size && (make_folder(out) == 0 || errno == EEXIST);
}

/* The date and time, with a number after it for more than one a second */
static bool name_shot(char *out, size_t size) {
    char folder[1100], when[32];
    time_t now = time(NULL);
    const struct tm *local = localtime(&now);
    if (!screenshot_folder(folder, sizeof(folder)) || !local ||
        !strftime(when, sizeof(when), "%Y-%m-%d-%H%M%S", local))
        return false;
    for (int i = 1; i < 100; i++) {
        char again[8] = "";
        struct stat info;
        if (i > 1)
            snprintf(again, sizeof(again), "-%d", i);
        int n = snprintf(out, size, "%s/SaturnValley-%s%s.png", folder, when, again);
        if (n < 0 || (size_t)n >= size)
            return false;
        if (stat(out, &info) != 0)
            return true;
    }
    return false;
}

void screenshot_capture(SDL_Renderer *renderer, const SDL_Rect *area) {
    if (!wanted)
        return;
    wanted = false;
    screenshot_finish(); /* the one before, so its name is taken */
    int w = 0, h = 0;
    SDL_Rect whole, r;
    SDL_GetRendererOutputSize(renderer, &w, &h);
    whole = (SDL_Rect){0, 0, w, h};
    Shot *shot = NULL;
    if (SDL_IntersectRect(area, &whole, &r)) /* whole-number scaling can overflow a small window */
        shot = SDL_malloc(sizeof(Shot) + (size_t)r.w * (size_t)r.h * sizeof(uint32_t));
    if (shot) {
        shot->w = r.w;
        shot->h = r.h;
        if (name_shot(shot->path, sizeof(shot->path)) &&
            SDL_RenderReadPixels(renderer, &r, SDL_PIXELFORMAT_ARGB8888, shot->pixels, r.w * 4) == 0) {
            writer = SDL_CreateThread(write_shot, "screenshot", shot);
            if (!writer)
                write_shot(shot);
            return;
        }
        SDL_free(shot);
    }
    SDL_AtomicSet(&result, -1);
}

void screenshot_open_folder(void) {
    char folder[1100];
    if (screenshot_folder(folder, sizeof(folder)))
        open_folder(folder);
}
