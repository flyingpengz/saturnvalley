// The Randomizer's pages in the game selector. Included by sdl2_selector.inl.
namespace {
/* PAGE_RANDOM: New adventure, Enter a code, the adventures so far, Back */
enum { RANDOM_NEW, RANDOM_ENTER, RANDOM_SAVED, RANDOM_VIEW = 4 };
/* PAGE_RANDOM_NEW. Without Redux, Game is left out and the rest moves up. */
enum { NEW_GAME, NEW_PRESENTS, NEW_SHOPS, NEW_DROPS, NEW_ENEMIES, NEW_STYLE, NEW_START, NEW_BACK, NEW_ROWS };
/* PAGE_RANDOM_CODE: one row for each letter, then these */
enum { CODE_LETTERS = RANDOMIZER_CODE_SIZE - 2, CODE_START = CODE_LETTERS, CODE_BACK, CODE_ROWS };

struct RandomPages {
    char saved[200][RANDOMIZER_CODE_SIZE] = {};
    int count = 0, top = 0;     /* adventures so far, and the first one in view */
    bool both = false;    /* Redux can be picked too */
    bool allowed = false; /* not when the launch names its own files */
    RandomizerOptions next = {0, true, true, true, true, false, false};
    char typed[CODE_LETTERS + 1] = "        ";
    char start[RANDOMIZER_CODE_SIZE] = ""; /* the adventure to play */
} randoms;

int random_view() { return SDL_min(randoms.count, (int)RANDOM_VIEW); }
/* The adventure on a row of PAGE_RANDOM, or NULL */
const char *random_saved(int row) {
    row -= RANDOM_SAVED;
    return row >= 0 && row < random_view() ? randoms.saved[randoms.top + row] : nullptr;
}
int random_new_row(int row) { return row + !randoms.both; }

int random_rows(int page) {
    return page == PAGE_RANDOM ? RANDOM_SAVED + random_view() + 1 : page == PAGE_RANDOM_NEW ? NEW_ROWS - !randoms.both : (int)CODE_ROWS;
}

SDL_Rect random_item(int page, int row) {
    if (page == PAGE_RANDOM) {
        /* Gaps set the adventures and Back apart */
        const int gaps = (row >= RANDOM_SAVED && randoms.count) + (row >= RANDOM_SAVED + random_view());
        return {44, 46 + 16*row + 5*gaps, 168, 16};
    }
    if (page == PAGE_RANDOM_NEW) return {44, 42 + 16*row + 4*(random_new_row(row) >= NEW_START), 168, 16};
    if (row < CODE_LETTERS) return {36 + 22*row + 8*(row >= CODE_LETTERS/2), 78, 22, 48};
    return {row == CODE_START ? 66 : 142, 144, 48, 20};
}

bool random_any(const RandomizerOptions &o) { return o.presents || o.shops || o.drops || o.enemies; }

/* "Presents, shops and drops. Fair" */
void random_describe(const RandomizerOptions &o, char *out, size_t size) {
    const bool on[] = {o.presents, o.shops, o.drops, o.enemies};
    int left = o.presents + o.shops + o.drops + o.enemies;
    out[0] = 0;
    if (left == 4) {
        SDL_strlcpy(out, "Everything shuffled", size);
    } else {
        const char *names[] = {"presents", "shops", "drops", "enemies"};
        for (int i = 0; i < 4; ++i) {
            if (!on[i]) continue;
            SDL_strlcat(out, names[i], size);
            if (--left) SDL_strlcat(out, left == 1 ? " and " : ", ", size);
        }
        out[0] = (char)SDL_toupper(out[0]);
    }
    SDL_strlcat(out, o.wild ? ". Anything goes" : ". Fair", size);
}

/* What the letters say so far. NULL when they are a code this copy can play. */
const char *random_code_problem(bool redux_ready, RandomizerOptions *o) {
    if (SDL_strchr(randoms.typed, ' ')) return "Eight letters and numbers";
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
            text = row == RANDOM_NEW ? "The same story, with things moved around" :
                   row == RANDOM_ENTER ? "Play the same adventure as a friend" : "";
        }
    } else if (page == PAGE_RANDOM_NEW) {
        switch (random_new_row(row)) {
        case NEW_GAME: text = "Which game to shuffle"; break;
        case NEW_PRESENTS: text = "What is inside presents and trash cans"; break;
        case NEW_SHOPS: text = "What shops sell. Prices stay the same"; break;
        case NEW_DROPS: text = "What enemies leave behind"; break;
        case NEW_ENEMIES: text = "Which enemies you meet where"; break;
        case NEW_STYLE: text = randoms.next.wild ? "Any item can turn up anywhere" : "Things trade places with similar things"; break;
        case NEW_START: text = random_any(randoms.next) ? "Bosses and story items stay put" : "Turn something on first"; break;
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
}
} // namespace

const char *menu_random_code(void) { return randoms.start[0] ? randoms.start : nullptr; }
