/* RetroAchievements (sdl2_achievements.h). */

#include "sdl2_achievements.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "game/cheats.h"
#include "game/difficulty.h"
#include "game/overworld.h"
#include "game_main.h"
#include "rc_client.h"
#include "sdl2_achievements_memory.h"
#include "sdl2_achievements_net.h"
#include "sdl2_mods.h"
#include "sdl2_png.h"
#include "sdl2_profile.h"
#include "sdl2_version.h"

#define TOKEN_FILE "achievements.ini"
#define SIGN_UP_PAGE "https://retroachievements.org/createaccount.php"

enum { POPUPS = 8, RETRY_MS = 60 * 1000, BADGE_MAX = 256, QUIT_WAIT_MS = 3000 };

/* The ROM every EarthBound pack is made from (setup checks it), and the name
 * RetroAchievements has for the same file */
static const uint8_t rom_sha1[20] = {0xd6, 0x7a, 0x8e, 0xf3, 0x6e, 0xf6, 0x16, 0xbc, 0x39, 0x30,
                                     0x6a, 0xa1, 0xb4, 0x86, 0xe1, 0xbd, 0x30, 0x47, 0x81, 0x5a};
static const char rom_hash[] = "a864b2e5c141d2dec1c4cbed75a42a85";

static rc_client_t *client;
static AchievementsState state;
static char user_name[64], user_token[128], last_error[128];
static char user_agent[160];
static bool cheated;      /* until the game starts again */
static bool out_of_step;  /* the game jumped: a loaded state or a rewind */
static Uint32 retry_at;
static Achievement *list;
static int list_size;

typedef struct {
    AchievementPopup popup;
    bool waiting; /* for its badge */
    unsigned id;
} QueuedPopup;
static QueuedPopup popups[POPUPS];
static int popup_count;
static unsigned popup_ids;

/* The menu's font has the letters of the keyboard only */
static void plain_text(char *out, size_t size, const char *text) {
    static const struct {
        const char *from, *to;
    } known[] = {{"\xE2\x80\x99", "'"}, {"\xE2\x80\x98", "'"}, {"\xE2\x80\x9C", "\""}, {"\xE2\x80\x9D", "\""},
                 {"\xE2\x80\x93", "-"}, {"\xE2\x80\x94", "-"}, {"\xE2\x80\xA6", "..."}, {"\xC3\xA9", "e"},
                 {"\xCE\xB1", "alpha"}, {"\xCE\xB2", "beta"}, {"\xCE\xB3", "gamma"}, {"\xCE\xA9", "omega"},
                 {"\xCE\xA3", "sigma"}};
    size_t n = 0;
    for (const char *p = text ? text : ""; *p && n + 1 < size;) {
        const unsigned char c = (unsigned char)*p;
        if (c < 0x80) {
            out[n++] = c >= ' ' && c <= '~' ? (char)c : ' ';
            p++;
            continue;
        }
        const char *to = "?";
        size_t used = 1;
        for (size_t i = 0; i < SDL_arraysize(known); i++) {
            if (strncmp(p, known[i].from, strlen(known[i].from)) == 0) {
                to = known[i].to;
                used = strlen(known[i].from);
            }
        }
        if (used == 1)
            while (((unsigned char)p[used] & 0xC0) == 0x80)
                used++;
        while (*to && n + 1 < size)
            out[n++] = *to++;
        p += used;
    }
    out[n] = '\0';
}

/* ---- What to show over the game ---- */

/* cppcheck-suppress constParameterCallback */
static void badge_done(const NetReply *reply, void *user) {
    const unsigned id = (unsigned)(uintptr_t)user;
    for (int i = 0; i < popup_count; i++) {
        QueuedPopup *q = &popups[i];
        if (q->id != id)
            continue;
        q->waiting = false;
        if (reply->status != 200 || !reply->size)
            return;
        AchievementPopup *p = &q->popup;
        p->badge = png_decode((const uint8_t *)reply->body, reply->size, BADGE_MAX, &p->badge_w, &p->badge_h);
        for (int n = 0; p->badge && n < p->badge_w * p->badge_h; n++)
            p->badge[n] |= 0xFF000000u; /* badges have no clear color */
        return;
    }
}

static void popup_add(const char *heading, const char *title, const char *badge_url) {
    if (popup_count == POPUPS)
        return;
    QueuedPopup *q = &popups[popup_count++];
    SDL_memset(q, 0, sizeof(*q));
    plain_text(q->popup.heading, sizeof(q->popup.heading), heading);
    plain_text(q->popup.title, sizeof(q->popup.title), title);
    q->id = ++popup_ids;
    q->waiting = badge_url && *badge_url &&
                 net_request(badge_url, NULL, user_agent, badge_done, (void *)(uintptr_t)q->id);
}

bool achievements_popup(AchievementPopup *out) {
    if (!popup_count || popups[0].waiting)
        return false;
    *out = popups[0].popup;
    popup_count--;
    SDL_memmove(popups, popups + 1, sizeof(popups[0]) * (size_t)popup_count);
    return true;
}

/* ---- The name and token ---- */

static void token_load(void) {
    char text[256] = "";
    SDL_RWops *file = profile_shared_file(TOKEN_FILE, "rb");
    if (!file)
        return;
    SDL_RWread(file, text, 1, sizeof(text) - 1);
    SDL_RWclose(file);
    if (sscanf(text, "user=%63s token=%127s", user_name, user_token) != 2)
        user_name[0] = user_token[0] = '\0';
}

static void token_save(void) {
    char text[256], path[1100];
    const int n = snprintf(text, sizeof(text), "user=%s\ntoken=%s\n", user_name, user_token);
    if (!profile_shared_path(TOKEN_FILE, path, sizeof(path)))
        return;
#ifdef _WIN32
    SDL_RWops *file = SDL_RWFromFile(path, "wb");
    if (!file)
        return;
    SDL_RWwrite(file, text, 1, (size_t)n);
    SDL_RWclose(file);
#else
    /* The token signs in as the player: nobody else may read it */
    const int file = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (file < 0)
        return;
    if (fchmod(file, 0600) != 0 || write(file, text, (size_t)n) != n)
        SDL_Log("Could not write %s", path);
    close(file);
#endif
}

static void token_forget(void) {
    char path[1100];
    user_name[0] = user_token[0] = '\0';
    if (profile_shared_path(TOKEN_FILE, path, sizeof(path)))
        remove(path);
}

/* ---- rcheevos ---- */

static uint32_t RC_CCONV read_memory(uint32_t address, uint8_t *buffer, uint32_t size, rc_client_t *rc) {
    (void)rc;
    return achievements_memory_read(address, buffer, size);
}

typedef struct {
    rc_client_server_callback_t callback;
    void *data;
} ServerCall;

static void server_done(const NetReply *reply, void *user) {
    ServerCall *call = user;
    rc_api_server_response_t response = {0};
    response.body = reply->body ? reply->body : "";
    response.body_length = reply->size;
    response.http_status_code = reply->status ? reply->status : RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
    if (client)
        call->callback(&response, call->data);
    SDL_free(call);
}

static void RC_CCONV server_call(const rc_api_request_t *request, rc_client_server_callback_t callback,
                                 void *data, rc_client_t *rc) {
    (void)rc;
    ServerCall *call = SDL_malloc(sizeof(*call));
    if (call) {
        call->callback = callback;
        call->data = data;
        if (net_request(request->url, request->post_data, user_agent, server_done, call))
            return;
        SDL_free(call);
    }
    rc_api_server_response_t response = {0};
    response.body = "";
    response.http_status_code = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
    callback(&response, data);
}

/* cppcheck-suppress constParameterCallback */
static void RC_CCONV on_event(const rc_client_event_t *event, rc_client_t *rc) {
    char text[96];
    switch (event->type) {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
        snprintf(text, sizeof(text), "Achievement unlocked (%u)", (unsigned)event->achievement->points);
        popup_add(text, event->achievement->title, event->achievement->badge_url);
        break;
    case RC_CLIENT_EVENT_GAME_COMPLETED: {
        const rc_client_game_t *game = rc_client_get_game_info(rc);
        popup_add("Every achievement unlocked!", game ? game->title : "EarthBound", game ? game->badge_url : NULL);
        break;
    }
    case RC_CLIENT_EVENT_SERVER_ERROR:
        SDL_Log("RetroAchievements: %s: %s", event->server_error->api, event->server_error->error_message);
        popup_add("RetroAchievements said no", event->server_error->error_message, NULL);
        break;
    case RC_CLIENT_EVENT_DISCONNECTED:
        popup_add("No connection", "Keep the game open to send your unlock", NULL);
        break;
    case RC_CLIENT_EVENT_RECONNECTED:
        popup_add("Connected again", "Your unlocks were sent", NULL);
        break;
    default:
        break;
    }
}

static void RC_CCONV log_line(const char *message, const rc_client_t *rc) {
    (void)rc;
    SDL_Log("RetroAchievements: %s", message);
}

static void offline(void) {
    state = ACHIEVEMENTS_OFFLINE;
    retry_at = SDL_GetTicks() + RETRY_MS;
}

/* Whether trying again later can help */
static bool is_connection_error(int result) {
    return result == RC_NO_RESPONSE || result == RC_INVALID_JSON || result == RC_API_FAILURE;
}

/* cppcheck-suppress constParameterCallback */
static void RC_CCONV game_loaded(int result, const char *message, rc_client_t *rc, void *data) {
    (void)data;
    if (result == RC_ABORTED || state != ACHIEVEMENTS_LOADING)
        return; /* the player signed out meanwhile */
    if (result != RC_OK) {
        plain_text(last_error, sizeof(last_error), message ? message : "Could not load the achievements.");
        SDL_Log("RetroAchievements: %s", last_error);
        offline();
        return;
    }
    state = ACHIEVEMENTS_READY;
    last_error[0] = '\0';
    out_of_step = true; /* what is already true was not done now */
    rc_client_user_game_summary_t summary;
    rc_client_get_user_game_summary(rc, &summary);
    SDL_Log("RetroAchievements: %u of %u unlocked, %u not possible here", (unsigned)summary.num_unlocked_achievements,
            (unsigned)summary.num_core_achievements, (unsigned)summary.num_unsupported_achievements);
    char text[64];
    snprintf(text, sizeof(text), "%u of %u achievements", (unsigned)summary.num_unlocked_achievements,
             (unsigned)summary.num_core_achievements);
    popup_add(user_name, text, NULL);
}

/* cppcheck-suppress constParameterCallback */
static void RC_CCONV signed_in(int result, const char *message, rc_client_t *rc, void *data) {
    const bool with_password = data != NULL;
    if (result != RC_OK) {
        if (!with_password && is_connection_error(result)) {
            offline();
            return;
        }
        state = ACHIEVEMENTS_SIGNED_OUT;
        plain_text(last_error, sizeof(last_error), message && *message ? message : "Could not sign in.");
        if (with_password)
            user_name[0] = '\0';
        else
            token_forget(); /* no longer good */
        return;
    }
    const rc_client_user_t *user = rc_client_get_user_info(rc);
    SDL_strlcpy(user_name, user->username, sizeof(user_name));
    SDL_strlcpy(user_token, user->token, sizeof(user_token));
    token_save();
    last_error[0] = '\0';
    state = ACHIEVEMENTS_LOADING;
    rc_client_begin_load_game(rc, rom_hash, game_loaded, NULL);
}

static void sign_in_again(void) {
    if (rc_client_get_user_info(client)) {
        state = ACHIEVEMENTS_LOADING;
        rc_client_begin_load_game(client, rom_hash, game_loaded, NULL);
        return;
    }
    state = ACHIEVEMENTS_SIGNING_IN;
    rc_client_begin_login_with_token(client, user_name, user_token, signed_in, NULL);
}

/* ---- The rest of the port ---- */

static bool pack_is_original(const char *pack) {
    uint8_t header[44];
    SDL_RWops *file = pack ? SDL_RWFromFile(pack, "rb") : NULL;
    if (!file)
        return false;
    const bool whole = SDL_RWread(file, header, 1, sizeof(header)) == sizeof(header);
    SDL_RWclose(file);
    return whole && SDL_memcmp(header + 24, rom_sha1, sizeof(rom_sha1)) == 0;
}

void achievements_init(const char *pack, bool original) {
    if (!original || !pack_is_original(pack))
        return;
#ifdef SV_ISOLATED_TEST
    const char *host = SDL_getenv("SATURNVALLEY_RA_HOST"); /* tests never use the real one */
    if (!host)
        return;
#endif
    client = rc_client_create(read_memory, server_call);
    if (!client)
        return;
    rc_client_set_hardcore_enabled(client, 0); /* a port's unlocks are always casual ones */
#ifdef SV_ISOLATED_TEST
    rc_client_set_host(client, host);
#endif
#if defined(_WIN32)
    const char *system = "Windows";
#elif defined(__APPLE__)
    const char *system = "macOS";
#elif defined(__ANDROID__)
    const char *system = "Android";
#else
    const char *system = "Linux";
#endif
    char clause[64] = "";
    rc_client_get_user_agent_clause(client, clause, sizeof(clause));
    snprintf(user_agent, sizeof(user_agent), "SaturnValley/%s (%s) %s", SV_VERSION, system, clause);
    rc_client_set_event_handler(client, on_event);
    rc_client_enable_logging(client, RC_CLIENT_LOG_LEVEL_WARN, log_line);
    token_load();
    if (user_name[0])
        sign_in_again();
}

void achievements_shutdown(void) {
    if (!client)
        return;
    /* An unlock from the last seconds still has to get there */
    const Uint32 until = SDL_GetTicks() + QUIT_WAIT_MS;
    while (state == ACHIEVEMENTS_READY && net_pending() && !SDL_TICKS_PASSED(SDL_GetTicks(), until)) {
        net_poll();
        SDL_Delay(10);
    }
    rc_client_destroy(client);
    client = NULL;
}

static bool mods_applied(void) {
    for (int i = 0; i < mods_count(); i++)
        if (mods_get(i)->applied)
            return true;
    return false;
}

const char *achievements_paused(void) {
    static int modded = -1;
    if (modded < 0)
        modded = mods_applied();
    if (modded)
        return "Paused while mods are on.";
    if (cheated)
        return "Paused: a cheat was used. Turn cheats off and start the game again.";
    if (new_game_plus())
        return "Paused in New Game Plus.";
    return NULL;
}

void achievements_idle(void) {
    if (!client)
        return;
    net_poll();
    if (state == ACHIEVEMENTS_OFFLINE && SDL_TICKS_PASSED(SDL_GetTicks(), retry_at))
        sign_in_again();
    if (state == ACHIEVEMENTS_READY)
        rc_client_idle(client);
}

void achievements_frame(void) {
    if (!client)
        return;
    static uint32_t captures;
    const uint32_t captured = host_capture_finished();
    if (captured != captures && host_capture_last_was_load())
        out_of_step = true;
    captures = captured;
    cheated |= cheat_used || cheat_infinite_hp || cheat_infinite_pp || cheat_walk_walls || cheat_no_enemies ||
               cheat_exp_multiplier != 1 || cheat_win_on_touch || cheat_always_drop || ow.debug_flag;
    if (host_rewinding() || state != ACHIEVEMENTS_READY || achievements_paused()) {
        out_of_step |= host_rewinding();
        achievements_idle();
        return;
    }
    net_poll();
    if (out_of_step) {
        /* Start counting afresh, so the jump itself unlocks nothing */
        rc_client_reset(client);
        out_of_step = false;
    }
    rc_client_do_frame(client);
}

bool achievements_supported(void) {
    return client != NULL;
}

AchievementsState achievements_state(void) {
    return state;
}

const char *achievements_user(void) {
    return user_name;
}

const char *achievements_error(void) {
    return last_error;
}

void achievements_sign_in(const char *user, const char *password) {
    if (!client || state != ACHIEVEMENTS_SIGNED_OUT)
        return;
    SDL_strlcpy(user_name, user, sizeof(user_name));
    last_error[0] = '\0';
    state = ACHIEVEMENTS_SIGNING_IN;
    rc_client_begin_login_with_password(client, user, password, signed_in, client);
}

void achievements_sign_out(void) {
    if (!client)
        return;
    rc_client_logout(client);
    token_forget();
    last_error[0] = '\0';
    list_size = 0;
    state = ACHIEVEMENTS_SIGNED_OUT;
}

void achievements_open_sign_up(void) {
    if (SDL_OpenURL(SIGN_UP_PAGE) != 0)
        SDL_Log("Could not open %s: %s", SIGN_UP_PAGE, SDL_GetError());
}

static int by_unlocked(const void *a, const void *b) {
    const Achievement *x = a, *y = b;
    if (x->unlocked != y->unlocked)
        return x->unlocked - y->unlocked;
    return SDL_strcasecmp(x->title, y->title);
}

int achievements_refresh(const Achievement **out) {
    list_size = 0;
    if (client && state == ACHIEVEMENTS_READY) {
        rc_client_achievement_list_t *all = rc_client_create_achievement_list(
            client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
        int total = 0;
        for (uint32_t b = 0; all && b < all->num_buckets; b++)
            total += (int)all->buckets[b].num_achievements;
        Achievement *room = total ? SDL_realloc(list, sizeof(*list) * (size_t)total) : NULL;
        if (room)
            list = room;
        for (uint32_t b = 0; room && b < all->num_buckets; b++) {
            for (uint32_t i = 0; i < all->buckets[b].num_achievements; i++) {
                const rc_client_achievement_t *from = all->buckets[b].achievements[i];
                Achievement *to = &list[list_size++];
                plain_text(to->title, sizeof(to->title), from->title);
                plain_text(to->about, sizeof(to->about), from->description);
                plain_text(to->progress, sizeof(to->progress), from->measured_progress);
                to->points = (int)from->points;
                to->unlocked = from->unlocked != 0;
                to->supported = from->state != RC_CLIENT_ACHIEVEMENT_STATE_DISABLED || to->unlocked;
            }
        }
        if (all)
            rc_client_destroy_achievement_list(all);
        if (list_size)
            SDL_qsort(list, (size_t)list_size, sizeof(*list), by_unlocked);
    }
    *out = list;
    return list_size;
}

void achievements_count(int *unlocked, int *total, int *unsupported) {
    rc_client_user_game_summary_t summary = {0};
    if (client)
        rc_client_get_user_game_summary(client, &summary);
    *unlocked = (int)summary.num_unlocked_achievements;
    *total = (int)summary.num_core_achievements;
    *unsupported = (int)summary.num_unsupported_achievements;
}
