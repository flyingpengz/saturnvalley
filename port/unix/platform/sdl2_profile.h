#ifndef SDL2_PROFILE_H
#define SDL2_PROFILE_H

#include <SDL_rwops.h>
#include <stdbool.h>
#include "game/variant.h"

typedef struct {
    GameVariant variant;
    char dir[1024], settings[1024], pack[1024], mods[1024];
    char save[1024], states[1024], snapshots[1024];
} GameProfile;

/* One profile per process. Storage stays valid through atexit handlers. */
extern GameProfile profile;
/* Keep everything the game writes in this folder instead of the user's own
 * (--data DIR). Without it, the folder RecompLauncher gives, or NULL. */
void profile_set_data_dir(const char *dir);
const char *profile_data_dir(void);
bool profile_locate(GameProfile *result, GameVariant variant);
bool profile_init(GameVariant variant);
/* A release, not a build from the source */
bool profile_packaged(void);
/* A file in the folder both games share, and where it is */
bool profile_shared_path(const char *name, char *out, size_t size);
SDL_RWops *profile_shared_file(const char *name, const char *mode);
bool profile_redux_ready(void);
/* The installed Redux pack is the native port, not the preview. */
bool profile_redux_native(void);
typedef enum { START_LEGACY, START_ASK, START_EARTHBOUND, START_REDUX } StartupChoice;
StartupChoice profile_choice(void);
void profile_remember(GameVariant game, bool remember);
bool profile_paths(GameProfile *out, GameVariant variant, const char *pref_dir);

#ifdef EB_RUNTIME_ASSETS
/* Build both games' data without a window and report progress on stdout
 * (--prepare). rom may be NULL when the data is there or can be built again. */
bool platform_assets_prepare(const char *rom);
bool platform_assets_init(const char *pack_override, const char *rom_override, const char *mods_override, bool interactive);
#endif
#endif
