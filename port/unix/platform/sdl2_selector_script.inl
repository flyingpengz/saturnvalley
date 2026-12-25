// QA builds only (SV_ISOLATED_TEST): EB_SELECTOR_SCRIPT names a file that
// drives the game selector through real SDL events. One command per line:
//   wait N | key NAME | mouse X Y | click X Y | vpad KIND|remove|CONTROL [VALUE]
//   touch X Y | drag X Y | lift X Y (a finger) | wheel N | copy TEXT (to the clipboard) | size W H | set KEY VALUE (this run only)
//   shot FILE.bmp | state | top (first row in view) | song | random (the letters typed, the first adventure) |
//   rush (the boss rush page's game, tab, marked boss, and best frames:medal of the tab) |
//   styles (of a new adventure: one digit for each kind, 0 to 3, the cave, 0 to 3, and its game) | quit
// EB_SELECTOR_REDUX=missing|preview|native shows that card without the pack.
// Used by tests/check_selector.py.
namespace {
FILE *selector_script;
int selector_wait;
char selector_shot[512];

bool selector_script_open() {
    const char *path = SDL_getenv("EB_SELECTOR_SCRIPT");
    if (path && *path && !selector_script)
        selector_script = fopen(path, "r");
    return selector_script != nullptr;
}

void selector_script_redux(bool *available, bool *native) {
    const char *kind = SDL_getenv("EB_SELECTOR_REDUX");
    if (!kind || !*kind) return;
    *available = SDL_strcmp(kind, "missing") != 0;
    *native = SDL_strcmp(kind, "native") == 0;
}

void selector_script_pointer(int x, int y, bool click) {
    SDL_Event e = {};
    e.type = SDL_MOUSEMOTION;
    e.motion.x = x;
    e.motion.y = y;
    e.motion.xrel = 1;
    SDL_PushEvent(&e);
    if (!click) return;
    const Uint32 types[] = {SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONUP};
    for (Uint32 type : types) {
        SDL_Event b = {};
        b.type = type;
        b.button.button = SDL_BUTTON_LEFT;
        b.button.x = x;
        b.button.y = y;
        SDL_PushEvent(&b);
    }
}

// A finger comes as a mouse of its own
void selector_script_finger(Uint32 type, int x, int y) {
    SDL_Event e = {};
    e.type = type;
    if (type == SDL_MOUSEMOTION) {
        e.motion.which = SDL_TOUCH_MOUSEID;
        e.motion.x = x;
        e.motion.y = y;
        e.motion.xrel = 1;
    } else {
        e.button.which = SDL_TOUCH_MOUSEID;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = x;
        e.button.y = y;
    }
    SDL_PushEvent(&e);
}

// Runs commands up to the next one that needs a frame. False: quit.
bool selector_script_step(int row, int page) {
    if (selector_wait > 0 && --selector_wait > 0) return true;
    char line[600], cmd[32], a[512];
    while (fgets(line, sizeof(line), selector_script)) {
        int b = 0;
        a[0] = 0;
        if (sscanf(line, "%31s %511s %d", cmd, a, &b) < 1 || cmd[0] == '#') continue;
        if (!SDL_strcmp(cmd, "song")) {
            printf("SELECTOR song %d\n", get_current_music());
            fflush(stdout);
            continue;
        }
        if (!SDL_strcmp(cmd, "random")) { /* the letters typed, and the first adventure in view */
            printf("SELECTOR random %s,%s\n", randoms.typed, randoms.count ? randoms.saved[randoms.top] : "none");
            fflush(stdout);
            continue;
        }
        if (!SDL_strcmp(cmd, "top")) {
            printf("SELECTOR top %d\n", museum.top);
            fflush(stdout);
            continue;
        }
        if (!SDL_strcmp(cmd, "guide")) {
            printf("SELECTOR guide %d,%d\n", guide.topic, guide.page);
            fflush(stdout);
            continue;
        }
        if (!SDL_strcmp(cmd, "styles")) {
            printf("SELECTOR styles ");
            for (uint8_t style : randoms.next.style) printf("%d", style);
            printf(",%d,%s\n", randoms.next.cave, randoms.next.redux ? "redux" : "earthbound");
            fflush(stdout);
            continue;
        }
        if (!SDL_strcmp(cmd, "rush")) {
            printf("SELECTOR times %s,%d,%d", rush.run.redux ? "redux" : "earthbound", rush.run.rules, rush.boss);
            for (const BossRushRecord &best : rush.records.course[rush.run.rules]) printf(",%u:%d", (unsigned)best.frames, best.medal);
            printf("\n");
            fflush(stdout);
            continue;
        }
        if (!SDL_strcmp(cmd, "state")) {
            static const char *const pages[] = {"main", "options", "compare", "extra", "rush", "rush-one", "random", "random-new", "random-code", "random-party", "random-guide",
                                                "museum", "sprites", "music", "enemy"};
            printf("SELECTOR %s row=%d\n", pages[page], row);
            fflush(stdout);
            continue;
        }
        if (!SDL_strcmp(cmd, "set")) {
            for (int i = 0; i < SETTING_COUNT; ++i)
                if (!SDL_strcmp(settings_info((SettingId)i)->key, a)) settings_override((SettingId)i, b);
            continue;
        }
        if (!SDL_strcmp(cmd, "quit")) return false;
        if (!SDL_strcmp(cmd, "wait")) selector_wait = SDL_atoi(a);
        else if (!SDL_strcmp(cmd, "size")) SDL_SetWindowSize(menu_window, SDL_atoi(a), b);
        else if (!SDL_strcmp(cmd, "shot")) SDL_strlcpy(selector_shot, a, sizeof(selector_shot));
        else if (!SDL_strcmp(cmd, "mouse")) selector_script_pointer(SDL_atoi(a), b, false);
        else if (!SDL_strcmp(cmd, "click")) selector_script_pointer(SDL_atoi(a), b, true);
        else if (!SDL_strcmp(cmd, "touch")) selector_script_finger(SDL_MOUSEBUTTONDOWN, SDL_atoi(a), b);
        else if (!SDL_strcmp(cmd, "drag")) selector_script_finger(SDL_MOUSEMOTION, SDL_atoi(a), b);
        else if (!SDL_strcmp(cmd, "lift")) selector_script_finger(SDL_MOUSEBUTTONUP, SDL_atoi(a), b);
        else if (!SDL_strcmp(cmd, "wheel")) {
            SDL_Event e = {};
            e.type = SDL_MOUSEWHEEL;
            e.wheel.y = SDL_atoi(a); // sdl2-compat drops this on the way, but not that of a real wheel
            SDL_PushEvent(&e);
        } else if (!SDL_strcmp(cmd, "copy")) SDL_SetClipboardText(a);
        else if (!SDL_strcmp(cmd, "vpad")) {
            if (!SDL_strcmp(a, "remove")) input_vpad_remove();
            else if (!input_vpad_set(a, b)) input_vpad_add(a);
        } else if (!SDL_strcmp(cmd, "key")) {
            const bool ctrl = !SDL_strncmp(a, "Ctrl+", 5);
            SDL_Event e = {};
            e.type = SDL_KEYDOWN;
            e.key.keysym.mod = ctrl ? KMOD_LCTRL : KMOD_NONE;
            e.key.keysym.sym = SDL_GetKeyFromName(ctrl ? a + 5 : a);
            e.key.keysym.scancode = SDL_GetScancodeFromKey(e.key.keysym.sym);
            SDL_PushEvent(&e);
            e.type = SDL_KEYUP;
            SDL_PushEvent(&e);
        } else {
            printf("SELECTOR unknown command: %s\n", cmd);
            return false;
        }
        return true;
    }
    return false;
}

// Before a present.
void selector_script_shot() {
    if (!selector_shot[0]) return;
    int w, h;
    SDL_GetRendererOutputSize(menu_renderer, &w, &h);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    bool ok = s && !SDL_RenderReadPixels(menu_renderer, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) &&
              !SDL_SaveBMP(s, selector_shot);
    printf("SELECTOR shot %s %s\n", ok ? "ok" : SDL_GetError(), selector_shot);
    fflush(stdout);
    SDL_FreeSurface(s);
    selector_shot[0] = 0;
}
} // namespace
