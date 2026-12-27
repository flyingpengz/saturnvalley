#include "sdl2_update.h"
#include "sdl2_profile.h"
#include "sdl2_version.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#endif

#define RELEASE_HOST "api.github.com"
#define RELEASE_PATH "/repos/flyingpengz/saturnvalley/releases/latest"
#define RELEASE_PAGE "https://github.com/flyingpengz/saturnvalley/releases/latest"
#define STATE_FILE "updates.ini"

enum { CHECK_EVERY = 24 * 60 * 60, REPLY_MAX = 256 * 1024 };

static struct {
    bool off;
    long long checked; /* when GitHub last answered */
    char latest[40];
} state;
static bool loaded;
static char reply_version[sizeof(state.latest)]; /* written by the thread before `answered` is set */
static SDL_atomic_t answered;

static bool version_parse(const char *text, int out[3]) {
    int end = 0;
    if (*text == 'v')
        text++;
    for (int i = 0; i < 3; i++)
        out[i] = 0;
    return sscanf(text, "%4d.%4d.%4d%n", &out[0], &out[1], &out[2], &end) == 3 && !text[end] &&
           out[0] >= 0 && out[1] >= 0 && out[2] >= 0;
}

bool update_is_newer(const char *text, const char *than) {
    int a[3], b[3];
    if (!version_parse(text, a) || !version_parse(than, b))
        return false;
    for (int i = 0; i < 3; i++)
        if (a[i] != b[i])
            return a[i] > b[i];
    return false;
}

static void state_load(void) {
    char text[256] = "";
    SDL_RWops *file = profile_shared_file(STATE_FILE, "rb");
    if (!file)
        return;
    SDL_RWread(file, text, 1, sizeof(text) - 1);
    SDL_RWclose(file);
    int on = 1;
    char latest[sizeof(state.latest)] = "";
    if (sscanf(text, "check=%d checked=%lld latest=%39s", &on, &state.checked, latest) >= 1)
        state.off = !on;
    SDL_strlcpy(state.latest, latest, sizeof(state.latest));
}

static void state_save(void) {
    char text[128];
    int n = snprintf(text, sizeof(text), "check=%d\nchecked=%lld\nlatest=%s\n", !state.off, state.checked, state.latest);
    SDL_RWops *file = profile_shared_file(STATE_FILE, "wb");
    if (!file)
        return;
    SDL_RWwrite(file, text, 1, (size_t)n);
    SDL_RWclose(file);
}

/* The body of GitHub's answer, or "" */
static void fetch(char *out, size_t size) {
    size_t len = 0;
#if defined(SV_ISOLATED_TEST)
    /* Tests answer from a file and never use the network. */
    const char *path = SDL_getenv("SATURNVALLEY_UPDATE_REPLY");
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (f) {
        len = fread(out, 1, size - 1, f);
        fclose(f);
    }
#elif defined(_WIN32)
    HINTERNET session = WinHttpOpen(L"SaturnValley", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET host = NULL, request = NULL;
    if (session) {
        WinHttpSetTimeouts(session, 5000, 5000, 5000, 5000);
        host = WinHttpConnect(session, L"" RELEASE_HOST, INTERNET_DEFAULT_HTTPS_PORT, 0);
    }
    if (host)
        request = WinHttpOpenRequest(host, L"GET", L"" RELEASE_PATH, NULL, WINHTTP_NO_REFERER,
                                     WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    DWORD status = 0, bytes = sizeof(status);
    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, NULL) &&
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &bytes, WINHTTP_NO_HEADER_INDEX) &&
        status == 200) {
        DWORD got = 0;
        while (len < size - 1 && WinHttpReadData(request, out + len, (DWORD)(size - 1 - len), &got) && got)
            len += got;
    }
    if (request) WinHttpCloseHandle(request);
    if (host) WinHttpCloseHandle(host);
    if (session) WinHttpCloseHandle(session);
#elif !defined(__ANDROID__)
    /* macOS and nearly every Linux system have curl. Without it there is no
     * check. The command is fixed: nothing from outside goes into it. */
    FILE *f = popen("curl -fsL --proto =https --proto-redir =https --max-time 10 -A SaturnValley https://" RELEASE_HOST
                    RELEASE_PATH " 2>/dev/null", "r");
    if (f) {
        len = fread(out, 1, size - 1, f);
        if (pclose(f) != 0)
            len = 0;
    }
#endif
    out[len] = '\0';
}

/* "tag_name": "v0.7.0" */
static bool find_version(const char *reply, char *out, size_t size) {
    const char *p = strstr(reply, "\"tag_name\"");
    char tag[24];
    int parts[3];
    if (!p || sscanf(p + 10, " : \"%23[v0-9.]\"", tag) != 1 || !version_parse(tag, parts))
        return false;
    snprintf(out, size, "%d.%d.%d", parts[0], parts[1], parts[2]);
    return true;
}

static int check_thread(void *unused) {
    (void)unused;
    char *reply = SDL_malloc(REPLY_MAX);
    if (!reply)
        return 0;
    fetch(reply, REPLY_MAX);
    if (find_version(reply, reply_version, sizeof(reply_version)))
        SDL_AtomicSet(&answered, 1);
    SDL_free(reply);
    return 0;
}

bool update_managed(void) {
    const char *launcher = SDL_getenv("RECOMPLAUNCHER");
    return launcher && !strcmp(launcher, "1");
}

bool update_supported(void) {
    if (update_managed())
        return false;
#if defined(__ANDROID__)
    return false;
#elif defined(SV_ISOLATED_TEST)
    return SDL_getenv("SATURNVALLEY_UPDATE_REPLY") != NULL;
#else
    return profile_packaged();
#endif
}

static void check_now(void) {
    static bool asked;
    long long now = (long long)time(NULL);
    /* A date in the future means the clock was wrong */
    if (asked || state.off || (state.checked <= now && now - state.checked < CHECK_EVERY))
        return;
    asked = true;
    SDL_Thread *thread = SDL_CreateThread(check_thread, "update check", NULL);
    if (thread)
        SDL_DetachThread(thread);
}

void update_start(void) {
    if (!update_supported())
        return;
    loaded = true;
    state_load();
    check_now();
}

bool update_checks(void) {
    return !state.off;
}

void update_set_checks(bool on) {
    if (!loaded || state.off == !on)
        return;
    state.off = !on;
    state_save();
    check_now();
}

const char *update_available(void) {
    if (!loaded || state.off)
        return NULL;
    if (SDL_AtomicGet(&answered) == 1) {
        SDL_AtomicSet(&answered, 2);
        SDL_strlcpy(state.latest, reply_version, sizeof(state.latest));
        state.checked = (long long)time(NULL);
        state_save();
    }
    return update_is_newer(state.latest, SV_VERSION) ? state.latest : NULL;
}

void update_open_page(void) {
    if (SDL_OpenURL(RELEASE_PAGE) != 0)
        SDL_Log("Could not open %s: %s", RELEASE_PAGE, SDL_GetError());
}
