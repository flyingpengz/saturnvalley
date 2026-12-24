// The Randomizer's guide, behind the question mark. Included by sdl2_selector.inl.
namespace {
/* PAGE_RANDOM_GUIDE: topics on the left, then Back. The two arrows under the
 * text are only for the mouse, left and right do the same. */
enum { GUIDE_BASICS, GUIDE_ADVENTURE, GUIDE_STYLES, GUIDE_ITEMS, GUIDE_ENEMIES, GUIDE_PARTY, GUIDE_WORLD, GUIDE_CODES,
       GUIDE_SPOILERS, GUIDE_BACK, GUIDE_BEFORE, GUIDE_NEXT, GUIDE_ROWS };
constexpr const char *guide_topics[GUIDE_BACK + 1] = {
    "Basics", "Adventure", "Styles", "Items", "Enemies", "Party", "World", "Codes", "Spoilers", "Back"};

struct GuidePage {
    const char *title;
    const char *text; /* a paragraph on each line, one with a * begins with a name and a colon */
};
constexpr GuidePage guide_basics[] = {
    {"What is this?", "The randomizer moves things around, so every adventure is a new one.\n"
     "You pick what is shuffled, and how much. Story items and the last battle stay as they are, "
     "so you can always finish."},
    {"Begin", "*New adventure: Pick your settings, then Start. Every Start is a new shuffle.\n"
     "*Surprise me: Picks the settings and characters for you.\n"
     "Your normal game is never touched."},
    {"Come back later", "Save in the game once, and the adventure is on the list in the Randomizer.\n"
     "Each one has its own saves and save states."},
};
constexpr GuidePage guide_adventure[] = {
    {"Game", "*EarthBound: The original.\n*Redux: MaternalBound Redux, with its new script and art."},
    {"Mode", "*Story: The usual story, from the beginning.\n"
     "*Ancient Cave: No story. All doors lead somewhere else, in one long maze."},
    {"Ancient Cave", "All four are there from the start. A boss waits at the end of each floor, "
     "and Giygas after the last one.\n"
     "*Short: 3 floors\n*Medium: 6 floors\n*Long: 9 floors"},
    {"Setup", "Changes everything in the other tabs at once. Start from one and change what you like.\n"
     "*Characters only: The usual game with new characters.\n"
     "*Save as my setup: Keeps your own mix for next time."},
};
constexpr GuidePage guide_styles[] = {
    {"How much?", "*Off: Stays as it is.\n*Light: A few small changes.\n*Fair: Things trade with similar ones.\n"
     "*Chaos: Anything goes. It can get very hard, or very easy."},
};
constexpr GuidePage guide_characters[] = {
    {"Characters", "Pick who Ness, Paula, Jeff and Poo look like, from hundreds of characters.\n"
     "*Random: Somebody new in each adventure."
#ifndef SV_ANDROID_MENU
     "\n*Add your own: Opens the folder for them."
#endif
    },
};
constexpr GuidePage guide_codes[] = {
    {"Codes", "Each adventure has a code. Pick Enter a code and type a friend's to play the same one.\n"
     "Yours is in F1, More.\n"
     "Characters you picked and mods are not part of it."},
};
constexpr GuidePage guide_spoilers[] = {
    {"Spoiler file", "A text file with everything that changed: what each present holds, what shops sell, who looks "
     "like whom, and the way through an Ancient Cave."},
    {"Open it",
#ifdef SV_ANDROID_MENU
     "While you play an adventure, open the menu and pick More, then Spoilers.\n"
#else
     "While you play an adventure, press F1 and pick More, then Spoilers.\n"
#endif
     "Leave it closed if you want to be surprised."},
};

struct RandomGuide {
    int topic = 0, page = 0;
    SelectorPage from = PAGE_RANDOM; /* where the question mark was */
} guide;

/* The tab of PAGE_RANDOM_NEW that a topic is about, or -1 */
int guide_tab() {
    return guide.topic >= GUIDE_ITEMS && guide.topic <= GUIDE_WORLD ? guide.topic - GUIDE_ITEMS + TAB_ITEMS : -1;
}
/* A tab's rows are All of these, its kinds and, for the party, Characters */
int guide_kinds() {
    return guide_tab() < 0 ? 0 : random_tabs[guide_tab()].count - 1 - (guide.topic == GUIDE_PARTY);
}
int guide_pages() {
    switch (guide.topic) {
    case GUIDE_BASICS: return IM_ARRAYSIZE(guide_basics);
    case GUIDE_ADVENTURE: return IM_ARRAYSIZE(guide_adventure);
    case GUIDE_SPOILERS: return IM_ARRAYSIZE(guide_spoilers);
    case GUIDE_STYLES: case GUIDE_CODES: return 1;
    default: return guide_kinds() + (guide.topic == GUIDE_PARTY);
    }
}
/* The open page. A kind's is made of what PAGE_RANDOM_NEW says about it. */
GuidePage guide_page() {
    if (guide.page < guide_kinds()) {
        static char text[400];
        const int kind = random_tabs[guide_tab()].rows[1 + guide.page];
        SDL_snprintf(text, sizeof(text), "%s.\n*Light: %s.\n*Fair: %s.\n*Chaos: %s.", random_kind_help(kind, RANDOM_OFF),
                     random_kind_help(kind, RANDOM_LIGHT), random_kind_help(kind, RANDOM_FAIR), random_kind_help(kind, RANDOM_CHAOS));
        return {randomizer_kind_name((RandomizerKind)kind), text};
    }
    switch (guide.topic) {
    case GUIDE_BASICS: return guide_basics[guide.page];
    case GUIDE_ADVENTURE: return guide_adventure[guide.page];
    case GUIDE_STYLES: return guide_styles[0];
    case GUIDE_CODES: return guide_codes[0];
    case GUIDE_SPOILERS: return guide_spoilers[guide.page];
    default: return guide_characters[0];
    }
}

void guide_open(SelectorPage from) {
    guide.topic = guide.page = 0;
    guide.from = from;
}
/* Another page of the topic, round. False if it has only one. */
bool guide_turn(int by) {
    const int pages = guide_pages();
    guide.page = (guide.page + by + pages) % pages;
    return pages > 1;
}
/* Its row on the page it was opened from */
int guide_mark(SelectorPage page) { return page == PAGE_RANDOM_NEW ? (int)TAB_GUIDE : random_rows(PAGE_RANDOM) - 1; }

SDL_Rect guide_item(int row) {
    if (row == GUIDE_BEFORE) return {88, 181, 30, 16};
    if (row == GUIDE_NEXT) return {212, 181, 30, 16};
    return {10, 39 + 16*row + 3*(row == GUIDE_BACK), 66, 16};
}
} // namespace
