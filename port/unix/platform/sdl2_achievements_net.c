/* Web requests for the achievements (sdl2_achievements_net.h): WinHTTP on
 * Windows, Java on Android (Game.java), the system's curl on macOS and Linux as
 * in sdl2_update.c. */

#include "sdl2_achievements_net.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#elif defined(__ANDROID__)
#include <jni.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#define environ (*_NSGetEnviron())
#else
extern char **environ;
#endif
#endif

#ifdef SV_ISOLATED_TEST
#define PLAIN_HTTP true /* the stand-in server on this computer */
#else
#define PLAIN_HTTP false
#endif

typedef struct Job {
    struct Job *next;
    char *url, *post, *agent;
    NetDone done;
    void *user;
    NetReply reply;
} Job;

static SDL_mutex *lock;
static Job *finished, **finished_end = &finished;
static int pending; /* main thread only */

/* The post data can hold a password */
static void wipe_free(char *text) {
    if (!text)
        return;
    volatile char *p = text;
    for (size_t n = strlen(text); n; n--)
        *p++ = 0;
    SDL_free(text);
}

static void job_free(Job *job) {
    SDL_free(job->url);
    wipe_free(job->post);
    SDL_free(job->agent);
    SDL_free(job->reply.body);
    SDL_free(job);
}

#ifndef __ANDROID__
/* Room for `more` bytes and the final NUL */
static bool reserve(NetReply *reply, size_t *room, size_t more) {
    if (reply->size + more + 1 <= *room)
        return true;
    size_t want = SDL_max(*room * 2, reply->size + more + 1);
    char *body = want <= NET_REPLY_MAX ? SDL_realloc(reply->body, want) : NULL;
    if (!body)
        return false;
    reply->body = body;
    *room = want;
    return true;
}
#endif

#if defined(_WIN32)
static wchar_t *wide(const char *text) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    wchar_t *out = n > 0 ? SDL_malloc((size_t)n * sizeof(wchar_t)) : NULL;
    if (out)
        MultiByteToWideChar(CP_UTF8, 0, text, -1, out, n);
    return out;
}

static void perform(Job *job) {
    wchar_t *url = wide(job->url), *agent = wide(job->agent);
    wchar_t host_name[256];
    URL_COMPONENTS parts = {0};
    parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host_name;
    parts.dwHostNameLength = SDL_arraysize(host_name);
    parts.dwUrlPathLength = (DWORD)-1; /* point into url */
    HINTERNET session = NULL, host = NULL, request = NULL;
    size_t room = 0;
    bool whole = false;
    if (url && agent && WinHttpCrackUrl(url, 0, 0, &parts) &&
        (parts.nScheme == INTERNET_SCHEME_HTTPS || PLAIN_HTTP))
        session = WinHttpOpen(agent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                              WINHTTP_NO_PROXY_BYPASS, 0);
    if (session) {
        WinHttpSetTimeouts(session, 10000, 10000, 15000, 15000);
        host = WinHttpConnect(session, host_name, parts.nPort, 0);
    }
    if (host)
        request = WinHttpOpenRequest(host, job->post ? L"POST" : L"GET", parts.lpszUrlPath, NULL, WINHTTP_NO_REFERER,
                                     WINHTTP_DEFAULT_ACCEPT_TYPES,
                                     parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    const DWORD length = job->post ? (DWORD)strlen(job->post) : 0;
    DWORD status = 0, bytes = sizeof(status);
    if (request &&
        WinHttpSendRequest(request,
                           job->post ? L"Content-Type: application/x-www-form-urlencoded" : WINHTTP_NO_ADDITIONAL_HEADERS,
                           job->post ? (DWORD)-1 : 0, job->post, length, length, 0) &&
        WinHttpReceiveResponse(request, NULL) &&
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &bytes, WINHTTP_NO_HEADER_INDEX)) {
        DWORD got = 0;
        while (reserve(&job->reply, &room, 16384) &&
               WinHttpReadData(request, job->reply.body + job->reply.size, 16384, &got)) {
            if (!got) {
                whole = true;
                break;
            }
            job->reply.size += got;
        }
    }
    job->reply.status = whole ? (int)status : 0;
    if (request) WinHttpCloseHandle(request);
    if (host) WinHttpCloseHandle(host);
    if (session) WinHttpCloseHandle(session);
    SDL_free(url);
    SDL_free(agent);
}
#elif defined(__ANDROID__)
static jbyteArray java_bytes(JNIEnv *env, const char *text) {
    const jsize size = (jsize)strlen(text);
    jbyteArray out = (*env)->NewByteArray(env, size);
    if (out)
        (*env)->SetByteArrayRegion(env, out, 0, size, (const jbyte *)text);
    return out;
}

/* Game.web answers with the status in two bytes and then the body, or null */
static void perform(Job *job) {
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    if (!(PLAIN_HTTP || SDL_strncmp(job->url, "https://", 8) == 0) || !env || (*env)->PushLocalFrame(env, 8) < 0)
        return;
    jobject game = SDL_AndroidGetActivity();
    jclass cls = game ? (*env)->GetObjectClass(env, game) : NULL;
    jmethodID web = cls ? (*env)->GetMethodID(env, cls, "web", "(Ljava/lang/String;[BLjava/lang/String;)[B") : NULL;
    jstring url = web ? (*env)->NewStringUTF(env, job->url) : NULL;
    jstring agent = url ? (*env)->NewStringUTF(env, job->agent) : NULL;
    jbyteArray post = agent && job->post ? java_bytes(env, job->post) : NULL;
    jbyteArray answer = NULL;
    if (agent && (post || !job->post))
        answer = (jbyteArray)(*env)->CallObjectMethod(env, game, web, url, post, agent);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        answer = NULL;
    }
    const jsize size = answer ? (*env)->GetArrayLength(env, answer) - 2 : -1;
    if (size >= 0 && (job->reply.body = SDL_malloc((size_t)size + 1)) != NULL) {
        jbyte status[2];
        (*env)->GetByteArrayRegion(env, answer, 0, 2, status);
        (*env)->GetByteArrayRegion(env, answer, 2, size, (jbyte *)job->reply.body);
        job->reply.size = (size_t)size;
        job->reply.status = (uint8_t)status[0] << 8 | (uint8_t)status[1];
    }
    (*env)->PopLocalFrame(env, NULL);
}
#else
/* One line of a curl config: name = "value" */
static size_t config_line(char *out, size_t size, size_t n, const char *name, const char *value) {
    const int head = snprintf(out + n, size - n, "%s = \"", name);
    n += head > 0 ? (size_t)head : 0;
    for (; *value && n + 4 < size; value++) {
        if (*value == '"' || *value == '\\')
            out[n++] = '\\';
        else if ((unsigned char)*value < 0x20)
            continue;
        out[n++] = *value;
    }
    if (*value)
        return size; /* too long */
    out[n++] = '"';
    out[n++] = '\n';
    return n;
}

/* curl reads the request from its input, so a password or token is never in
 * the list of running programs. The pipe holds all of it before curl starts. */
static pid_t start_curl(const Job *job, int *output) {
    static const char fixed[] = "silent\nmax-time = 30\nconnect-timeout = 10\nwrite-out = \"\\n%{http_code}\"\n";
    char config[8192];
    size_t n = SDL_strlcpy(config, fixed, sizeof(config));
    n = config_line(config, sizeof(config), n, "proto", PLAIN_HTTP ? "=http,https" : "=https");
    n = config_line(config, sizeof(config), n, "url", job->url);
    if (n < sizeof(config))
        n = config_line(config, sizeof(config), n, "user-agent", job->agent);
    if (n < sizeof(config) && job->post)
        n = config_line(config, sizeof(config), n, "data-raw", job->post);
    int in[2] = {-1, -1}, out[2] = {-1, -1};
    pid_t pid = -1;
    if (n < sizeof(config) && pipe(in) == 0 && pipe(out) == 0) {
        const int ends[] = {in[0], in[1], out[0], out[1]};
        for (int i = 0; i < 4; i++)
            fcntl(ends[i], F_SETFD, FD_CLOEXEC);
        fcntl(in[1], F_SETFL, O_NONBLOCK);
        const bool written = write(in[1], config, n) == (ssize_t)n;
        close(in[1]);
        in[1] = -1;
        posix_spawn_file_actions_t files;
        if (written && posix_spawn_file_actions_init(&files) == 0) {
            char *args[] = {"curl", "-q", "-K", "-", NULL};
            posix_spawn_file_actions_adddup2(&files, in[0], 0);
            posix_spawn_file_actions_adddup2(&files, out[1], 1);
            posix_spawn_file_actions_addopen(&files, 2, "/dev/null", O_WRONLY, 0);
            if (posix_spawnp(&pid, "curl", &files, NULL, args, environ) != 0)
                pid = -1;
            posix_spawn_file_actions_destroy(&files);
        }
    }
    volatile char *wipe = config;
    for (size_t i = 0; i < sizeof(config); i++)
        wipe[i] = 0;
    if (in[0] >= 0) close(in[0]);
    if (in[1] >= 0) close(in[1]);
    if (out[1] >= 0) close(out[1]);
    if (pid < 0 && out[0] >= 0) close(out[0]);
    *output = out[0];
    return pid;
}

static void perform(Job *job) {
    int output;
    SDL_LockMutex(lock); /* so that no other curl inherits this one's pipe */
    const pid_t pid = start_curl(job, &output);
    SDL_UnlockMutex(lock);
    if (pid < 0)
        return;
    NetReply *reply = &job->reply;
    size_t room = 0;
    for (;;) {
        if (!reserve(reply, &room, 16384))
            break;
        const ssize_t got = read(output, reply->body + reply->size, 16384);
        if (got < 0 && errno == EINTR)
            continue;
        if (got <= 0)
            break;
        reply->size += (size_t)got;
    }
    close(output);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    if (!reply->body)
        return;
    /* The status code is the last line */
    reply->body[reply->size] = '\0';
    size_t line = reply->size;
    while (line && reply->body[line - 1] != '\n')
        line--;
    if (!line)
        return;
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
        reply->status = SDL_atoi(reply->body + line);
    reply->size = line - 1;
}
#endif

static int job_thread(void *data) {
    Job *job = data;
    perform(job);
    if (job->reply.body)
        job->reply.body[job->reply.size] = '\0';
    SDL_LockMutex(lock);
    *finished_end = job;
    finished_end = &job->next;
    SDL_UnlockMutex(lock);
    return 0;
}

bool net_request(const char *url, const char *post, const char *user_agent, NetDone done, void *user) {
    if (!lock)
        lock = SDL_CreateMutex();
    Job *job = lock ? SDL_calloc(1, sizeof(*job)) : NULL;
    if (!job)
        return false;
    job->url = SDL_strdup(url);
    job->post = post ? SDL_strdup(post) : NULL;
    job->agent = SDL_strdup(user_agent);
    job->done = done;
    job->user = user;
    SDL_Thread *thread = job->url && job->agent && (job->post || !post)
                             ? SDL_CreateThread(job_thread, "achievements", job) : NULL;
    if (!thread) {
        job_free(job);
        return false;
    }
    SDL_DetachThread(thread);
    pending++;
    return true;
}

void net_poll(void) {
    if (!pending)
        return;
    SDL_LockMutex(lock);
    Job *job = finished;
    finished = NULL;
    finished_end = &finished;
    SDL_UnlockMutex(lock);
    while (job) {
        Job *next = job->next;
        pending--;
        job->done(&job->reply, job->user);
        job_free(job);
        job = next;
    }
}

int net_pending(void) {
    return pending;
}
