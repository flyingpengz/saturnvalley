#ifndef SDL2_SETUP_H
#define SDL2_SETUP_H

/* First-launch setup screen for Linux and macOS: asks for the player's ROM and
 * shows progress while the game data is built. Windows has its own
 * (win_setup.inl), and Android sets up in Java. */

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SETUP_UNAVAILABLE, /* no window could be opened: try without the screen */
    SETUP_CLOSED,      /* the player left without building the data */
    SETUP_DONE,
} SetupResult;

typedef struct {
    /* Build the game data from this ROM. Runs on a worker thread. */
    bool (*build)(const void *arg, const char *rom);
    const void *arg;
    const char *rom; /* start with this ROM at once, or NULL to ask */
    bool optional;   /* the game can start without it */
    bool repair;     /* existing data is missing pieces or out of date */
} SetupRequest;

SetupResult setup_screen(const SetupRequest *request);

#ifdef __APPLE__
/* The system's file dialog (sdl2_setup_mac.m). False if cancelled. */
bool setup_choose_rom(char *path, size_t capacity);
/* The same for a save. For an export, path starts as the suggested name. */
bool setup_choose_import(char *path, size_t capacity);
bool setup_choose_export(char *path, size_t capacity);
#endif

#ifdef __cplusplus
}
#endif

#endif
