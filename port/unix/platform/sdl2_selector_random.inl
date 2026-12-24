// The Randomizer's pages in the game selector. Included by sdl2_selector.inl.
namespace {
/* PAGE_RANDOM: New adventure, Enter a code, the adventures so far, Back, the guide */
enum { RANDOM_NEW, RANDOM_ENTER, RANDOM_SAVED, RANDOM_VIEW = 4 };
/* PAGE_RANDOM_NEW: tabs on the left, then the rows of the open one beside them */
enum { TAB_ADVENTURE, TAB_ITEMS, TAB_ENEMIES, TAB_PARTY, TAB_WORLD, TAB_SURPRISE, TAB_START, TAB_BACK, TAB_GUIDE, TAB_ROWS };
/* What a row changes: a RandomizerKind or one of these */
enum { NEW_ALL = RANDOM_KINDS, NEW_GAME, NEW_MODE, NEW_SETUP, NEW_SAVE, NEW_CHARACTERS };
constexpr struct {
    const char *name;
    int count;
    int rows[6];
} random_tabs[TAB_SURPRISE] = {
    {"Adventure", 4, {NEW_GAME, NEW_MODE, NEW_SETUP, NEW_SAVE}},
    {"Items", 6, {NEW_ALL, RANDOM_PRESENTS, RANDOM_SHOPS, RANDOM_PRICES, RANDOM_DROPS, RANDOM_START}},
    {"Enemies", 4, {NEW_ALL, RANDOM_ENEMIES, RANDOM_STRENGTH, RANDOM_REWARDS}},
    {"Party", 5, {NEW_ALL, RANDOM_GROWTH, RANDOM_PSI, RANDOM_PARTY, NEW_CHARACTERS}},
    {"World", 5, {NEW_ALL, RANDOM_PEOPLE, RANDOM_COLORS, RANDOM_BACKGROUNDS, RANDOM_MUSIC}},
};
enum { VALUE_WIDTH = 94 }; /* the value of a row, with an arrow at each end */
/* PAGE_RANDOM_CODE: one row for each letter, then these */
/* PAGE_RANDOM_PARTY: Ness, Paula, Jeff and Poo, then these. Android keeps the
 * folder for more characters where no other app can reach it. */
#ifdef SV_ANDROID_MENU
enum { PARTY_FOLDER = -1, PARTY_BACK = CHARACTER_HEROES, PARTY_ROWS };
#else
enum { PARTY_FOLDER = CHARACTER_HEROES, PARTY_BACK, PARTY_ROWS };
#endif
enum { CODE_LETTERS = RANDOMIZER_LETTERS, CODE_START = CODE_LETTERS, CODE_BACK, CODE_ROWS };

struct RandomPages {
    char saved[200][RANDOMIZER_CODE_SIZE] = {};
    int count = 0, top = 0;     /* adventures so far, and the first one in view */
    bool both = false;    /* Redux can be picked too */
    bool allowed = false; /* not when the launch names its own files */
    RandomizerOptions next = {};
    int tab = TAB_ADVENTURE; /* the open one on PAGE_RANDOM_NEW */
    uint8_t mine[RANDOM_KINDS] = {}, custom[RANDOM_KINDS] = {}; /* the saved setup, and one that has no name */
    bool has_mine = false, has_custom = false;
    CharacterPicks picks = {}; /* who the four look like */
    int hero = 0;              /* the one to pick somebody for */
    int from = 0;              /* the row of PAGE_RANDOM_NEW that opened PAGE_RANDOM_PARTY */
    char typed[CODE_LETTERS + 1] = "            ";
    char start[RANDOMIZER_CODE_SIZE] = ""; /* the adventure to play */
} randoms;

int random_view() { return SDL_min(randoms.count, (int)RANDOM_VIEW); }
/* The adventure on a row of PAGE_RANDOM, or NULL */
const char *random_saved(int row) {
    row -= RANDOM_SAVED;
    return row >= 0 && row < random_view() ? randoms.saved[randoms.top + row] : nullptr;
}

int random_rows(int page) {
    return page == PAGE_RANDOM ? RANDOM_SAVED + random_view() + 2 :
           page == PAGE_RANDOM_NEW ? TAB_ROWS + random_tabs[randoms.tab].count :
           page == PAGE_RANDOM_PARTY ? (int)PARTY_ROWS : (int)CODE_ROWS;
}

/* The question mark at the bottom left */
constexpr SDL_Rect guide_spot = {5, 196, 26, 26};

SDL_Rect random_item(int page, int row) {
    if (page == PAGE_RANDOM) {
        if (row == random_rows(page) - 1) return guide_spot;
        /* Gaps set the adventures and Back apart */
        const int gaps = (row >= RANDOM_SAVED && randoms.count) + (row >= RANDOM_SAVED + random_view());
        return {36, 46 + 16*row + 5*gaps, 184, 16};
    }
    if (page == PAGE_RANDOM_NEW) {
        if (row == TAB_GUIDE) return guide_spot;
        /* A gap sets the ones that open no tab apart */
        if (row < TAB_ROWS) return {10, 39 + 16*row + 4*(row >= TAB_SURPRISE), 66, 16};
        return {84, 42 + 19*(row - TAB_ROWS), 162, 18};
    }
    if (page == PAGE_RANDOM_PARTY) {
        if (row < CHARACTER_HEROES) return {38, 41 + 26*row, 180, 26};
        return row == PARTY_FOLDER ? SDL_Rect{38, 152, 120, 16} : SDL_Rect{170, 152, 48, 16};
    }
    if (row < CODE_LETTERS) return {24 + 16*row + 8*(row/4), 78, 16, 48};
    return {row == CODE_START ? 66 : 142, 144, 48, 20};
}

const char *random_way_name(int cave) {
    static const char *const names[CAVE_LENGTHS] = {"Story", "Short cave", "Medium cave", "Long cave"};
    return names[cave];
}

/* How many kinds have each style */
void random_tally(const RandomizerOptions &o, int out[RANDOM_STYLES]) {
    for (int i = 0; i < RANDOM_STYLES; ++i) out[i] = 0;
    for (uint8_t style : o.style) ++out[style];
}
bool random_any(const RandomizerOptions &o) {
    int tally[RANDOM_STYLES];
    random_tally(o, tally);
    return tally[RANDOM_OFF] < RANDOM_KINDS;
}
/* What a row of PAGE_RANDOM_NEW changes, or -1 for a tab */
int random_setting(int row) {
    const int setting = row < TAB_ROWS ? -1 : random_tabs[randoms.tab].rows[row - TAB_ROWS];
    /* With nothing shuffled there is no mix to save, and only characters to pick */
    return setting == NEW_SAVE && !random_any(randoms.next) ? (int)NEW_CHARACTERS : setting;
}
/* The style of every kind, or -1 */
int random_all(const RandomizerOptions &o) {
    int tally[RANDOM_STYLES];
    random_tally(o, tally);
    return tally[o.style[0]] == RANDOM_KINDS ? o.style[0] : -1;
}
const char *random_style_name(int style) {
    static const char *const names[] = {"Off", "Light", "Fair", "Chaos"};
    return style < 0 ? "Mixed" : names[style];
}

/* The kinds of the open tab: their style when they share one, or -1 */
int random_tab_style() {
    const auto &tab = random_tabs[randoms.tab];
    const int style = randoms.next.style[tab.rows[1]];
    for (int i = 2; i < tab.count && tab.rows[i] < NEW_ALL; ++i)
        if (randoms.next.style[tab.rows[i]] != style) return -1;
    return style;
}

/* Ready-made setups: everything in one style, or only some kinds and fair */
constexpr struct {
    const char *name, *help;
    int style;
    uint32_t kinds;
} random_setups[] = {
    {"Classic", "Presents, shops, drops and enemies", RANDOM_FAIR,
     1u << RANDOM_PRESENTS | 1u << RANDOM_SHOPS | 1u << RANDOM_DROPS | 1u << RANDOM_ENEMIES},
    {"Characters only", "The usual game. Pick them one row down", RANDOM_OFF, 0},
    {"Light", "A little of everything", RANDOM_LIGHT, ~0u},
    {"Fair", "Everything, but nothing too wild", RANDOM_FAIR, ~0u},
    {"Chaos", "Everything, as wild as it gets", RANDOM_CHAOS, ~0u},
    {"Items only", "Everything about items, the rest stays", RANDOM_FAIR,
     1u << RANDOM_PRESENTS | 1u << RANDOM_SHOPS | 1u << RANDOM_PRICES | 1u << RANDOM_DROPS | 1u << RANDOM_START},
    {"Looks only", "New looks and music, plays as usual", RANDOM_FAIR,
     1u << RANDOM_PARTY | 1u << RANDOM_PEOPLE | 1u << RANDOM_COLORS | 1u << RANDOM_BACKGROUNDS | 1u << RANDOM_MUSIC},
};
/* After those come the saved one and the one without a name */
enum { SETUP_MINE = IM_ARRAYSIZE(random_setups), SETUP_CUSTOM, SETUPS };

/* The styles of a setup. False if there is none yet. */
bool random_setup_styles(int setup, uint8_t out[RANDOM_KINDS]) {
    if (setup >= SETUP_MINE) {
        SDL_memcpy(out, setup == SETUP_MINE ? randoms.mine : randoms.custom, RANDOM_KINDS);
        return setup == SETUP_MINE ? randoms.has_mine : randoms.has_custom;
    }
    for (int i = 0; i < RANDOM_KINDS; ++i)
        out[i] = (uint8_t)(random_setups[setup].kinds >> i & 1 ? random_setups[setup].style : RANDOM_OFF);
    return true;
}
/* The setup that is picked now */
int random_setup() {
    uint8_t styles[RANDOM_KINDS];
    for (int i = 0; i < SETUP_CUSTOM; ++i)
        if (random_setup_styles(i, styles) && !SDL_memcmp(styles, randoms.next.style, sizeof(styles))) return i;
    return SETUP_CUSTOM;
}
bool random_is_mine() {
    return randoms.has_mine && !SDL_memcmp(randoms.mine, randoms.next.style, sizeof(randoms.mine));
}

/* The saved setup is kept as a code, for the original game and seed 0 */
void random_load_mine() {
    char code[RANDOMIZER_CODE_SIZE] = "";
    RandomizerOptions o;
    if (SDL_RWops *file = profile_shared_file("randomizer-setup.txt", "rb")) {
        SDL_RWread(file, code, 1, sizeof(code) - 1);
        SDL_RWclose(file);
    }
    randoms.has_mine = randomizer_parse(code, &o);
    if (randoms.has_mine) SDL_memcpy(randoms.mine, o.style, sizeof(o.style));
}
bool random_save_mine() {
    char code[RANDOMIZER_CODE_SIZE];
    RandomizerOptions o = randoms.next;
    o.seed = 0;
    o.cave = CAVE_NONE;
    o.redux = false;
    randomizer_code(&o, code);
    SDL_RWops *file = profile_shared_file("randomizer-setup.txt", "wb");
    if (!file) return false;
    const bool written = SDL_RWwrite(file, code, 1, SDL_strlen(code)) == SDL_strlen(code);
    if (SDL_RWclose(file) || !written) return false;
    SDL_memcpy(randoms.mine, o.style, sizeof(o.style));
    return randoms.has_mine = true;
}

/* How many of the four look like somebody else */
int random_picked() {
    int count = 0;
    for (int i = 0; i < CHARACTER_HEROES; ++i) count += randoms.picks.name[i][0] != 0;
    return count;
}
/* What PAGE_SPRITES shows for them: the hero, somebody random, then all there are */
enum { PICK_OWN, PICK_RANDOM, PICK_FIRST };
int random_pick(int hero) {
    const char *name = randoms.picks.name[hero];
    const int found = characters_find(name);
    return !SDL_strcmp(name, CHARACTER_RANDOM) ? (int)PICK_RANDOM : found < 0 ? (int)PICK_OWN : PICK_FIRST + found;
}
const char *random_pick_name(int pick) {
    static char caption[CHARACTER_NAME * 2];
    if (pick < PICK_FIRST) return pick == PICK_OWN ? "No change" : "Random";
    characters_caption(characters_name(pick - PICK_FIRST), caption, sizeof(caption));
    return caption;
}

/* Whether there is anything to start: the usual story with nothing changed is no adventure */
bool random_ready() { return randoms.next.cave || random_any(randoms.next) || random_picked(); }

/* The next or previous value of a row. False if it has no other. */
bool random_change(int setting, int by) {
    RandomizerOptions &o = randoms.next;
    auto turn = [&](int now, int count) { return (uint8_t)((now + by + count) % count); };
    if (setting == NEW_SAVE) return random_save_mine();
    if (setting == NEW_GAME) {
        o.redux = randoms.both && !o.redux;
        return randoms.both;
    }
    if (setting == NEW_MODE) {
        o.cave = turn(o.cave, CAVE_LENGTHS);
    } else if (setting == NEW_SETUP) {
        int setup = random_setup();
        if (setup == SETUP_CUSTOM) {
            SDL_memcpy(randoms.custom, o.style, sizeof(o.style));
            randoms.has_custom = true;
        }
        do setup = turn(setup, SETUPS);
        while (!random_setup_styles(setup, o.style));
    } else if (setting == NEW_ALL) {
        const int now = random_tab_style();
        const uint8_t style = now < 0 ? (uint8_t)RANDOM_FAIR : turn(now, RANDOM_STYLES);
        const auto &tab = random_tabs[randoms.tab];
        for (int i = 1; i < tab.count && tab.rows[i] < NEW_ALL; ++i) o.style[tab.rows[i]] = style;
    } else {
        o.style[setting] = turn(o.style[setting], RANDOM_STYLES);
    }
    return true;
}

/* A style for everything by chance, and somebody random for those of the four who
 * have nobody picked. The game and the mode stay. */
void random_surprise() {
    static Uint64 state;
    state += SDL_GetPerformanceCounter();
    do {
        for (uint8_t &style : randoms.next.style) {
            state = state * 6364136223846793005u + 1442695040888963407u;
            style = (uint8_t)(state >> 62);
        }
    } while (!random_any(randoms.next));
    for (auto &name : randoms.picks.name)
        if (!name[0]) SDL_strlcpy(name, CHARACTER_RANDOM, sizeof(name));
    characters_save(&randoms.picks);
}

const char *random_setting_name(int setting) {
    static const char *const names[] = {"All of these", "Game", "Mode", "Setup", "Save as my setup", "Characters"};
    return setting < NEW_ALL ? randomizer_kind_name((RandomizerKind)setting) : names[setting - NEW_ALL];
}
const char *random_setting_value(int setting) {
    const int setup = random_setup();
    switch (setting) {
    case NEW_ALL: return random_style_name(random_tab_style());
    case NEW_GAME: return randoms.next.redux ? "Redux" : "EarthBound";
    case NEW_MODE: return random_way_name(randoms.next.cave);
    case NEW_SETUP: return setup == SETUP_CUSTOM ? "Custom" : setup == SETUP_MINE ? "My setup" : random_setups[setup].name;
    case NEW_CHARACTERS: {
        static char value[16];
        if (!random_picked()) return "Pick";
        SDL_snprintf(value, sizeof(value), "%d of 4", random_picked());
        return value;
    }
    case NEW_SAVE: return random_is_mine() ? "Saved" : "";
    default: return random_style_name(randoms.next.style[setting]);
    }
}

/* "Long cave, 4 fair, 2 chaos, 9 off" */
void random_describe(const RandomizerOptions &o, char *out, size_t size) {
    static const char *const names[] = {"off", "light", "fair", "chaos"};
    const int all = random_all(o);
    if (o.cave) {
        SDL_snprintf(out, size, "%s%s", random_way_name(o.cave), all == RANDOM_OFF ? "" : ", ");
        if (all == RANDOM_OFF) return;
        const size_t used = SDL_strlen(out);
        out += used;
        size -= used;
    }
    if (all == RANDOM_OFF) {
        SDL_strlcpy(out, "Nothing is shuffled", size);
        return;
    }
    if (all >= 0) {
        SDL_snprintf(out, size, o.cave ? "everything: %s" : "Everything: %s", names[all]);
        return;
    }
    int tally[RANDOM_STYLES];
    random_tally(o, tally);
    const int order[] = {RANDOM_LIGHT, RANDOM_FAIR, RANDOM_CHAOS, RANDOM_OFF};
    out[0] = 0;
    for (int style : order) {
        if (!tally[style]) continue;
        const size_t used = SDL_strlen(out);
        SDL_snprintf(out + used, size - used, "%s%d %s", used ? ", " : "", tally[style], names[style]);
    }
}

/* What a kind is, and what each style but off does to it */
const char *random_kind_help(int kind, int style) {
    static const char *const help[RANDOM_KINDS][RANDOM_STYLES] = {
        {"What presents and trash cans hold", "One in three trades places with a similar one", "Presents hold things of similar worth", "Any present can hold anything"},
        {"What shops sell", "One thing in three changes, for a similar one", "Shops sell things of similar worth", "Any shop can sell anything"},
        {"What things cost", "Up or down by a tenth or so", "Up or down by a third or so", "From a third to three times the price"},
        {"What enemies leave behind", "One in three drops something similar", "Enemies drop things of similar worth", "Any enemy can drop anything"},
        {"What Ness has at the start", "One cheap thing and a little money", "Three cheap things and some money", "Three of anything, and up to $999"},
        {"Which enemies you meet where", "One group in three trades with a similar one", "Enemies of similar strength trade places", "Weaker and stronger ones trade too"},
        {"HP, offense, defense and speed", "Up or down by a tenth", "Up or down by a fifth or so", "From half to double, bosses too"},
        {"What you win in battle", "Up or down by a tenth or so", "Up or down by a third or so", "From a third to three times as much"},
        {"Which stats grow the fastest", "Each a tiny bit faster or slower", "Each a bit faster or slower", "Everyone's stats trade places"},
        {"When PSI is learned", "Some of it a little earlier or later", "Similar levels trade, alpha before beta", "Any of their PSI at any of their levels"},
        {"Who the four look like", "Two of them look like someone else", "Four people from around the world", "People, or even enemies"},
        {"Who everyone else looks like", "One in three trades looks", "People trade looks", "People and enemies trade looks"},
        {"The colors of enemies in battle", "One in three trades colors", "Enemies trade colors, bosses don't", "Bosses trade colors too"},
        {"What battles look like", "One background in three changes", "Backgrounds trade places, not the bosses'", "Bosses' backgrounds trade too"},
        {"What plays in places and battles", "One song in three changes", "Towns trade songs, and so do battles", "Battle songs in towns, and town songs in battles"},
    };
    return help[kind][style];
}

/* The two lines under PAGE_RANDOM_NEW: what the row is, and what its value does */
void random_new_help(int row, char out[2][64]) {
    static const char *const groups[TAB_ROWS][2] = {
        {"Which game, and how it is played", "Pick a setup here, or change the other tabs"},
        {"What you find, buy and win", ""}, {"Who you fight, and how hard it is", ""},
        {"How the four grow, and who they look like", ""}, {"People, colors, battles and music", ""}, {"", ""}, {"", ""}, {"", ""}, {"What all of this means", ""}};
    static const char *const modes[CAVE_LENGTHS] = {
        "The usual story, from the beginning", "3 floors of shuffled rooms, then Giygas",
        "6 floors of shuffled rooms, then Giygas", "9 floors of shuffled rooms, then Giygas"};
    const RandomizerOptions &o = randoms.next;
    const int setting = random_setting(row), setup = random_setup();
    const char *what, *how = "";
    if (row == TAB_START) {
        random_describe(o, out[1], sizeof(out[1]));
        SDL_strlcpy(out[0], o.cave ? "Every cave can be finished" :
                    !random_ready() ? "Pick your characters first" :
                    random_any(o) ? "The story can always be finished" : "The usual game, with your characters", sizeof(out[0]));
        return;
    }
    if (row == TAB_SURPRISE) {
        SDL_strlcpy(out[0], "A random mix of settings and characters", sizeof(out[0]));
        random_describe(o, out[1], sizeof(out[1]));
        return;
    }
    if (setting < 0) {
        what = groups[row][0];
        how = groups[row][1];
    } else if (setting < NEW_ALL) {
        what = random_kind_help(setting, RANDOM_OFF);
        how = o.style[setting] ? random_kind_help(setting, o.style[setting]) : "Stays as it is";
    } else if (setting == NEW_ALL) {
        what = "Changes every one on this page";
    } else if (setting == NEW_GAME) {
        what = "Which game to shuffle";
        how = randoms.both ? "" : "Redux isn't set up yet";
    } else if (setting == NEW_MODE) {
        what = o.cave ? "The Ancient Cave: one long maze, no story" : "The whole adventure, or the Ancient Cave";
        how = modes[o.cave];
    } else if (setting == NEW_SETUP) {
        what = "Changes all the other tabs at once";
        how = setup == SETUP_CUSTOM ? "Your own mix" : setup == SETUP_MINE ? "The one you saved" : random_setups[setup].help;
    } else if (setting == NEW_CHARACTERS) {
        what = "Pick who the four look like";
        how = "Hundreds to pick from, by eb-randomizer's artists";
    } else {
        what = "Keeps what the other tabs say for next time";
        how = randoms.has_mine && !random_is_mine() ? "Replaces the one you saved before" : "Find it under Setup";
    }
    SDL_strlcpy(out[0], what, sizeof(out[0]));
    SDL_strlcpy(out[1], how, sizeof(out[1]));
}

/* The two lines under PAGE_RANDOM_PARTY */
void random_party_help(int row, char out[2][64]) {
    const char *what = "", *how = "";
    if (row == PARTY_BACK) {
    } else if (row == PARTY_FOLDER) {
        what = "Opens the folder for characters of your own";
        how = "A folder of pictures for each one, or many";
    } else if (!characters_count()) {
        what = "The characters are missing";
        how = "characters.zip belongs next to the game";
    } else {
        SDL_snprintf(out[0], sizeof(out[0]), "%d characters to pick from", characters_count());
        SDL_strlcpy(out[1], random_pick(row) == PICK_OWN && randoms.next.style[RANDOM_PARTY] ?
                    "No change: Party looks decides" : "For new adventures, saved ones keep theirs", sizeof(out[1]));
        return;
    }
    SDL_strlcpy(out[0], what, sizeof(out[0]));
    SDL_strlcpy(out[1], how, sizeof(out[1]));
}

/* What the letters say so far. NULL when they are a code this copy can play. */
const char *random_code_problem(bool redux_ready, RandomizerOptions *o) {
    if (SDL_strchr(randoms.typed, ' ')) return "Twelve letters and numbers";
    if (!randomizer_parse(randoms.typed, o)) return "There is a typo in this code";
    if (o->redux && !redux_ready) return "This one needs MaternalBound Redux";
    return nullptr;
}

/* The line under the page, for the marked row */
void random_status(int page, int row, bool redux_ready, char *out, size_t size) {
    RandomizerOptions o;
    const char *text = "";
    if (page == PAGE_RANDOM) {
        if (const char *code = random_saved(row)) {
            if (randomizer_parse(code, &o) && (redux_ready || !o.redux)) return random_describe(o, out, size);
            text = "This one needs MaternalBound Redux";
        } else {
            text = row == RANDOM_NEW ? "Shuffle the story, or explore the Ancient Cave" :
                   row == RANDOM_ENTER ? "Play the same adventure as a friend" :
                   row == random_rows(PAGE_RANDOM) - 1 ? "What all of this means" : "";
        }
    } else if (row != CODE_BACK) {
        text = random_code_problem(redux_ready, &o);
        if (!text) return random_describe(o, out, size);
    }
    SDL_strlcpy(out, text, size);
}

/* Change one letter, blank to 0 and round */
void random_turn(int at, int by) {
    static const char letters[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
    const char *now = randoms.typed[at] == ' ' ? nullptr : SDL_strchr(letters, randoms.typed[at]);
    randoms.typed[at] = letters[now ? (now - letters + by + 32) % 32 : by > 0 ? 0 : 31];
}

/* Type one letter. False for a key that is not part of a code. */
bool random_type(int *row, char c) {
    c = (char)SDL_toupper(c);
    c = c == 'O' ? '0' : c == 'I' || c == 'L' ? '1' : c;
    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) || c == 'U') return false;
    if (*row >= CODE_LETTERS) return true;
    randoms.typed[(*row)++] = c;
    return true;
}

void random_paste(int *row) {
    char *text = SDL_GetClipboardText();
    if (text && *text) {
        SDL_memset(randoms.typed, ' ', CODE_LETTERS);
        *row = 0;
        for (const char *c = text; *c && *row < CODE_LETTERS; ++c) random_type(row, *c);
    }
    SDL_free(text);
}

/* A key on the code page. False if it means what it does everywhere. */
bool random_key(int *row, SDL_Keycode key, Uint16 mod) {
    if (mod & (KMOD_CTRL | KMOD_GUI)) {
        if (key != SDLK_v) return false;
        random_paste(row);
        return true;
    }
    if (key == SDLK_BACKSPACE) {
        *row = SDL_min(*row, (int)CODE_LETTERS);
        if (*row && (*row == CODE_LETTERS || randoms.typed[*row] == ' ')) --*row;
        randoms.typed[*row] = ' ';
        return true;
    }
    return key > ' ' && key < 127 && random_type(row, (char)key);
}

/* Scroll the adventures so that moving off either end of them shows more.
 * True if that took the place of moving the mark. */
bool random_scroll(int row, int move) {
    const bool more = move > 0 ? row == RANDOM_SAVED + random_view() - 1 && randoms.top + random_view() < randoms.count
                               : move < 0 && row == RANDOM_SAVED && randoms.top > 0;
    if (more) randoms.top += move;
    return more;
}

void random_open(bool redux_ready) {
    randoms.both = redux_ready;
    randoms.next.redux = redux_ready && game_variant == GAME_REDUX;
    randoms.count = randomizer_list(randoms.saved, IM_ARRAYSIZE(randoms.saved));
    randoms.top = 0;
    /* Start from what was picked last time */
    static bool picked;
    if (picked) return;
    picked = true;
    RandomizerOptions last;
    random_load_mine();
    characters_load(&randoms.picks);
    if (randoms.count && randomizer_parse(randoms.saved[0], &last)) {
        SDL_memcpy(randoms.next.style, last.style, sizeof(last.style));
        randoms.next.cave = last.cave;
    } else random_setup_styles(0, randoms.next.style);
}
} // namespace

const char *menu_random_code(void) { return randoms.start[0] ? randoms.start : nullptr; }
