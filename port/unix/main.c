#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/platform.h"
#include "platform/sdl2_video.h"
#include "platform/sdl2_menu.h"
#include "data/asset_pack.h"
#include "platform/sdl2_profile.h"
#include "platform/sdl2_backups.h"
#include "platform/sdl2_update.h"
#include "platform/sdl2_achievements.h"
#include "platform/sdl2_boss_rush.h"
#include "platform/sdl2_enemy_book.h"
#include "platform/sdl2_randomizer.h"
#include "game/boss_rush.h"
#include "platform/sdl2_redux.h"
#include "platform/sdl2_audio.h"
#include "platform/sdl2_crash.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include "platform/sdl2_settings.h"
#include "platform/sdl2_bindings.h"
#include "core/viewport.h"
#include "game_main.h"
#include "game/audio.h"
#include "core/log.h"
#include "core/state_dump.h"
#include "game/smooth_camera.h"
#include "game/text.h"

/* Unix-specific: set save file path (defined in sdl2_save.c) */
void platform_save_set_path(const char *path);
/* Unix-specific: savestate slot file prefix (defined in sdl2_savestate.c) */
void platform_savestate_set_path(const char *prefix);
/* Unix-specific: scripted input playback (defined in sdl2_input_script.c) */
bool input_script_active(void);
bool input_script_open(const char *path);
bool input_script_open_session(const char *path);
void input_script_root_boundary(void);
/* Unix-specific: headless video/audio recording (defined in sdl2_record.c) */
bool record_open_video(const char *path);
bool record_open_audio(const char *path);
void record_start_audio(void);
void record_set_paused(bool paused);
/* Cleanup handler registered with atexit() — runs on any exit() call. */
static void platform_cleanup(void) {
    static bool done;
    if (done)
        return;
    done = true;
    enemy_book_save();
    achievements_shutdown();
    platform_timer_shutdown();
    platform_audio_shutdown();
    platform_input_shutdown();
    platform_video_shutdown();
    SDL_Quit();
}

/* Relaunch only after the main loop has unwound and released SDL devices.
 * Keep the original working directory and arguments, including --mods and --save. */
static int restart_game(char **argv) {
#ifdef __ANDROID__
    /* The activity starts a new process with the same two requests. */
    (void)argv;
    const char *game = SDL_getenv("SATURNVALLEY_ACTIVE");
    const char *once = SDL_getenv("SATURNVALLEY_SELECT_ONCE");
    bool ok = android_call("relaunch", once && !strcmp(once, "1"), game ? game : "");
    platform_cleanup();
    return ok ? 0 : 1;
#endif
    platform_cleanup();
#ifdef _WIN32
    (void)argv;
    wchar_t exe[32768];
    DWORD len = GetModuleFileNameW(NULL, exe, SDL_arraysize(exe));
    wchar_t *cmd = _wcsdup(GetCommandLineW());
    STARTUPINFOW startup = {0};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child = {0};
    bool ok = len && len < SDL_arraysize(exe) && cmd &&
              CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &child);
    free(cmd);
    if (ok) {
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        return 0;
    }
#else
    /* argv[0] can be a bare name or, in an AppImage, the AppImage itself */
#ifdef __APPLE__
    char exe[4096];
    uint32_t size = sizeof(exe);
    if (_NSGetExecutablePath(exe, &size) == 0)
        execv(exe, argv);
#elif defined(__linux__)
    execv("/proc/self/exe", argv);
#endif
    execvp(argv[0], argv);
#endif
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SaturnValley",
                             "Restart failed. Please open the game again.", NULL);
    return 1;
}

/* A start-up failure a player can hit. Windows has no console for a
 * double-clicked game, so a windowed run also shows the message in a box. */
static int startup_failed(const char *what, const char *detail) {
    char msg[1024];
    SDL_snprintf(msg, sizeof(msg), "%s%s%s", what, detail && detail[0] ? "\n\n" : "", detail ? detail : "");
    fprintf(stderr, "%s\n", msg);
    if (!platform_headless)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SaturnValley", msg, NULL);
    return 1;
}

/* --list-controllers: what SDL sees, for checking a new controller without
 * opening the game window. Waits briefly so wireless pads can report in. */
static int list_controllers(int watch_seconds) {
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
    if (SDL_Init(SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_version v;
    SDL_GetVersion(&v);
    printf("SDL %d.%d.%d\n", v.major, v.minor, v.patch);
    Uint32 until = SDL_GetTicks() + 2000;
    while (!SDL_TICKS_PASSED(SDL_GetTicks(), until)) {
        SDL_PumpEvents();
        SDL_Delay(20);
    }
    int count = SDL_NumJoysticks();
    printf("%d device(s)\n", count);
    for (int i = 0; i < count; i++) {
        const char *name = SDL_JoystickNameForIndex(i);
        printf("%d: %s, USB id %04x:%04x, %s", i, name ? name : "(no name)",
               SDL_JoystickGetDeviceVendor(i), SDL_JoystickGetDeviceProduct(i),
               SDL_IsGameController(i) ? "controller" : "joystick only (no button map)");
        SDL_GameController *pad = SDL_IsGameController(i) ? SDL_GameControllerOpen(i) : NULL;
        if (pad) {
            static const char *const styles[] = {"Xbox", "PlayStation", "Nintendo"};
            printf(", type %d, %s layout", (int)SDL_GameControllerGetType(pad),
                   styles[bindings_pad_style(pad)]);
            if (watch_seconds > 0) {
                /* What reads as held with nothing pressed */
                printf("\n   at rest:");
                for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++)
                    if (SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)b))
                        printf(" %s", SDL_GameControllerGetStringForButton((SDL_GameControllerButton)b));
                for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++)
                    printf(" %s=%d", SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)a),
                           SDL_GameControllerGetAxis(pad, (SDL_GameControllerAxis)a));
            } else {
                SDL_GameControllerClose(pad);
            }
        }
        printf("\n");
    }
    /* --pad-test N: keep the pads open and print what they send */
    if (watch_seconds > 0) {
        printf("Watching for %d seconds: press buttons, move sticks.\n", watch_seconds);
        fflush(stdout);
        Uint32 end = SDL_GetTicks() + (Uint32)watch_seconds * 1000;
        while (!SDL_TICKS_PASSED(SDL_GetTicks(), end)) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_CONTROLLERBUTTONUP)
                    printf("pad %d %s %s\n", (int)e.cbutton.which,
                           SDL_GameControllerGetStringForButton((SDL_GameControllerButton)e.cbutton.button),
                           e.type == SDL_CONTROLLERBUTTONDOWN ? "down" : "up");
                else if (e.type == SDL_CONTROLLERAXISMOTION && (e.caxis.value > 12000 || e.caxis.value < -12000))
                    printf("pad %d %s %d\n", (int)e.caxis.which,
                           SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)e.caxis.axis), e.caxis.value);
                else if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED)
                    printf("device %s %d\n", e.type == SDL_CONTROLLERDEVICEADDED ? "added" : "removed",
                           (int)e.cdevice.which);
                fflush(stdout);
            }
            SDL_Delay(5);
        }
    }
    SDL_Quit();
    return 0;
}

int main(int argc, char *argv[]) {
#ifdef __ANDROID__
    const char *storage = SDL_AndroidGetInternalStoragePath();
    if (!storage || chdir(storage) != 0)
        return startup_failed("Cannot access app storage", SDL_GetError());
#endif
    GameVariant variant = GAME_EARTHBOUND;
    bool explicit_game = false;
    bool profile_info = false;
    bool prepare = false; /* --prepare: build the game data without a window, then exit */
    const char *redux_check = NULL;
    const char *save_override = NULL;
    bool fullscreen_arg = false;
    bool run_button_arg = false, faster_text_arg = false; /* QOL options for one run */
    int viewport_w = 0, viewport_h = 0; /* --viewport WxH */
    bool savestate_selftest = false;
    const char *coldload_prefix = NULL;
    const char *pack_path = NULL; /* --pack: asset pack to use instead of the one in the pref dir */
    const char *rom_path = NULL;  /* --rom: ROM to build the pack from if it is missing */
    const char *video_path = NULL, *audio_path = NULL;
    bool no_mods = false;
    const char *random_code = NULL; /* --random: play a randomizer adventure */
    BossRushRun rush = {0};         /* --boss-rush: play this one */
    const char *mods_path = NULL; /* --mods: asset override folders (default: mods in the pref dir) */

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--list-controllers") == 0) {
            return list_controllers(0);
        } else if (strcmp(argv[i], "--pad-test") == 0 && i + 1 < argc) {
            return list_controllers(atoi(argv[i + 1]));
        } else if (strcmp(argv[i], "--check-redux") == 0 && i + 1 < argc) {
            redux_check = argv[++i];
        } else if (strcmp(argv[i], "--profile-info") == 0) {
            profile_info = true;
        } else if (strcmp(argv[i], "--game") == 0 && i + 1 < argc) {
            explicit_game = true;
            const char *name = argv[++i];
            if (!strcmp(name, "earthbound")) variant = GAME_EARTHBOUND;
            else if (!strcmp(name, "redux")) variant = GAME_REDUX;
            else {
                fprintf(stderr, "Unknown game: %s\n", name);
                return 1;
            }
        } else if (strcmp(argv[i], "--random") == 0 && i + 1 < argc) {
            random_code = argv[++i];
        } else if (strcmp(argv[i], "--boss-rush") == 0 && i + 1 < argc) {
            if (!boss_rush_parse_code(argv[++i], &rush)) {
                fprintf(stderr, "Not a boss rush: %s. Try 3, survival-3, hard-3, shuffled-3 or one-17.\n", argv[i]);
                return 1;
            }
        } else if (strcmp(argv[i], "--pack") == 0 && i + 1 < argc) {
            pack_path = argv[++i];
        } else if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) {
            rom_path = argv[++i];
        } else if (strncmp(argv[i], "--rom=", 6) == 0) {
            rom_path = argv[i] + 6;
        } else if (strcmp(argv[i], "--data") == 0 && i + 1 < argc) {
            profile_set_data_dir(argv[++i]);
        } else if (strcmp(argv[i], "--prepare") == 0) {
            prepare = true;
            platform_headless = true;
        } else if (strcmp(argv[i], "--selftest-savestate") == 0) {
            /* Run the savestate save->load->save round-trip self-test and exit.
             * Implies headless so it neither opens a window nor plays the game. */
            savestate_selftest = true;
            platform_headless = true;
        } else if (strcmp(argv[i], "--selftest-coldload") == 0 && i + 1 < argc) {
            /* Load PREFIX.0/.1 in this fresh process, re-save, compare; then exit. */
            coldload_prefix = argv[++i];
            platform_headless = true;
        } else if (strcmp(argv[i], "--headless") == 0) {
            platform_headless = true;
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            platform_max_frames = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
            save_override = argv[++i];
        } else if (strcmp(argv[i], "--input") == 0 && i + 1 < argc) {
            if (!input_script_open(argv[++i]))
                return 1;
        } else if (strcmp(argv[i], "--session") == 0 && i + 1 < argc) {
            /* Interactive playtest: read commands from a FIFO, block when idle */
            if (!input_script_open_session(argv[++i]))
                return 1;
        } else if (strcmp(argv[i], "--record-video") == 0 && i + 1 < argc) {
            /* Raw rgb24 frames to a file/FIFO (playtest/pt.py video) */
            video_path = argv[++i];
        } else if (strcmp(argv[i], "--record-audio") == 0 && i + 1 < argc) {
            /* Raw s16le stereo SPC700 output, 534 samples per frame */
            audio_path = argv[++i];
        } else if (strcmp(argv[i], "--record-paused") == 0) {
            /* Start recording paused; the script's 'record on' resumes it */
            record_set_paused(true);
        } else if (strcmp(argv[i], "--smooth-camera") == 0) {
            /* Presentation only: sub-pixel scenery scroll while walking
             * (game/smooth_camera.h). Also EB_SMOOTH_CAMERA=1. */
            smooth_camera_enabled = true;
        } else if (strcmp(argv[i], "--no-mods") == 0) {
            no_mods = true;
        } else if (strcmp(argv[i], "--mods") == 0 && i + 1 < argc) {
            mods_path = argv[++i];
        } else if (strcmp(argv[i], "--fullscreen") == 0) {
            fullscreen_arg = true; /* F11 / Alt+Enter toggle at runtime */
        } else if (strcmp(argv[i], "--run-button") == 0) {
            run_button_arg = true; /* QOL run button on for this run */
        } else if (strcmp(argv[i], "--faster-text") == 0) {
            faster_text_arg = true; /* QOL faster text on for this run */
        } else if (strcmp(argv[i], "--viewport") == 0 && i + 1 < argc) {
            /* Start at this size (a runtime-viewport build; e.g. 320x240),
             * ignoring the aspect-ratio setting for this run */
            if (sscanf(argv[++i], "%dx%d", &viewport_w, &viewport_h) != 2 ||
                !viewport_size_valid(viewport_w, viewport_h)) {
                fprintf(stderr, "--viewport: need WxH from 256x224 to %dx%d, each extra a multiple of 16\n",
                        EB_VIEWPORT_MAX_WIDTH, EB_VIEWPORT_MAX_HEIGHT);
                return 1;
            }
        } else if (strcmp(argv[i], "--skip-intro") == 0) {
            platform_skip_intro = true;
        } else if (strcmp(argv[i], "--verbose") == 0) {
            verbose_level++;
        } else if (argv[i][0] == '-' && argv[i][1] == 'v' && argv[i][1] != '-') {
            /* Count v's: -v = 1, -vv = 2, -vvv = 3 */
            for (const char *p = &argv[i][1]; *p == 'v'; p++)
                verbose_level++;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            fprintf(stderr, "Usage: %s [--game earthbound|redux] [--random CODE] [--boss-rush [survival-|hard-|shuffled-]1-5|one-1-25] [--profile-info] [--data DIR] [--prepare] [--check-redux FILE] [--pack FILE] [--rom ROM] [--mods DIR] [--no-mods] [--save FILE] [--input SCRIPT] [--session FIFO] [--headless] [--record-video FILE] [--record-audio FILE] [--record-paused] [--frames N] [--smooth-camera] [--run-button] [--faster-text] [--fullscreen] [--viewport WxH] [--verbose] [--selftest-savestate] [--selftest-coldload PREFIX]\n",
                    argv[0]);
            return 1;
        }
    }

    if (redux_check) {
        if (!redux_check_tables(redux_check, true)) {
            fprintf(stderr, "Redux table check failed. No game data loaded.\n");
            return 1;
        }
        puts("Redux table check passed. Dialogue, scripts and maps still require verification.");
        return 0;
    }
    if (prepare) {
#ifdef EB_RUNTIME_ASSETS
        return platform_assets_prepare(rom_path) ? 0 : 1;
#else
        fprintf(stderr, "--prepare: this build embeds its assets\n");
        return 1;
#endif
    }
    /* Resolve the destination before loading assets, settings or save data.
     * Scripted launches always use their explicit game or EarthBound. */
    bool interactive = !platform_headless && !platform_max_frames && !input_script_active() && !profile_info;
    bool custom_paths = pack_path || save_override || mods_path || rom_path || coldload_prefix;
    StartupChoice startup = interactive && !custom_paths ? profile_choice() : START_LEGACY;
    const char *route = interactive ? SDL_getenv("SATURNVALLEY_ACTIVE") : NULL;
    bool resumed = route && (!strcmp(route, "redux") || !strcmp(route, "earthbound"));
    RandomizerOptions random = {0};
    if (random_code && !randomizer_parse(random_code, &random)) {
        fprintf(stderr, "Not a randomizer code: %s\n", random_code);
        return 1;
    }
    if (route && !custom_paths && randomizer_parse(route, &random)) {
        random_code = route;
        resumed = true;
    }
    if (route && !custom_paths && boss_rush_parse(route, &rush)) {
        variant = rush.redux ? GAME_REDUX : GAME_EARTHBOUND;
        resumed = true;
    }
    if (rush.course && random_code) {
        fprintf(stderr, "--boss-rush and --random do not go together\n");
        return 1;
    }
    /* Change game and Setup & Repair leave the adventure or the rush */
    const char *leaving[] = {SDL_getenv("SATURNVALLEY_SELECT_ONCE"), SDL_getenv("SATURNVALLEY_SETUP_ONCE")};
    for (size_t i = 0; interactive && i < SDL_arraysize(leaving); i++)
        if (leaving[i] && !strcmp(leaving[i], "1"))
            random_code = NULL, rush.course = 0;
    if (rush.course) {
        explicit_game = true;
    } else if (random_code) {
        variant = random.redux ? GAME_REDUX : GAME_EARTHBOUND;
        explicit_game = true;
    } else if (resumed)
        variant = !strcmp(route, "redux") || rush.redux || (strcmp(route, "earthbound") && random.redux) ? GAME_REDUX : GAME_EARTHBOUND;
    else if (!explicit_game && startup == START_REDUX) {
        if (profile_redux_ready()) variant = GAME_REDUX;
        else startup = START_ASK;
    }
#if !defined(__ANDROID__) && defined(EB_RUNTIME_ASSETS)
    menu_allow_setup(!custom_paths);
    const char *setup_once = SDL_getenv("SATURNVALLEY_SETUP_ONCE");
    if (interactive && !custom_paths && setup_once && !strcmp(setup_once, "1")) {
        variant = GAME_EARTHBOUND;
        SDL_setenv("SATURNVALLEY_SELECT_ONCE", "1", 1);
    }
#elif defined(__ANDROID__)
    menu_allow_setup(true);
#endif
    if (!profile_init(variant)) {
        return startup_failed("SaturnValley could not create its settings and save folder.",
                              "Check that your user folder (AppData on Windows) can be written to.");
    }
    if (random_code && !randomizer_begin(random_code))
        return startup_failed("SaturnValley could not create the folder for this adventure's saves.", profile.dir);
    if (rush.course)
        boss_rush_begin(&rush);
    if (profile_info) {
        printf("settings=%s\npack=%s\nmods=%s\nsave=%s\nstates=%s\nsnapshots=%s\n",
               profile.settings, profile.pack, profile.mods, profile.save, profile.states, profile.snapshots);
        return 0;
    }
    if (variant == GAME_REDUX) {
#ifndef EB_RUNTIME_ASSETS
        fprintf(stderr, "Redux preview unavailable without runtime assets.\n");
        return 1;
#endif
        bool blocked = custom_paths;
#ifdef SV_ISOLATED_TEST
        /* QA builds may swap in a candidate Redux pack. Saves and states stay
         * in the isolated Redux profile. */
        blocked = custom_paths && (!pack_path || save_override || mods_path || rom_path ||
                                   coldload_prefix);
#endif
        if (blocked) {
            fprintf(stderr, "Redux preview requires its own profile. Path overrides are unavailable.\n");
            return 1;
        }
#ifdef EB_RUNTIME_ASSETS
        if (!asset_pack_is_native_redux(pack_path ? pack_path : profile.pack))
            fprintf(stderr, "MaternalBound Redux preview: partial data, EarthBound story and maps.\n");
#endif
    }
    game_variant = variant;
    crash_log_init();
    platform_save_set_path(save_override ? save_override : profile.save);
    platform_savestate_set_path(NULL);
#ifdef _WIN32
    if (variant == GAME_EARTHBOUND && !random_code && backups_enabled() && profile_packaged() && !profile_data_dir()) {
        char *game_dir = SDL_GetBasePath();
        if (game_dir)
            backups_carry_over(game_dir);
        SDL_free(game_dir);
    }
#endif
    if (!platform_headless)
        update_start();

    if ((video_path || audio_path) && !platform_headless) {
        fprintf(stderr, "--record-video/--record-audio need --headless\n");
        return 1;
    }

#ifdef EB_RUNTIME_ASSETS
    /* Load the asset pack, building it from the player's ROM on first launch.
     * Runs before SDL_Init: video/audio init already read assets. */
    if (!platform_assets_init(pack_path, rom_path, no_mods ? "" : mods_path, interactive && !custom_paths && !explicit_game))
        return 1;
    if (random_code && !randomizer_apply())
        return startup_failed("SaturnValley ran out of memory while shuffling the game.", NULL);
#else
    if (random_code)
        return startup_failed("The randomizer needs a build that loads its game data at startup.", NULL);
    if (pack_path || rom_path || mods_path || no_mods)
        fprintf(stderr, "--pack/--rom/--mods ignored: this build embeds its assets\n");
#endif

    /* Initialize SDL */
    uint32_t sdl_flags = SDL_INIT_TIMER;
    if (!platform_headless) {
        sdl_flags |= SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER; /* menu navigation */
#ifdef EB_ENABLE_AUDIO
        sdl_flags |= SDL_INIT_AUDIO;
#endif
    }
    if (SDL_Init(sdl_flags) < 0) {
        return startup_failed("SaturnValley could not start SDL (video, audio or input).", SDL_GetError());
    }

    /* Settings (settings.ini in the pref path); --fullscreen wins for this run */
    settings_init();
    if (startup != START_LEGACY)
        settings_override(SETTING_SKIP_SELECTOR, startup == (variant == GAME_REDUX ? START_REDUX : START_EARTHBOUND));
    /* Steam Deck's Game Mode stretches a window to fill the screen, so draw at
     * the screen's own resolution there */
    const char *desktop = SDL_getenv("XDG_CURRENT_DESKTOP");
    if (interactive && desktop && !strcmp(desktop, "gamescope"))
        fullscreen_arg = true;
    /* RecompLauncher's full-screen view for a controller */
    const char *launcher_mode = SDL_getenv("RECOMPLAUNCHER_MODE");
    if (interactive && launcher_mode && !strcmp(launcher_mode, "bigpicture"))
        fullscreen_arg = true;
    if (fullscreen_arg)
        settings_override(SETTING_FULLSCREEN, 1);
    if (run_button_arg)
        settings_override(SETTING_RUN_BUTTON, 1);
    if (faster_text_arg)
        settings_override(SETTING_FASTER_TEXT, 1);

    /* Viewport size: --viewport, else the aspect-ratio setting (a headless run
     * keeps the build's size, so scripted results don't depend on settings) */
    if (viewport_w) {
        if (!viewport_set(viewport_w, viewport_h)) {
            fprintf(stderr, "--viewport %dx%d: this build has a fixed %dx%d viewport\n",
                    viewport_w, viewport_h, EB_VIEWPORT_WIDTH, EB_VIEWPORT_HEIGHT);
            return 1;
        }
    } else if (!platform_headless) {
        int w, h;
        platform_video_picture_size(&w, &h);
        viewport_set(w, h);
    }

    /* Raw video advertises a single size for the whole stream. */
    if ((video_path && !record_open_video(video_path)) ||
        (audio_path && !record_open_audio(audio_path)))
        return 1;

    /* Initialize subsystems */
    if (!platform_video_init()) {
        startup_failed("SaturnValley could not open its window. Updating your graphics driver may help.",
                       SDL_GetError());
        SDL_Quit();
        return 1;
    }
    platform_input_init();
    platform_save_init();
    atexit(platform_cleanup);
    platform_timer_init();

    /* Initialize game systems */
    game_init();
    /* Which options Redux leaves out is known once its scripts are found */
    settings_set_redux(redux_menus());
    platform_video_apply_setting(SETTING_CONTEXT_ACTION);
    platform_video_apply_setting(SETTING_ENDLESS_RUN);
    platform_video_apply_setting(SETTING_HIDE_BARS);
    platform_video_apply_setting(SETTING_ORIGINAL_TITLE);
#ifdef SV_ANDROID_MENU
    platform_video_apply_setting(SETTING_TOUCH_SIZE); /* sends Android all of its options */
#endif
    if (!platform_headless)
        platform_video_set_icon();

    /* Savestate round-trip self-test: prove state_dump_load() reads back exactly
     * what state_dump_save() wrote (byte-identical), then exit. Runs against the
     * post-game_init boot state. */
    if (savestate_selftest) {
        bool ok = state_dump_roundtrip_test();
        fprintf(stderr, "savestate round-trip self-test: %s\n", ok ? "PASS" : "FAIL");
        bool ok_pert = state_dump_perturb_test();
        fprintf(stderr, "savestate perturb (cold-load) self-test: %s\n", ok_pert ? "PASS" : "FAIL");
        bool ok_cs = state_dump_crashsafe_test();
        fprintf(stderr, "savestate crash-safe self-test: %s\n", ok_cs ? "PASS" : "FAIL");
        bool ok_ap = state_dump_asset_pointer_test();
        fprintf(stderr, "savestate asset-pointer self-test: %s\n", ok_ap ? "PASS" : "FAIL");
        bool ok_rj = state_dump_reject_test();
        fprintf(stderr, "savestate reject (bad size / layout id / mode stack / index range / PSI pairing / corrupt) self-test: %s\n", ok_rj ? "PASS" : "FAIL");
        exit((ok && ok_pert && ok_cs && ok_ap && ok_rj) ? 0 : 1);
    }

    if (coldload_prefix) {
        platform_savestate_set_path(coldload_prefix);
        bool ok = state_dump_coldload_test();
        fprintf(stderr, "savestate cold-load self-test: %s\n", ok ? "PASS" : "FAIL");
        exit(ok ? 0 : 1);
    }

    /* The selector shares the game audio device, but never advances gameplay. */
    if (!platform_headless) {
        bool audio_ready = platform_audio_init();
        /* A confirmed Change Game overrides the saved choice for this launch
         * only. Do not propagate it to later Mods restarts. */
        const char *once = SDL_getenv("SATURNVALLEY_SELECT_ONCE");
        bool select_once = once && SDL_strcmp(once, "1") == 0;
        if (select_once)
            SDL_setenv("SATURNVALLEY_SELECT_ONCE", "0", 1);
        if (interactive && (select_once || (!resumed && !explicit_game && !settings_get(SETTING_SKIP_SELECTOR)))) {
            GameVariant choice = variant;
            if (!menu_choose_game(audio_ready, !custom_paths, &choice))
                return 0;
            if (menu_route()) {
                if (SDL_setenv("SATURNVALLEY_ACTIVE", menu_route(), 1))
                    return 1;
                return restart_game(argv);
            }
            if (choice != variant) {
                if (SDL_setenv("SATURNVALLEY_ACTIVE", choice == GAME_REDUX ? "redux" : "earthbound", 1))
                    return 1;
                return restart_game(argv);
            }
            if (audio_ready)
                platform_audio_reset_after_selector();
        }
    } else {
        record_start_audio();
    }

    /* Start frame timer, then run the single top-level game loop:
     * advance the game one frame (game_loop_step), then perform the one
     * per-frame host yield (host_process_frame). Restart-on-game-over is
     * handled inside the step machine, so there is no restart wrapper. */
    platform_timer_frame_start();
    enemy_book_init();

#ifdef EB_RUNTIME_ASSETS
    if (!platform_headless)
        achievements_init(pack_path ? pack_path : profile.pack, variant == GAME_EARTHBOUND && !random_code && !rush.course);
#endif

    while (!platform_input_quit_requested()) {
        game_loop_step();
        host_process_frame();
        menu_root_boundary(); /* perform pending captures under the selected slot */
        input_script_root_boundary();
    }

#ifdef __ANDROID__
    // SDL_main returns to Java without running C atexit handlers.
    if (menu_restart_requested())
        return restart_game(argv);
    platform_cleanup();
    return 0;
#else
    return menu_restart_requested() ? restart_game(argv) : 0;
#endif
}
