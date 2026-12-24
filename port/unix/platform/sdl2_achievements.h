#ifndef SDL2_ACHIEVEMENTS_H
#define SDL2_ACHIEVEMENTS_H

/* RetroAchievements in original EarthBound (port/unix/platform/sdl2_achievements.c),
 * through their rcheevos library (vendor/rcheevos).
 *
 * Casual mode only, as RetroAchievements asks of ports: hardcore stays off, and
 * the original game's set is used as it is. Nothing is sent anywhere until the
 * player signs in. The password goes to RetroAchievements once and is never
 * kept; achievements.ini holds the name and the token that came back. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ACHIEVEMENTS_SIGNED_OUT,
    ACHIEVEMENTS_SIGNING_IN,
    ACHIEVEMENTS_OFFLINE,  /* signed in before, no answer now: tries again */
    ACHIEVEMENTS_LOADING,
    ACHIEVEMENTS_READY,
} AchievementsState;

typedef struct {
    char title[80], about[256], progress[24];
    int points;
    bool unlocked;
    bool supported; /* false: it needs something the port doesn't keep */
} Achievement;

typedef struct {
    char heading[48], title[80];
    uint32_t *badge; /* 0xFFRRGGBB, or NULL. Free it with SDL_free. */
    int badge_w, badge_h;
} AchievementPopup;

/* Once, before the first frame. `pack`: the game data in use. `original`: this
 * is EarthBound as it was, with no shuffling. */
void achievements_init(const char *pack, bool original);
/* Wait a moment for unlocks still on their way, then stop */
void achievements_shutdown(void);

/* Every frame of the game, and every frame of a menu or pause over it */
void achievements_frame(void);
void achievements_idle(void);

/* This build and game can have achievements */
bool achievements_supported(void);
/* Why they are paused, such as cheats, or NULL */
const char *achievements_paused(void);
AchievementsState achievements_state(void);
const char *achievements_user(void);
/* What went wrong with the last sign-in, or "" */
const char *achievements_error(void);
void achievements_sign_in(const char *user, const char *password);
void achievements_sign_out(void);
void achievements_open_sign_up(void);

/* The list, unlocked ones last. It stays valid until the next refresh. */
int achievements_refresh(const Achievement **list);
void achievements_count(int *unlocked, int *total, int *unsupported);

/* The next thing to show, once. False: nothing. */
bool achievements_popup(AchievementPopup *out);

#ifdef __cplusplus
}
#endif

#endif
