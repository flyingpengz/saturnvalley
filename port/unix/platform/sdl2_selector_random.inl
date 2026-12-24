// The Randomizer's pages in the game selector. Included by sdl2_selector.inl.
namespace {
/* PAGE_RANDOM: New adventure, Enter a code, the adventures so far, Back */
enum { RANDOM_NEW, RANDOM_ENTER, RANDOM_SAVED, RANDOM_VIEW = 4 };
/* PAGE_RANDOM_NEW: two columns with every kind and All of them, then one row with the rest */
enum { NEW_ALL = RANDOM_KINDS, NEW_GAME, NEW_CAVE, NEW_START, NEW_BACK, NEW_ROWS, NEW_LINES = (NEW_ALL + 1) / 2 };
static_assert(NEW_LINES * 2 == NEW_ALL + 1, "both columns are full");
/* PAGE_RANDOM_CODE: one row for each letter, then these */
enum { CODE_LETTERS = RANDOMIZER_LETTERS, CODE_START = CODE_LETTERS, CODE_BACK, CODE_ROWS };

struct RandomPages {
    char saved[200][RANDOMIZER_CODE_SIZE] = {};
    int count = 0, top = 0;     /* adventures so far, and the first one in view */
    bool both = false;    /* Redux can be picked too */
    bool allowed = false; /* not when the launch names its own files */
    RandomizerOptions next = {};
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
    return page == PAGE_RANDOM ? RANDOM_SAVED + random_view() + 1 : page == PAGE_RANDOM_NEW ? (int)NEW_ROWS : (int)CODE_ROWS;
}

SDL_Rect random_item(int page, int row) {
    if (page == PAGE_RANDOM) {
        /* Gaps set the adventures and Back apart */
        const int gaps = (row >= RANDOM_SAVED && randoms.count) + (row >= RANDOM_SAVED + random_view());
        return {36, 46 + 16*row + 5*gaps, 184, 16};
    }
    if (page == PAGE_RANDOM_NEW) {
        if (row < NEW_GAME) return {10 + 119*(row / NEW_LINES), 41 + 15*(row % NEW_LINES), 117, 15};
        const int x[] = {10, 76, 149, 198, 246};
        return {x[row - NEW_GAME], 164, x[row - NEW_GAME + 1] - x[row - NEW_GAME] - 1, 16};
    }
    if (row < CODE_LETTERS) return {24 + 16*row + 8*(row/4), 78, 16, 48};
    return {row == CODE_START ? 66 : 142, 144, 48, 20};
}

/* Where the arrows go on the page with two columns */
int random_step(int row, int move, int slide) {
    if (row >= NEW_GAME) {
        if (slide) return NEW_GAME + (row - NEW_GAME + slide + 4) % 4;
        if (!move) return row;
        const int column = row >= NEW_START ? NEW_LINES : 0;
        return column + (move < 0 ? NEW_LINES - 1 : 0);
    }
    if (slide) return (row + NEW_LINES) % (NEW_LINES * 2);
    const int line = row % NEW_LINES + move;
    if (line < 0 || line >= NEW_LINES) return row < NEW_LINES ? NEW_GAME : NEW_START;
    return row + move;
}

const char *random_way_name(int cave) {
    static const char *const names[CAVE_LENGTHS] = {"Story", "Short cave", "Medium cave", "Long cave"};
    return names[cave];
}

/* How many kinds have each style */
void random_tally(const RandomizerOptions &o, int out[RANDOM_STYLES]) {
    out[RANDOM_OFF] = out[RANDOM_FAIR] = out[RANDOM_CHAOS] = 0;
    for (uint8_t style : o.style) ++out[style];
}
bool random_any(const RandomizerOptions &o) {
    int tally[RANDOM_STYLES];
    random_tally(o, tally);
    return tally[RANDOM_OFF] < RANDOM_KINDS;
}
/* The style of every kind, or -1 */
int random_all(const RandomizerOptions &o) {
    int tally[RANDOM_STYLES];
    random_tally(o, tally);
    return tally[o.style[0]] == RANDOM_KINDS ? o.style[0] : -1;
}
const char *random_style_name(int style) {
    static const char *const names[] = {"Off", "Fair", "Chaos"};
    return style < 0 ? "Mixed" : names[style];
}

/* Off, fair, chaos and round, for one kind or for all of them */
void random_cycle(RandomizerOptions *o, int row) {
    const int now = row == NEW_ALL ? random_all(*o) : o->style[row];
    const uint8_t next = (uint8_t)((now + 1) % RANDOM_STYLES);
    if (row != NEW_ALL) o->style[row] = next;
    else SDL_memset(o->style, next, sizeof(o->style));
}

/* "Long cave, 4 fair, 2 chaos, 9 off" */
void random_describe(const RandomizerOptions &o, char *out, size_t size) {
    const int all = random_all(o);
    if (o.cave) {
        SDL_snprintf(out, size, "%s%s", random_way_name(o.cave), all == RANDOM_OFF ? "" : ", ");
        if (all == RANDOM_OFF) return;
        const size_t used = SDL_strlen(out);
        out += used;
        size -= used;
    }
    if (all >= 0) {
        SDL_snprintf(out, size, o.cave ? "everything: %s" : "Everything: %s", all == RANDOM_CHAOS ? "chaos" : all ? "fair" : "off");
        return;
    }
    int tally[RANDOM_STYLES];
    random_tally(o, tally);
    const int order[] = {RANDOM_FAIR, RANDOM_CHAOS, RANDOM_OFF};
    const char *const names[] = {"off", "fair", "chaos"};
    out[0] = 0;
    for (int style : order) {
        if (!tally[style]) continue;
        const size_t used = SDL_strlen(out);
        SDL_snprintf(out + used, size - used, "%s%d %s", used ? ", " : "", tally[style], names[style]);
    }
}

/* What a kind is, and what each style does to it */
const char *random_kind_help(int kind, int style) {
    static const char *const help[RANDOM_KINDS][RANDOM_STYLES] = {
        {"What is inside presents and trash cans", "Presents hold things of similar worth", "Any present can hold anything"},
        {"What shops sell", "Shops sell things of similar worth", "Any shop can sell anything"},
        {"What things cost", "Prices go up or down a little", "From a third to three times the price"},
        {"What enemies leave behind", "Enemies drop things of similar worth", "Any enemy can drop anything"},
        {"What Ness has at the start", "Three cheap things and some money", "Three of anything, and up to $999"},
        {"Which enemies you meet where", "Enemies of similar strength trade places", "Weaker and stronger ones trade too"},
        {"HP, offense, defense and speed", "Up or down by a fifth or so", "From half to double, bosses too"},
        {"What you win in battle", "A bit more or a bit less", "From a third to three times as much"},
        {"Which stats grow the fastest", "Each a bit faster or slower", "Everyone's stats trade places"},
        {"When PSI is learned", "Similar levels trade, alpha before beta", "Any of their PSI at any of their levels"},
        {"Who the four look like", "Four people from around the world", "People, or even enemies"},
        {"Who everyone else looks like", "People trade looks", "People and enemies trade looks"},
        {"The colors of enemies in battle", "Enemies trade colors, bosses don't", "Bosses trade colors too"},
        {"What battles look like", "Backgrounds trade places, not the bosses'", "Bosses' backgrounds trade too"},
        {"What plays in places and battles", "Towns trade songs, and so do battles", "Battle songs in towns, and town songs in battles"},
    };
    return help[kind][style];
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
                   row == RANDOM_ENTER ? "Play the same adventure as a friend" : "";
        }
    } else if (page == PAGE_RANDOM_NEW) {
        static const char *const caves[CAVE_LENGTHS] = {
            "The usual story, from the beginning", "No story: 3 floors of shuffled rooms, then Giygas",
            "No story: 6 floors of shuffled rooms, then Giygas", "No story: 9 floors of shuffled rooms, then Giygas"};
        text = row < NEW_ALL ? random_kind_help(row, randoms.next.style[row]) :
               row == NEW_ALL ? "Change every one at once" :
               row == NEW_GAME ? randoms.both ? "Which game to shuffle" : "Redux isn't set up yet" :
               row == NEW_CAVE ? caves[randoms.next.cave] :
               row != NEW_START ? "" :
               randoms.next.cave ? "Every cave can be finished" :
               random_any(randoms.next) ? "The story can always be finished" : "Turn something on first";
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
    const uint8_t usual[] = {RANDOM_PRESENTS, RANDOM_SHOPS, RANDOM_DROPS, RANDOM_ENEMIES};
    if (randoms.count && randomizer_parse(randoms.saved[0], &last)) {
        SDL_memcpy(randoms.next.style, last.style, sizeof(last.style));
        randoms.next.cave = last.cave;
    }
    else for (uint8_t kind : usual) randoms.next.style[kind] = RANDOM_FAIR;
}
} // namespace

const char *menu_random_code(void) { return randoms.start[0] ? randoms.start : nullptr; }
