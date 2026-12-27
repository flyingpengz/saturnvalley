#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* dladdr */
#endif
#include "sdl2_crash.h"

#if defined(__ANDROID__) || defined(__SANITIZE_ADDRESS__)
void crash_log_init(void) {}
#else

#include "core/log.h"
#include "core/mode_stack.h"
#include "core/viewport.h"
#include "game/audio.h"
#include "game/battle.h"
#include "game/game_state.h"
#include "platform/platform.h"
#include "sdl2_fs.h"
#include "sdl2_mods.h"
#include "sdl2_profile.h"
#include "sdl2_randomizer.h"
#include "game/boss_rush.h"
#include "sdl2_settings.h"

#include <SDL.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
#elif defined(__has_include)
#if __has_include(<execinfo.h>)
#include <dlfcn.h>
#include <execinfo.h>
#define HAVE_BACKTRACE
#endif
#endif

bool input_script_active(void);
const char *mode_name(int mode); /* sdl2_input_script.c */

#define LOG_LIMIT (64 * 1024) /* start the file over past this size */
#define STACK_FRAMES 48
#ifndef O_BINARY
#define O_BINARY 0
#endif

static char log_path[1100];
static int log_file = -1;

/* The process is already broken here, so each line goes to the file at once,
 * without the heap, and the most useful lines come first. */
static void put(const char *format, ...) {
    char line[512];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (n >= (int)sizeof(line))
        n = sizeof(line) - 1;
    if (n > 0 && write(log_file, line, (unsigned)n) < 0)
        return;
}

static bool log_begin(const char *reason) {
    struct stat info;
    bool full = stat(log_path, &info) == 0 && info.st_size > LOG_LIMIT;
    log_file = open(log_path, O_WRONLY | O_CREAT | O_BINARY | (full ? O_TRUNC : O_APPEND), 0600);
    if (log_file < 0)
        return false;
    char when[32] = "";
    time_t now = time(NULL);
    const struct tm *local = localtime(&now);
    if (local)
        strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", local);
    put("==== SaturnValley crash, %s ====\n", when);
    put("Reason: %s\n", reason);
    if (fatal_message[0])
        put("Message: %s\n", fatal_message);
    put("Game: %s\nSystem: %s, built %s %s\n", profile.variant == GAME_REDUX ? "MaternalBound Redux" : "EarthBound",
        SDL_GetPlatform(), __DATE__, __TIME__);
    if (boss_rush_active)
        put("Boss rush: %s\n", boss_rush_course(boss_rush_active)->name);
    if (randomizer_active())
        put("Randomizer: %s\n", randomizer_active_code());
    return true;
}

/* What the game was doing. This reads the game's own memory, which may be what
 * broke, so it comes last. */
static void log_game(void) {
    put("Doing:");
    for (int i = 0; i < g_mode_stack.depth && i < MODE_STACK_MAX; i++)
        put(" %s", mode_name(g_mode_stack.mode[i]));
    put("\nPlace: %d,%d  Music: %d  Battle group: %d  Picture: %dx%d\n", game_state.leader_x_coord,
        game_state.leader_y_coord, get_current_music(), bt.current_battle_group, EB_VIEWPORT_WIDTH,
        EB_VIEWPORT_HEIGHT);
    put("Changed settings:");
    for (int i = 0; i < SETTING_COUNT; i++)
        if (settings_get((SettingId)i) != settings_default((SettingId)i))
            put(" %s=%d", settings_info((SettingId)i)->key, settings_get((SettingId)i));
#ifdef EB_RUNTIME_ASSETS
    put("\nMods on:");
    for (int i = 0; mods_get(i); i++)
        if (mods_get(i)->enabled)
            put(" %s", mods_get(i)->folder);
#endif
    put("\n");
}

static void log_end(void) {
    put("\n");
    close(log_file);
    log_file = -1;
}

#ifdef _WIN32

static void log_address(const char *label, void *address) {
    HMODULE module = NULL;
    char file[MAX_PATH] = "";
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (const char *)address, &module);
    if (module)
        GetModuleFileNameA(module, file, sizeof(file));
    /* The file name alone: its folder can hold the player's name */
    const char *name = strrchr(file, '\\');
    put("%s %s+0x%llx\n", label, name ? name + 1 : "?",
        (unsigned long long)((uintptr_t)address - (uintptr_t)module));
}

static void windows_crash(const char *reason, void *address) {
    static volatile LONG crashed;
    if (InterlockedExchange(&crashed, 1))
        ExitProcess(3); /* another thread, or this handler, crashed too */
    if (!log_begin(reason))
        return;
    if (address)
        log_address("At:", address);
    void *stack[STACK_FRAMES];
    int frames = CaptureStackBackTrace(0, STACK_FRAMES, stack, NULL);
    for (int i = 0; i < frames && stack[i]; i++)
        log_address(" ", stack[i]);
    log_game();
    log_end();
    if (platform_headless || input_script_active())
        return;
    static wchar_t text[1400];
    static wchar_t path[1100];
    MultiByteToWideChar(CP_UTF8, 0, log_path, -1, path, SDL_arraysize(path));
    _snwprintf(text, SDL_arraysize(text) - 1,
               L"SaturnValley ran into a problem and has to close.\n\n"
               L"The details are in this file. Please attach it if you report the problem:\n%ls", path);
    MessageBoxW(NULL, text, L"SaturnValley", MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
}

static LONG WINAPI on_exception(EXCEPTION_POINTERS *info) {
    char reason[64];
    const EXCEPTION_RECORD *record = info->ExceptionRecord;
    snprintf(reason, sizeof(reason), "exception 0x%08lX%s", (unsigned long)record->ExceptionCode,
             record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION ? " (bad memory access)"
             : record->ExceptionCode == EXCEPTION_STACK_OVERFLOW ? " (stack overflow)" : "");
    windows_crash(reason, record->ExceptionAddress);
    return EXCEPTION_EXECUTE_HANDLER;
}

static void on_abort(int sig) {
    (void)sig;
    windows_crash("the game stopped itself", NULL);
    ExitProcess(3);
}

static void catch_crashes(void) {
    ULONG reserve = 64 * 1024; /* room to handle a stack overflow */
    SetThreadStackGuarantee(&reserve);
    SetUnhandledExceptionFilter(on_exception);
    signal(SIGABRT, on_abort);
}

#else

static const int crash_signals[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};

static void on_signal(int sig) {
    static volatile sig_atomic_t crashed;
    /* From here on a crash, in this handler too, ends the game as usual */
    for (size_t i = 0; i < SDL_arraysize(crash_signals); i++)
        signal(crash_signals[i], SIG_DFL);
    if (!crashed) {
        crashed = 1;
        const char *reason = sig == SIGABRT  ? "the game stopped itself"
                             : sig == SIGFPE ? "bad arithmetic (SIGFPE)"
                             : sig == SIGILL ? "bad instruction (SIGILL)"
                             : sig == SIGBUS ? "bad memory access (SIGBUS)"
                                             : "bad memory access (SIGSEGV)";
        if (log_begin(reason)) {
#ifdef HAVE_BACKTRACE
            void *stack[STACK_FRAMES];
            int frames = backtrace(stack, STACK_FRAMES);
            for (int i = 0; i < frames; i++) {
                Dl_info in = {0};
                bool known = dladdr(stack[i], &in) && in.dli_fname;
                const char *name = known ? strrchr(in.dli_fname, '/') : NULL;
                /* The file name alone: its folder can hold the player's name */
                put("  %s+0x%llx %s\n", name ? name + 1 : known ? in.dli_fname : "?",
                    (unsigned long long)((uintptr_t)stack[i] - (uintptr_t)in.dli_fbase),
                    in.dli_sname ? in.dli_sname : "");
            }
#endif
            log_game();
            log_end();
            fprintf(stderr, "SaturnValley crashed. The details are in %s\n", log_path);
        }
    }
    raise(sig); /* the system's own report still happens */
}

static void catch_crashes(void) {
    static char stack[64 * 1024]; /* a stack overflow leaves no room on the normal one */
    stack_t alternate = {.ss_sp = stack, .ss_size = sizeof(stack)};
    sigaltstack(&alternate, NULL);
#ifdef HAVE_BACKTRACE
    void *warm[1];
    backtrace(warm, 1); /* its first call may allocate */
#endif
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = on_signal;
    action.sa_flags = SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    for (size_t i = 0; i < SDL_arraysize(crash_signals); i++)
        sigaction(crash_signals[i], &action, NULL);
}

#endif

void crash_log_init(void) {
    /* A launcher that gives the game a folder looks for *.log files in one place */
    const char *data = profile_data_dir();
    if (data) {
        snprintf(log_path, sizeof(log_path), "%s/logs", data);
        make_dir(log_path);
        snprintf(log_path, sizeof(log_path), "%s/logs/crash.log", data);
    } else {
        snprintf(log_path, sizeof(log_path), "%scrash-log.txt", profile.dir);
    }
    catch_crashes();
}

#endif

#ifdef SV_ISOLATED_TEST
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

static int fill_stack(volatile int depth) {
    volatile char room[4096];
    room[0] = (char)depth;
    return depth < 0 ? room[0] : fill_stack(depth + 1) + room[0];
}

void crash_log_test(const char *how) {
    if (strcmp(how, "abort") == 0)
        abort();
    if (strcmp(how, "loop") == 0)
        exit(fill_stack(0));
    int *volatile nowhere = (int *)~(uintptr_t)0xFFF; /* never mapped */
    *nowhere = 1;
}
#endif
