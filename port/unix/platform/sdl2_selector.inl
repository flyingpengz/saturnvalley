// Included by sdl2_menu.cpp to share the live menu font and window tiles.
namespace {
#ifdef __ANDROID__
constexpr bool setup_redux = true; /* choosing Redux without its data opens setup */
#else
constexpr bool setup_redux = false;
#endif
constexpr SettingId selector_options[] = {
    SETTING_REDUCE_SELECTOR_MOTION, SETTING_SELECTOR_CONTRAST,
    SETTING_STARTUP_JINGLE, SETTING_SELECTOR_SOUNDS
};

enum { ROW_EARTHBOUND, ROW_REDUX, ROW_EXTRA, ROW_COMPARE, ROW_MUSEUM, ROW_OPTIONS, ROW_QUIT,
       ROW_UPDATE, /* only when there is a new version */ };
/* Options opens with Remember my choice, then selector_options and Back */
enum { OPTION_REMEMBER, OPTION_FIRST };
enum SelectorPage { PAGE_MAIN, PAGE_OPTIONS, PAGE_COMPARE, PAGE_EXTRA, PAGE_RUSH, PAGE_RUSH_ONE, PAGE_RANDOM, PAGE_RANDOM_NEW, PAGE_RANDOM_CODE, PAGE_RANDOM_PARTY,
                    PAGE_RANDOM_GUIDE,
                    PAGE_MUSEUM, PAGE_SPRITES, PAGE_MUSIC, PAGE_ENEMY /* one of the enemy book */ };
/* The Museum's list has a row for each MuseumKind, then the game shown (only
 * with both games installed) and Back. */
enum { MUSEUM_ROW_GAME = MUSEUM_KINDS };
enum { SONG_ROWS = 8, MAX_CELLS = 24, WALK_STEPS = 6 /* a second */ };

/* The courses, a line with three more things, and the tabs on top with the rules */
enum { RUSH_ONE = BOSS_RUSH_COURSES, RUSH_GAME, RUSH_BACK, RUSH_TABS, RUSH_ROWS = RUSH_TABS + BOSS_RUSH_RULES };
/* The bosses in view, and Back */
enum { ONE_VIEW = 8, ONE_BACK = ONE_VIEW, ONE_ROWS };
/* Extra Modes: two cards and Back */
enum { EXTRA_RANDOM, EXTRA_RUSH, EXTRA_BACK, EXTRA_ROWS };

struct RushPage {
    BossRushRun run;  /* what the page shows; it has a course once that is to be played */
    BossRushRecords records;
    int boss, top;    /* the marked boss, and the first in view */
} rush;

struct RushBoss { char name[48]; MuseumPicture picture; };
RushBoss rush_bosses[2][BOSS_RUSH_BOSSES]; /* read when they are first shown */

void rush_show(bool redux) {
    rush.run.redux = redux;
    boss_rush_read_records(redux, &rush.records);
}

/* Mark a boss and keep it in view. Returns its row. */
int rush_mark(int boss) {
    rush.boss = SDL_clamp(boss, 0, BOSS_RUSH_BOSSES - 1);
    rush.top = SDL_clamp(rush.top, rush.boss - ONE_VIEW + 1, rush.boss);
    return rush.boss - rush.top;
}

struct Museum {
    bool both, redux;       /* both games can be shown; showing Redux */
    MuseumKind kind;        /* what PAGE_SPRITES shows */
    int pick[MUSEUM_ALL_KINDS]; /* the marked sprite or song */
    int top;                /* first row of sprites or songs in view */
    int playing;            /* song number, 0 for none */
    bool touched;           /* the selector's own music has to come back */
    float since;            /* when this sprite came up, for its turning */
} museum;

/* Battle art is bigger, so fewer fit on a page */
bool museum_battle_art() { return museum.kind == MUSEUM_ENEMIES || museum.kind == MUSEUM_BOOK; }
int museum_columns() { return museum_battle_art() ? 4 : 6; }
int museum_lines() { return museum_battle_art() ? 3 : 4; }

/* The song list has a heading above each group, on a row of its own */
int song_row(int song) { return song + museum_song_group(song) + 1; }
int song_at(int row) { /* -1 for a heading or past the end */
    for (int i = SDL_max(0, row - MUSEUM_SONG_GROUPS); i < museum_count(MUSEUM_MUSIC) && i < row; ++i)
        if (song_row(i) == row) return i;
    return -1;
}
/* Everything PAGE_SPRITES or PAGE_MUSIC can show */
int viewer_count();
/* Rows in the whole list, and in view */
int museum_rows() {
    const int count = viewer_count();
    return museum.kind == MUSEUM_MUSIC ? count + MUSEUM_SONG_GROUPS : (count + museum_columns() - 1) / museum_columns();
}
int museum_view() { return museum.kind == MUSEUM_MUSIC ? (int)SONG_ROWS : museum_lines(); }

/* The marked enemy of the book, if somebody beat it */
bool museum_marked_enemy(MuseumEnemy *out) {
    return museum.kind == MUSEUM_BOOK && museum_enemy(museum.pick[MUSEUM_BOOK], out) && out->beaten;
}

/* Overworld sprite groups, read from the player's pack */
enum { SPRITE_NESS = 1, SPRITE_PAULA = 2, SPRITE_MR_SATURN = 171, SPRITE_STARMAN = 303, SPRITE_NIGHTMARE = 293,
       SPRITE_QUESTION = 196 /* not in Redux */ };

bool random_page(SelectorPage page) { return page >= PAGE_RANDOM && page <= PAGE_RANDOM_GUIDE; }
} // namespace
#include "sdl2_selector_random.inl"
#include "sdl2_selector_guide.inl"
#ifdef SV_ISOLATED_TEST
#include "sdl2_selector_script.inl"
#endif
namespace {

int viewer_count() {
    return museum.kind == MUSEUM_CHARACTERS ? PICK_FIRST + characters_count() : museum_count(museum.kind);
}

/* The buttons under an enemy's page, for the mouse and touch */
enum { ENEMY_BEFORE, ENEMY_NEXT, ENEMY_BACK, ENEMY_ROWS };

struct SelectorLayout {
    int rows;
    SelectorPage page;
    float scale, left, top;
    SelectorLayout(float w, float h, SelectorPage page) : page(page) {
        rows = page == PAGE_OPTIONS ? OPTION_FIRST + IM_ARRAYSIZE(selector_options) + 1 : page == PAGE_COMPARE ? 1 :
               page == PAGE_EXTRA ? (int)EXTRA_ROWS : page == PAGE_RUSH ? (int)RUSH_ROWS : page == PAGE_RUSH_ONE ? (int)ONE_ROWS :
               page == PAGE_RANDOM_GUIDE ? (int)GUIDE_ROWS : random_page(page) ? random_rows(page) :
               page == PAGE_MUSEUM ? MUSEUM_ROW_GAME + 1 + museum.both : page == PAGE_SPRITES ? museum_columns() * museum_lines() + 1 :
               page == PAGE_MUSIC ? SONG_ROWS + 1 : page == PAGE_ENEMY ? (int)ENEMY_ROWS : ROW_QUIT + 1 + (update_available() != nullptr);
        scale = SDL_min(w / 256.f, h / 224.f);
        if (scale >= 1) scale = SDL_floorf(scale);
        /* The Museum is a step smaller where the window has room to spare */
        if (page >= PAGE_MUSEUM && scale >= 3) scale -= 1;
        scale = SDL_max(.1f, scale);
        left = SDL_floorf(w / 2 - 128 * scale);
        top = SDL_floorf(h / 2 - 112 * scale);
    }
    ImVec2 at(float x, float y) const { return ImVec2(left + x * scale, top + y * scale); }
    /* Three cards side by side, then one bar with everything else.
     * Options, the Museum and its songs are lists. */
    SDL_Rect item(int row) const {
        if (page == PAGE_OPTIONS) return {44, 62 + 18 * row, 168, 18};
        if (page == PAGE_EXTRA && row != EXTRA_BACK) return {8 + 124 * row, 48, 116, 100};
        if (page == PAGE_EXTRA) return {104, 154, 48, 20};
        if (page == PAGE_COMPARE) return {104, 192, 48, 20};
        if (page == PAGE_RUSH) {
            if (row >= RUSH_TABS) return {32 + 48 * (row - RUSH_TABS), 44, 48, 16};
            if (row < BOSS_RUSH_COURSES) return {36, 66 + 16 * row, 184, 16};
            return row == RUSH_ONE ? SDL_Rect{32, 153, 78, 16} : row == RUSH_GAME ? SDL_Rect{110, 153, 70, 16} : SDL_Rect{180, 153, 44, 16};
        }
        if (page == PAGE_RUSH_ONE && row < ONE_VIEW) return {12, 45 + 16 * row, 126, 16};
        if (page == PAGE_RUSH_ONE) return {104, 180, 48, 18};
        if (page == PAGE_RANDOM_GUIDE) return guide_item(row);
        if (random_page(page)) return random_item(page, row);
        /* Gaps set the pictures, the music, and the game and Back apart */
        if (page == PAGE_MUSEUM)
            return {52, 38 + 16 * row + 5 * ((row >= MUSEUM_MUSIC) + (row > MUSEUM_MUSIC)), 152, 16};
        if (page == PAGE_SPRITES && row < rows - 1) {
            const int w = 156 / museum_columns(), h = 120 / museum_lines();
            return {18 + row % museum_columns() * w, 46 + row / museum_columns() * h, w, h};
        }
        if (page == PAGE_MUSIC && row < SONG_ROWS) return {38, 46 + 16 * row, 174, 16};
        if (page == PAGE_ENEMY && row < ENEMY_BACK) return {row == ENEMY_NEXT ? 164 : 56, 200, 36, 20};
        if (page == PAGE_SPRITES || page == PAGE_MUSIC || page == PAGE_ENEMY) return {104, 200, 48, 20};
        switch (row) {
        case ROW_EARTHBOUND: case ROW_REDUX: case ROW_EXTRA: return {8 + 82 * row, 52, 76, 84};
        case ROW_UPDATE: return {48, 188, 160, 16};
        default: return {12 + 58 * (row - ROW_COMPARE), 145, 58, 18};
        }
    }
    int hit(float x, float y) const {
        x = (x - left) / scale;
        y = (y - top) / scale;
        for (int i = 0; i < rows; ++i) {
            SDL_Rect r = item(i);
            if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
        }
        return -1;
    }
};

/* The green of the shadow under a map sprite */
bool selector_shadow(ImVec4 c) { return c.y > c.x && c.y > c.z; }

/* Draws an overworld sprite from the player's own pack with its feet at
 * (x,y), in grid units. The sprite's green ground shadow is left out. */
void selector_sprite(ImDrawList *dl, const SelectorLayout &l, int id, float x, float y, int zoom,
                     bool flip = false, float light = 1, int step = 0) {
    OverworldPortrait sprite;
    if (!read_overworld_frame((uint16_t)id, 2, step, &sprite)) return;
    ImU32 palette[16] = {};
    for (int i = 1; i < 16; ++i) {
        ImVec4 c = bgr555_to_float(sprite.palette[i]);
        if (selector_shadow(c)) continue;
        palette[i] = ImGui::GetColorU32(ImVec4(c.x*light, c.y*light, c.z*light, 1));
    }
    x -= sprite.width * zoom / 2;
    y -= sprite.height * zoom;
    for (int v = 0; v < sprite.height; ++v) {
        for (int u = 0; u < sprite.width; ++u) {
            ImU32 ink = palette[sprite.indices[v][flip ? sprite.width-1-u : u] & 15];
            if (ink)
                dl->AddRectFilled(l.at(x+u*zoom, y+v*zoom), l.at(x+(u+1)*zoom, y+(v+1)*zoom), ink);
        }
    }
}

/* The bubble over somebody who is puzzled, from the player's own pack. Redux
 * has none, so there it is drawn. */
void selector_question(ImDrawList *dl, const SelectorLayout &l, float x, float y) {
    if (game_variant != GAME_REDUX) return selector_sprite(dl, l, SPRITE_QUESTION, x, y, 1);
    static const char *const art[] = {
        "    ########    ", "  ##oooooooo##  ", " #oooo????oooo# ", "#oooo??oo??oooo#", "#ooooooo???oooo#", "#oooooo??oooooo#",
        " #oooooooooooo# ", "  #oooo??oooo#  ", "   ##oooooo##   ", "     ###ooo#    ", "        #oo#    ", "       ###      "};
    for (int v = 0; v < IM_ARRAYSIZE(art); ++v)
        for (int u = 0; u < 16; ++u)
            if (art[v][u] != ' ')
                dl->AddRectFilled(l.at(x-8+u, y-14+v), l.at(x-7+u, y-13+v),
                                  art[v][u] == '#' ? IM_COL32(48,32,40,255) : art[v][u] == '?' ? IM_COL32(231,49,74,255) : IM_COL32_WHITE);
}

/* Height of a hill layer above the bottom of the window, in grid units.
 * x counts from the middle, so the valley keeps its shape at every width. */
int selector_hill(int layer, float x) {
    x = (x + layer * 9) * .01f;
    float valley = SDL_min(1.f, x * x * .35f);
    return (int)(layer == 0 ? 46 + 22 * valley + 7 * SDL_cosf(x * 4.3f)
               : layer == 1 ? 33 + 20 * valley + 5 * SDL_cosf(x * 5.1f + 2)
                            : 18 + 16 * valley + 3 * SDL_cosf(x * 6.7f + 4));
}

void selector_sky(ImDrawList *dl, const SelectorLayout &l, float t, float heat) {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float u = l.scale;
    auto blend = [&](ImVec4 cool, ImVec4 warm) { return mix(cool, warm, heat); };
    const ImVec4 high = blend(ImVec4(.035f,.035f,.125f,1), ImVec4(.085f,.03f,.11f,1));
    const ImVec4 middle = blend(ImVec4(.115f,.09f,.29f,1), ImVec4(.27f,.075f,.2f,1));
    const ImVec4 low = blend(ImVec4(.36f,.22f,.47f,1), ImVec4(.72f,.27f,.22f,1));
    for (float y = 0; y < size.y; y += 3*u) {
        float p = y / size.y;
        ImVec4 c = p < .5f ? mix(high, middle, p*2) : mix(middle, low, (p-.5f)*2);
        dl->AddRectFilled(ImVec2(0,y), ImVec2(size.x,y+3*u), ImGui::GetColorU32(c));
    }
    for (int i = 1; i < 90; ++i) {
        float x = SDL_floorf(size.x/u * ((i*73)%109)/109)*u;
        float y = SDL_floorf(size.y/u * .7f * ((i*i*17)%113)/113)*u;
        /* A star behind a page's text reads as a full stop */
        if (l.page >= PAGE_COMPARE && SDL_fabsf(x - size.x/2) < 112*u && y > l.top) continue;
        float shine = .5f + .5f*SDL_sinf(i*2.4f + t*1.3f);
        int alpha = 70 + (int)(150*shine);
        dl->AddRectFilled(ImVec2(x,y), ImVec2(x+u,y+u), IM_COL32(255,240,214,alpha));
        if (i % 9 == 0 && shine > .6f) {
            dl->AddRectFilled(ImVec2(x-u,y), ImVec2(x+2*u,y+u), IM_COL32(255,224,150,alpha/2));
            dl->AddRectFilled(ImVec2(x,y-u), ImVec2(x+u,y+2*u), IM_COL32(255,224,150,alpha/2));
        }
    }
    const float side = l.left / u; /* free grid units beside the menu */
    if (side >= 72) {
        /* Our own ringed planet, one run of equal pixels at a time */
        const ImU32 inks[] = {0, ImGui::GetColorU32(blend(ImVec4(.93f,.75f,.52f,1), ImVec4(1,.77f,.46f,1))),
                              ImGui::GetColorU32(blend(ImVec4(.78f,.54f,.51f,1), ImVec4(.92f,.53f,.36f,1))),
                              ImGui::GetColorU32(blend(ImVec4(.5f,.34f,.49f,1), ImVec4(.64f,.28f,.3f,1))),
                              ImGui::GetColorU32(blend(ImVec4(.99f,.89f,.67f,1), ImVec4(1,.88f,.62f,1)))};
        const float cx = 128 + 128 + SDL_floorf(side*.56f), cy = 40;
        for (int y = -18; y <= 18; ++y) {
            for (int x = -30, start = -30, ink = 0; x <= 31; ++x) {
                float tilt = y + x*.28f, ring = x*x/784.f + tilt*tilt/42.f;
                bool ball = x*x + y*y < 196, band = ring > .52f && ring < 1;
                int shade = (x+4)*(x+4) + (y+5)*(y+5);
                int next = x > 30 ? 0 : band && (tilt > 0 || !ball) ? 4
                         : ball ? (shade < 90 ? 1 : shade < 210 ? 2 : 3) : 0;
                if (next == ink) continue;
                if (ink) dl->AddRectFilled(l.at(cx+start,cy+y), l.at(cx+x,cy+y+1), inks[ink]);
                start = x;
                ink = next;
            }
        }
    }
    const ImVec4 hills[] = {blend(ImVec4(.2f,.14f,.36f,1), ImVec4(.38f,.12f,.2f,1)),
                            blend(ImVec4(.125f,.095f,.26f,1), ImVec4(.24f,.075f,.155f,1)),
                            blend(ImVec4(.06f,.05f,.15f,1), ImVec4(.125f,.04f,.1f,1))};
    const int half = (int)(size.x / u / 2) + 2;
    for (int layer = 0; layer < 3; ++layer) {
        const ImU32 fill = ImGui::GetColorU32(hills[layer]);
        const ImU32 edge = ImGui::GetColorU32(mix(hills[layer], low, .22f));
        for (int x = -half; x < half;) {
            int height = selector_hill(layer, x), end = x + 1;
            while (end < half && selector_hill(layer, end) == height) ++end;
            float a = l.left + (128+x)*u, b = l.left + (128+end)*u, y = size.y - height*u;
            dl->AddRectFilled(ImVec2(a,y), ImVec2(b,size.y), fill);
            dl->AddRectFilled(ImVec2(a,y), ImVec2(b,y+u), edge);
            x = end;
        }
        /* Neighbours on the middle hill, where the window has room for them */
        if (layer == 1 && side >= 40) {
            const float bottom = (size.y - l.top) / u;
            const int spots[] = {-(int)(128 + side*.5f), (int)(128 + side*.36f), (int)(128 + side*.36f) + 34};
            for (int i = 0; i < (side >= 90 ? 3 : 2); ++i) {
                float hop = SDL_max(0.f, SDL_sinf(t*1.1f + i*2.1f) - .8f) * 15;
                selector_sprite(dl, l, SPRITE_MR_SATURN, 128 + spots[i],
                                bottom - selector_hill(1, spots[i]) + 3 - SDL_roundf(hop), 1, i > 0, .82f);
            }
        }
    }
}

/* The view on a card: a clear day for EarthBound, dusk for Redux, night for the
 * extra modes, and a pink morning for the Randomizer. Our own art, like the valley. */
enum SelectorView { VIEW_DAY, VIEW_DUSK, VIEW_NIGHT, VIEW_SHUFFLE };

/* Who takes turns on the Randomizer's card */
int shuffle_cast[9];

/* Somebody new for it, out of all the game's own people and creatures that fit and show well */
void shuffle_deal() {
    static int able[512];
    static int count;
    static Uint64 state;
    static OverworldPortrait sprite;
    if (!count)
        for (int id = 1; id < IM_ARRAYSIZE(able); ++id) {
            const MuseumKind kind = museum_sprite_kind(id, game_variant == GAME_REDUX);
            if (kind > MUSEUM_CREATURES || (kind == MUSEUM_PARTY && id > 4 /* the four as they walk */) ||
                !read_overworld_frame((uint16_t)id, 2, 0, &sprite) || sprite.height != 24 || sprite.width != 16) continue;
            /* Not those with holes, such as angels: the scene would show through them */
            int seen = 0, holes = 0;
            for (int v = 0; v < sprite.height; ++v) {
                int last = -1;
                for (int u = 0; u < sprite.width; ++u) {
                    const int color = sprite.indices[v][u] & 15;
                    if (!color || selector_shadow(bgr555_to_float(sprite.palette[color]))) continue;
                    if (last >= 0) holes += u - last - 1;
                    last = u;
                    ++seen;
                }
            }
            if (seen > 120 && holes * 6 < seen) able[count++] = id;
        }
    state += SDL_GetPerformanceCounter();
    for (int i = 0; i < IM_ARRAYSIZE(shuffle_cast) && i < count; ++i) {
        state = state * 6364136223846793005u + 1442695040888963407u;
        std::swap(able[i], able[i + (int)((state >> 33) % (Uint64)(count - i))]);
        shuffle_cast[i] = able[i];
    }
}

void selector_view(ImDrawList *dl, const SelectorLayout &l, SDL_Rect r, SelectorView view, float light) {
    const bool dusk = view == VIEW_DUSK;
    auto color = [&](ImVec4 day, ImVec4 evening, ImVec4 night = ImVec4(), ImVec4 morning = ImVec4()) {
        const ImVec4 c = view == VIEW_SHUFFLE ? morning : view == VIEW_NIGHT ? night : dusk ? evening : day;
        return ImVec4(c.x*light, c.y*light, c.z*light, 1);
    };
    auto block = [&](int x, int y, int w, int h, ImVec4 c) {
        dl->AddRectFilled(l.at(r.x+x, r.y+y), l.at(r.x+x+w, r.y+y+h), ImGui::GetColorU32(c));
    };
    const ImVec4 high = color(ImVec4(.3f,.55f,.88f,1), ImVec4(.36f,.17f,.42f,1), ImVec4(.06f,.08f,.22f,1),
                              ImVec4(.52f,.42f,.82f,1));
    const ImVec4 low = color(ImVec4(.74f,.89f,.96f,1), ImVec4(.98f,.6f,.38f,1), ImVec4(.18f,.3f,.5f,1),
                             ImVec4(1,.76f,.8f,1));
    for (int y = 0; y < r.h; y += 4)
        block(0, y, r.w, SDL_min(4, r.h-y), mix(high, low, SDL_min(1.f, y / 40.f)));
    if (dusk) {
        const ImVec4 sun = color(ImVec4(), ImVec4(1,.86f,.55f,1));
        for (int y = -9; y <= 9; ++y) {
            const int half = (int)SDL_sqrtf(90.f - y*y);
            block(r.w-24-half, 30+y, half*2, 1, sun);
        }
    } else if (view == VIEW_NIGHT) {
        const ImVec4 star = color(ImVec4(), ImVec4(), ImVec4(1,.95f,.75f,1));
        for (int i = 1; i < 16; ++i) block((i*37) % (r.w-2) + 1, (i*i*11) % 30 + 2, 1, 1, star);
    } else {
        const ImVec4 cloud = color(ImVec4(.96f,.98f,1,1), ImVec4(), ImVec4(), ImVec4(1,.93f,.95f,1));
        const int clouds[][2] = {{6, 13}, {r.w-22, 8}};
        for (const auto &c : clouds) {
            block(c[0]+4, c[1], 9, 3, cloud);
            block(c[0], c[1]+3, 18, 3, cloud);
        }
    }
    const ImVec4 hills[] = {color(ImVec4(.42f,.7f,.52f,1), ImVec4(.6f,.28f,.38f,1), ImVec4(.13f,.24f,.36f,1), ImVec4(.36f,.72f,.7f,1)),
                            color(ImVec4(.3f,.58f,.36f,1), ImVec4(.36f,.16f,.32f,1), ImVec4(.08f,.16f,.27f,1), ImVec4(.22f,.56f,.58f,1))};
    for (int layer = 0; layer < 2; ++layer)
        for (int x = 0; x < r.w; ++x) {
            const int height = layer ? 13 + (int)(2.5f * SDL_cosf(x*.06f + view*2))
                                     : 23 + (int)(5 * SDL_cosf(x*.085f + 1 + view*3));
            block(x, r.h-height, 1, height, hills[layer]);
        }
    if (view == VIEW_SHUFFLE) return; /* no single spot to stand on */
    const ImVec4 shade = mix(hills[1], ImVec4(0,0,0,1), .3f);
    block(r.w/2-11, r.h-6, 22, 4, shade);
    block(r.w/2-14, r.h-5, 28, 2, shade);
}

/* What the bottom line explains: the device used last */
enum SelectorPrompt { PROMPT_KEYS, PROMPT_PAD, PROMPT_CLICK, PROMPT_TAP };

/* By MuseumKind */
constexpr const char *museum_labels[] = {"Party", "People", "Creatures", "Objects", "Battle art", "Enemy book", "Music"};

constexpr const char *hero_names[] = {"Ness", "Paula", "Jeff", "Poo"};

/* What Redux changes, from its README */
constexpr const char *selector_compare[][3] = {
    {"Story", "Original text", "New script"},
    {"Look", "Original art", "New sprites"},
    {"Running", "Optional, in F1", "Built in"},
    {"Battles", "Enemies only", "Party shows too"},
};

/* Museum pictures as textures: one for each cell and one for the big picture */
struct MuseumTexture {
    SDL_Texture *texture;
    int key, width, height;
} museum_textures[MAX_CELLS + 1];

void museum_forget_pictures() {
    for (MuseumTexture &t : museum_textures) {
        if (t.texture) SDL_DestroyTexture(t.texture);
        t = {};
    }
}

/* What PAGE_SPRITES shows for index, when it is there to pick somebody for randoms.hero */
bool random_picture(int index, int facing, int step, MuseumPicture *out) {
    if (index >= PICK_FIRST) return characters_picture(index - PICK_FIRST, facing, step, out);
    static OverworldPortrait own;
    if (index != PICK_OWN || !read_overworld_frame((uint16_t)(SPRITE_NESS + randoms.hero), facing, step, &own)) return false;
    out->width = own.width;
    out->height = own.height;
    for (int y = 0; y < own.height; ++y) SDL_memcpy(out->pixels + y*own.width, own.indices[y], own.width);
    SDL_memcpy(out->palette, own.palette, sizeof(out->palette));
    return true;
}

/* A medal on its ribbon, or a faint ring where one could be */
void selector_medal(ImDrawList *dl, const SelectorLayout &l, float x, float y, int medal) {
    static const ImU32 light[] = {0, IM_COL32(226,150,96,255), IM_COL32(226,232,244,255), IM_COL32(255,222,92,255)};
    static const ImU32 dark[] = {0, IM_COL32(140,74,40,255), IM_COL32(120,130,156,255), IM_COL32(190,122,20,255)};
    if (medal == MEDAL_NONE) {
        dl->AddCircle(l.at(x,y+2), 3.5f*l.scale, IM_COL32(150,140,190,130), 0, l.scale);
        return;
    }
    dl->AddQuadFilled(l.at(x-4,y-7), l.at(x-1,y-7), l.at(x+2,y), l.at(x-1,y), IM_COL32(214,60,72,255));
    dl->AddQuadFilled(l.at(x+1,y-7), l.at(x+4,y-7), l.at(x+1,y), l.at(x-2,y), IM_COL32(84,112,226,255));
    dl->AddCircleFilled(l.at(x,y+2), 5*l.scale, dark[medal]);
    dl->AddCircleFilled(l.at(x,y+2), 3.7f*l.scale, light[medal]);
}

/* One picture in the middle of a box. Small art keeps its size, or grows up to
 * zoom times; big art shrinks to fit. */
void museum_draw_picture(ImDrawList *dl, const SelectorLayout &l, int slot, int index, int facing, int step,
                         float x, float y, float w, float h, int zoom, ImU32 tint = IM_COL32_WHITE) {
    static MuseumPicture picture;
    static Uint32 pixels[128 * 128];
    MuseumTexture &t = museum_textures[slot];
    const int key = 1 + step + 2 * (facing + 4 * (museum.kind + MUSEUM_ALL_KINDS * index));
    if (t.key != key) {
        if (t.texture) SDL_DestroyTexture(t.texture);
        t = {};
        t.key = key;
        if (museum.kind == MUSEUM_BOSSES) picture = rush_bosses[rush.run.redux][index].picture;
        else if (!(museum.kind == MUSEUM_CHARACTERS ? random_picture(index, facing, step, &picture)
                                               : museum_picture(museum.kind, index, facing, step, &picture))) return;
        for (int i = 0; i < picture.width * picture.height; ++i) {
            const int color = picture.pixels[i];
            const ImVec4 c = bgr555_to_float(picture.palette[color]);
            pixels[i] = color ? 0xFF000000u | (Uint32)(c.x*255+.5f) << 16 | (Uint32)(c.y*255+.5f) << 8 |
                                (Uint32)(c.z*255+.5f) : 0;
        }
        t.width = picture.width;
        t.height = picture.height;
        t.texture = SDL_CreateTexture(menu_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, t.width, t.height);
        if (!t.texture) return;
        SDL_UpdateTexture(t.texture, nullptr, pixels, t.width * 4);
        SDL_SetTextureBlendMode(t.texture, SDL_BLENDMODE_BLEND);
    }
    if (!t.texture) return;
    float size = SDL_min(w / t.width, h / t.height);
    size = size >= 1 ? SDL_min((float)zoom, SDL_floorf(size)) : size;
    /* A whole number of screen pixels for each one of the art's, where it fits */
    const float dots = size * l.scale;
    if (dots >= 1) size = SDL_floorf(dots) / l.scale;
    platform_video_scale_mode(t.texture, dots >= 1 ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
    ImVec2 from = l.at(x + (w - t.width*size)/2, y + (h - t.height*size)/2);
    from = ImVec2(SDL_roundf(from.x), SDL_roundf(from.y));
    dl->AddImage((ImTextureID)(intptr_t)t.texture, from,
                 ImVec2(from.x + t.width*size*l.scale, from.y + t.height*size*l.scale),
                 ImVec2(0,0), ImVec2(1,1), tint);
}

void selector_draw(int row, bool remember, SelectorPage page, bool rejected, bool available, bool native,
                   SelectorPrompt prompt, PadStyle pad, bool audible, float t, float heat, float fade) {
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    ImVec2 size = ImGui::GetIO().DisplaySize;
    SelectorLayout l(size.x, size.y, page);
    const float u = l.scale;
    const bool contrast = settings_get(SETTING_SELECTOR_CONTRAST);
    const bool still = settings_get(SETTING_REDUCE_SELECTOR_MOTION);
    if (contrast)
        dl->AddRectFilled(ImVec2(0,0), size, IM_COL32_BLACK);
    else
        selector_sky(dl, l, t, heat);

    auto text_width = [&](const char *s, int height) {
        return ImGui::GetFont()->CalcTextSizeA(height*u, FLT_MAX, 0, s).x / u;
    };
    /* align: 0 left, .5 centre, 1 right */
    auto label = [&](const char *s, float x, float y, int height, ImU32 color, float align = .5f) {
        ImVec2 pos = l.at(x - text_width(s,height)*align, y);
        pos.x = SDL_roundf(pos.x);
        dl->AddText(ImGui::GetFont(), height*u, pos, color, s);
    };
    const MenuTheme theme = menu_theme();
    const ImU32 gold = IM_COL32(255,226,134,255);
    const ImU32 ink = contrast ? IM_COL32_WHITE : ImGui::GetColorU32(theme.light);
    const ImU32 quiet = contrast ? IM_COL32_WHITE : ImGui::GetColorU32(mix(theme.shadow, theme.light, .45f));
    const ImU32 picked = contrast ? IM_COL32_BLACK : gold;
    const ImU32 fill = contrast ? IM_COL32_WHITE :
        ImGui::GetColorU32(mix(ImVec4(.21f,.16f,.41f,1), ImVec4(.42f,.13f,.2f,1), heat));
    auto window = [&](float x, float y, float w, float h, float light) {
        if (contrast) dl->AddRect(l.at(x,y), l.at(x+w,y+h), IM_COL32_WHITE, 0.f, u);
        else draw_window_frame(dl, l.at(x,y), l.at(x+w,y+h), SDL_max(.5f,u/2), light);
    };
    auto highlight = [&](SDL_Rect r, int inset, ImU32 color) {
        dl->AddRectFilled(l.at(r.x+inset,r.y+inset), l.at(r.x+r.w-inset,r.y+r.h-inset), color, 2*u);
    };

    /* Logo: Mr. Saturn beside the title */
    const bool compare = page == PAGE_COMPARE;
    const bool viewer = page == PAGE_SPRITES || page == PAGE_MUSIC || page == PAGE_ENEMY;
    const bool plain = page >= PAGE_COMPARE; /* no Mr. Saturn beside the title */
    const bool random = random_page(page);
    const char *title = compare ? "What's the difference?" : page == PAGE_EXTRA ? "Extra Modes" : page == PAGE_RUSH ? "Boss rush" : page == PAGE_RUSH_ONE ? "Pick one boss" : random ? page == PAGE_RANDOM_NEW ? "New adventure" :
                        page == PAGE_RANDOM_CODE ? "Enter a code" :
                        page == PAGE_RANDOM_PARTY ? "Characters" : page == PAGE_RANDOM_GUIDE ? "Guide" : "Randomizer" : page == PAGE_MUSEUM ? "Museum" :
                        viewer ? museum.kind == MUSEUM_CHARACTERS ? hero_names[randoms.hero] : museum_labels[museum.kind] : "SaturnValley";
    const float title_w = text_width(title, 32);
    const float title_x = contrast || plain ? 128 - title_w/2 : 128 - title_w/2 + 18;
    const int title_y = page >= PAGE_RANDOM ? 5 : plain ? 8 : 13;
    if (!contrast) {
        const ImU32 outline = ImGui::GetColorU32(mix(ImVec4(.1f,.05f,.2f,1), ImVec4(.2f,.03f,.1f,1), heat));
        for (int dy = -1; dy <= 3; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                label(title, title_x+dx, title_y+dy, 32, outline, 0);
        if (!plain) selector_sprite(dl, l, SPRITE_MR_SATURN, title_x - 22, 45 + SDL_roundf(SDL_sinf(t*1.6f)), 2);
    }
    label(title, title_x, title_y, 32, contrast ? IM_COL32_WHITE : gold, 0);
    if (!contrast) {
        dl->PushClipRect(l.at(0,title_y+17), l.at(256,title_y+32), true);
        label(title, title_x, title_y, 32, IM_COL32(247,176,92,255), 0);
        dl->PopClipRect();
        float x = SDL_fmodf(t, 7.f)*130 - 50;
        if (t > 0 && x < 256) {
            dl->PushClipRect(l.at(x,title_y), l.at(x+9,title_y+32), true);
            label(title, title_x, title_y, 32, IM_COL32_WHITE, 0);
            dl->PopClipRect();
        }
    }

    const ImU32 arrow_light = contrast ? IM_COL32_BLACK : IM_COL32_WHITE;
    const ImU32 arrow_shadow = contrast ? IM_COL32_BLACK : IM_COL32(166,141,213,255);
    /* The art is outlined in near black, so it needs a lighter wall */
    const ImU32 museum_wall = (page == PAGE_RUSH_ONE ? rush.run.redux : museum.redux) ? IM_COL32(112,58,72,255) : IM_COL32(74,68,122,255);
    const char *status = "", *second = ""; /* a line below it */
    /* A picture with somebody in it, and a name under it. The picked card stands out and moves
     * (t stays 0 with reduced motion); with the cursor elsewhere all wait. */
    auto card = [&](int i, const char *name, SelectorView scene, int hero, bool usable, int cards) {
        const SDL_Rect r = l.item(i);
        const bool on = row == i;
        window(r.x, r.y, r.w, r.h, on ? 1 : row < cards ? .5f : .75f);
        if (on) highlight(r, 4, fill);
        if (!contrast) {
            const float shown = (on ? 1 : row < cards ? .68f : .85f) * (usable ? 1 : .5f);
            const SDL_Rect view = {r.x+4, r.y+4, r.w-8, r.h-26};
            const float time = on && usable ? t : 0;
            const int walk = (int)(time * WALK_STEPS) & 1, x = view.x + view.w/2, y = view.y + view.h-4;
            selector_view(dl, l, view, scene, shown);
            if (scene == VIEW_SHUFFLE) {
                /* Three places, and each in turn gets somebody else */
                const int cast = IM_ARRAYSIZE(shuffle_cast), turn = (int)(time * 2.5f);
                for (int place = 0; place < 3; ++place) {
                    const int who = shuffle_cast[(place + (turn + 2 - place) / 3 * 3) % cast];
                    selector_sprite(dl, l, who, x + (place-1)*34, y, 2, false, shown, walk);
                }
            } else {
                /* The Starman shimmers now and then */
                selector_sprite(dl, l, hero, x, y, 2, false, shown, hero == SPRITE_STARMAN ? SDL_fmodf(time, 3) > 2.7f : walk);
            }
        }
        label(name, r.x + r.w/2.f, r.y + (contrast ? r.h/2 - 8 : r.h-21), 16, on ? picked : usable ? ink : quiet);
    };
    char line[64], below[64];
    /* The row of a list, marked or not, with its value on the right */
    auto list_row = [&](int i, const char *name, const char *value, bool strong) {
        const SDL_Rect r = l.item(i);
        const bool on = row == i;
        if (on) {
            highlight(r, 0, fill);
            draw_game_arrow(dl, l.at(r.x+4,r.y), u, arrow_light, arrow_shadow, still);
        }
        label(name, r.x+17, r.y, 16, on ? picked : ink, 0);
        label(value, r.x+r.w-7, r.y, 16, on ? picked : strong ? ink : quiet, 1);
    };
    if (compare) {
        const int columns[] = {26, 78, 156}, top = 66;
        label("Redux brings EarthBound closer to Mother 2", 128, 44, 16, ink);
        window(12, top, 232, 118, 1);
        label("EarthBound", columns[1], top+8, 16, contrast ? ink : gold, 0);
        label("Redux", columns[2], top+8, 16, contrast ? ink : gold, 0);
        for (int i = 0; i < IM_ARRAYSIZE(selector_compare); ++i)
            for (int j = 0; j < 3; ++j)
                label(selector_compare[i][j], columns[j], top+31+i*20, 16, j ? ink : quiet, 0);
        const SDL_Rect r = l.item(0);
        highlight(r, 0, contrast ? IM_COL32_WHITE : IM_COL32(18,12,46,215));
        label("Back", r.x + r.w/2.f, r.y+2, 16, picked);
    } else if (page == PAGE_EXTRA) {
        card(EXTRA_RANDOM, "Randomizer", VIEW_SHUFFLE, 0, true, EXTRA_BACK);
        card(EXTRA_RUSH, "Boss rush", VIEW_NIGHT, SPRITE_NIGHTMARE, true, EXTRA_BACK);
        const SDL_Rect r = l.item(EXTRA_BACK);
        highlight(r, 0, row == EXTRA_BACK ? fill : contrast ? IM_COL32_BLACK : IM_COL32(18,12,46,215));
        label("Back", r.x + r.w/2.f, r.y+2, 16, row == EXTRA_BACK ? picked : ink);
        status = row == EXTRA_RANDOM ? "Shuffle items, enemies, looks and more" :
                 row == EXTRA_RUSH ? "Fight the bosses back to back" : "";
    } else if (page == PAGE_RUSH) {
        static const char *const rules[] = {"Normal", "Survival", "Hard", "Shuffled"};
        static const char *const about[] = {"", "One set of items, no healing, no second try",
                                            "Every boss is as tough as in hard mode", "The bosses come in a new order every time"};
        static const char *const medals[] = {"No medal yet", "Bronze medal", "Silver medal", "Gold medal"};
        const int tab = rush.run.rules;
        window(28, 40, 200, 134, 1);
        for (int i = 0; i < BOSS_RUSH_RULES; ++i) {
            const SDL_Rect r = l.item(RUSH_TABS + i);
            label(rules[i], r.x + r.w/2.f, r.y, 16, i != tab ? quiet : contrast ? ink : gold);
            dl->AddRectFilled(l.at(r.x+2,r.y+17), l.at(r.x+r.w-2,r.y+(i == tab ? 19 : 18)), i != tab ? quiet : contrast ? ink : gold);
        }
        for (int i = 0; i < BOSS_RUSH_COURSES; ++i) {
            const BossRushRecord &best = rush.records.course[tab][i];
            char time[16] = "";
            if (best.frames) boss_rush_time(best.frames, time, sizeof(time));
            const SDL_Rect r = l.item(i);
            list_row(i, boss_rush_course(i+1)->name, "", true);
            label(time, r.x+r.w-20, r.y, 16, row == i ? picked : ink, 1);
            selector_medal(dl, l, r.x+r.w-10, r.y+8, best.medal);
        }
        const SDL_Rect line_above = l.item(RUSH_ONE);
        dl->AddRectFilled(l.at(line_above.x+4,line_above.y-4), l.at(line_above.x+188,line_above.y-3), quiet);
        const char *others[] = {"Pick one boss", rush.run.redux ? "Redux" : "EarthBound", "Back"};
        for (int i = RUSH_ONE; i <= RUSH_BACK; ++i) {
            const SDL_Rect r = l.item(i);
            if (row == i) highlight(r, 0, fill);
            label(others[i-RUSH_ONE], r.x + r.w/2.f, r.y, 16, row == i ? picked : ink);
        }
        if (row < BOSS_RUSH_COURSES) {
            const BossRushCourse *course = boss_rush_course(row+1);
            const int medal = rush.records.course[tab][row].medal;
            const unsigned gold_time = (unsigned)(boss_rush_gold_time(row+1, tab) / 60);
            SDL_snprintf(line, sizeof(line), "%d fights. %s", course->fights, course->about);
            status = tab == BOSS_RUSH_NORMAL ? line : about[tab];
            if (medal == MEDAL_GOLD) SDL_strlcpy(below, "Gold medal!", sizeof(below));
            else if (tab == BOSS_RUSH_SURVIVAL) SDL_snprintf(below, sizeof(below), "%s. Gold: %u:%02u or faster", medals[medal], gold_time/60, gold_time%60);
            else SDL_snprintf(below, sizeof(below), "%s. Gold: %u:%02u and no fight lost", medals[medal], gold_time/60, gold_time%60);
            second = below;
        } else {
            status = row == RUSH_ONE ? "Practice any boss, for its own best time" :
                     row == RUSH_BACK ? "Your own games are never touched" :
                     native ? "Change the game. Each has its own best times" : "Redux is not set up yet";
        }
    } else if (page == PAGE_RUSH_ONE) {
        window(8, 41, 134, 136, 1);
        window(146, 41, 102, 136, 1);
        for (int i = 0; i < ONE_VIEW; ++i) {
            const SDL_Rect r = l.item(i);
            const bool on = row == i;
            if (on) {
                highlight(r, 0, fill);
                draw_game_arrow(dl, l.at(r.x+4,r.y), u, arrow_light, arrow_shadow, still);
            }
            label(rush_bosses[rush.run.redux][rush.top+i].name, r.x+17, r.y, 16, on ? picked : ink, 0);
        }
        dl->AddRectFilled(l.at(139, 45 + 128.f*rush.top/BOSS_RUSH_BOSSES),
                          l.at(141, 45 + 128.f*(rush.top+ONE_VIEW)/BOSS_RUSH_BOSSES), ink);
        if (!contrast) dl->AddRectFilled(l.at(150,45), l.at(244,141), museum_wall);
        museum_draw_picture(dl, l, MAX_CELLS, rush.boss, 2, 0, 151, 46, 92, 94, 2);
        const uint32_t best = rush.records.one[rush.boss].frames;
        char time[16] = "None yet";
        if (best) boss_rush_time(best, time, sizeof(time));
        label("Best time", 197, 143, 16, quiet);
        label(time, 197, 157, 16, best ? ink : quiet);
        const SDL_Rect r = l.item(ONE_BACK);
        highlight(r, 0, row == ONE_BACK ? fill : contrast ? IM_COL32_BLACK : IM_COL32(18,12,46,215));
        label("Back", r.x + r.w/2.f, r.y+1, 16, row == ONE_BACK ? picked : ink);
    } else if (page == PAGE_RANDOM_NEW) {
        const bool inside = row >= TAB_ROWS;
        window(6, 35, 74, 137, inside ? .7f : 1);
        window(80, 35, 170, 137, inside ? 1 : .7f);
        for (int i = 0; i < l.rows; ++i) {
            const SDL_Rect r = l.item(i);
            const bool on = row == i;
            if (on) highlight(r, 0, fill);
            const ImU32 color = on ? picked : ink;
            if (i == TAB_GUIDE) continue;
            if (i < TAB_ROWS) {
                /* A bar marks the open tab */
                if (i == randoms.tab) dl->AddRectFilled(l.at(r.x+1,r.y+3), l.at(r.x+3,r.y+r.h-3), on ? picked : contrast ? ink : gold);
                label(i == TAB_SURPRISE ? "Surprise me" : i == TAB_START ? "Start" : i == TAB_BACK ? "Back" : random_tabs[i].name, r.x+7, r.y+.5f, 16,
                      !on && i == randoms.tab && !contrast ? gold : color, 0);
                continue;
            }
            const int setting = random_setting(i);
            const char *value = random_setting_value(setting);
            const float middle = r.x + r.w - VALUE_WIDTH/2.f, y = r.y + r.h/2.f;
            label(random_setting_name(setting), r.x+6, r.y+1, 16, color, 0);
            label(value, middle, r.y+1, 16, on ? picked : !SDL_strcmp(value, "Off") ? quiet :
                  !SDL_strcmp(value, "Chaos") && !contrast ? gold : ink);
            if (!on || setting == NEW_SAVE || setting == NEW_CHARACTERS) continue;
            /* Left and right change it */
            const float left = r.x + r.w - VALUE_WIDTH + 4, right = r.x + r.w - 4;
            dl->AddTriangleFilled(l.at(left,y), l.at(left+4,y+4), l.at(left+4,y-4), picked);
            dl->AddTriangleFilled(l.at(right,y), l.at(right-4,y-4), l.at(right-4,y+4), picked);
        }
        char help[2][64];
        random_new_help(row, help);
        label(help[0], 128, 174, 16, ink);
        label(help[1], 128, 187, 16, contrast ? IM_COL32_WHITE : gold);
    } else if (page == PAGE_RANDOM_GUIDE) {
        window(6, 35, 74, 168, 1);
        window(80, 35, 170, 168, 1);
        for (int i = 0; i <= GUIDE_BACK; ++i) {
            const SDL_Rect r = l.item(i);
            if (row == i) highlight(r, 0, fill);
            if (i == guide.topic) dl->AddRectFilled(l.at(r.x+1,r.y+3), l.at(r.x+3,r.y+r.h-3), row == i ? picked : contrast ? ink : gold);
            label(guide_topics[i], r.x+7, r.y, 16, row == i ? picked : i == guide.topic && !contrast ? gold : ink, 0);
        }
        const GuidePage shown = guide_page();
        const float width = 154*u;
        ImVec2 pen = l.at(88, 57);
        label(shown.title, 88, 39, 16, contrast ? ink : gold, 0);
        for (const char *at = shown.text; *at;) {
            const char *end = SDL_strchr(at, '\n');
            if (!end) end = at + SDL_strlen(at);
            const bool named = *at == '*';
            at += named;
            dl->AddText(ImGui::GetFont(), 16*u, pen, ink, at, end, width);
            if (named && !contrast) dl->AddText(ImGui::GetFont(), 16*u, pen, gold, at, SDL_strchr(at, ':') + 1);
            pen.y += ImGui::GetFont()->CalcTextSizeA(16*u, FLT_MAX, width, at, end).y + 3*u;
            at = *end ? end + 1 : end;
        }
        if (guide_pages() > 1) {
            char number[16];
            SDL_snprintf(number, sizeof(number), "%d of %d", guide.page + 1, guide_pages());
            label(number, 165, 181, 16, quiet);
            const float left = 98, right = 232, y = 189;
            dl->AddTriangleFilled(l.at(left,y), l.at(left+5,y+5), l.at(left+5,y-5), contrast ? ink : gold);
            dl->AddTriangleFilled(l.at(right,y), l.at(right-5,y-5), l.at(right-5,y+5), contrast ? ink : gold);
        }
    } else if (page == PAGE_RANDOM) {
        const SDL_Rect last = l.item(l.rows-2);
        window(28, 38, 200, last.y+last.h - 30, 1);
        for (int i = 0; i < l.rows-1; ++i) {
            const char *code = random_saved(i);
            RandomizerOptions o = {};
            if (code && randomizer_parse(code, &o))
                list_row(i, code, o.redux ? "Redux" : "EarthBound", false);
            else
                list_row(i, i == RANDOM_NEW ? "New adventure" : i == RANDOM_ENTER ? "Enter a code" : "Back", "", false);
        }
        /* Where the list of adventures is, beside it */
        if (randoms.count > RANDOM_VIEW) {
            const float top = l.item(RANDOM_SAVED).y, height = 16*RANDOM_VIEW;
            dl->AddRectFilled(l.at(222, top + height*randoms.top/randoms.count),
                              l.at(224, top + height*(randoms.top+RANDOM_VIEW)/randoms.count), ink);
        }
        random_status(page, row, native, line, sizeof(line));
        status = line;
    } else if (page == PAGE_RANDOM_PARTY) {
        window(34, 35, 188, 137, 1);
        for (int i = 0; i < l.rows; ++i) {
            const SDL_Rect r = l.item(i);
            const bool on = row == i;
            if (on) highlight(r, 0, fill);
            if (i >= CHARACTER_HEROES) {
                label(i == PARTY_FOLDER ? "Add your own" : "Back",
                      r.x + r.w/2.f, r.y, 16, on ? picked : ink);
                continue;
            }
            const int pick = random_pick(i);
            const bool known = pick != PICK_OWN || !randoms.picks.name[i][0];
            randoms.hero = i; /* whose own look random_picture() reads */
            if (pick == PICK_RANDOM) label("?", r.x+16, r.y+5, 16, on ? picked : ink);
            else museum_draw_picture(dl, l, i, pick, 2, on ? (int)(t * WALK_STEPS) & 1 : 0, r.x+6, r.y+1, 20, 24, 1);
            label(hero_names[i], r.x+34, r.y+5, 16, on ? picked : ink, 0);
            label(known ? random_pick_name(pick) : "Not there any more", r.x+r.w-8, r.y+5, 16,
                  on ? picked : randoms.picks.name[i][0] ? ink : quiet, 1);
        }
        dl->AddRectFilled(l.at(40,149), l.at(216,150), quiet);
        char help[2][64];
        random_party_help(row, help);
        label(help[0], 128, 174, 16, ink);
        label(help[1], 128, 187, 16, contrast ? IM_COL32_WHITE : gold);
    } else if (random) {
        window(16, 64, 224, 108, 1);
        RandomizerOptions o;
        const bool good = !random_code_problem(native, &o);
        for (int i = 0; i < CODE_LETTERS; ++i) {
            const SDL_Rect r = l.item(i);
            const float middle = r.x + r.w/2.f;
            const bool on = row == i;
            const char letter[] = {randoms.typed[i], 0};
            const SDL_Rect box = {r.x, r.y+13, r.w, 22};
            if (on) highlight(box, 1, fill);
            label(letter, middle, box.y+3, 16, on ? picked : contrast ? ink : gold);
            dl->AddRectFilled(l.at(r.x+2,box.y+20), l.at(r.x+r.w-2,box.y+21), on ? picked : quiet);
            /* Turns the letter up and down */
            const ImU32 color = on ? contrast ? ink : gold : quiet;
            dl->AddTriangleFilled(l.at(middle-4,r.y+9), l.at(middle+4,r.y+9), l.at(middle,r.y+4), color);
            dl->AddTriangleFilled(l.at(middle-4,r.y+39), l.at(middle+4,r.y+39), l.at(middle,r.y+44), color);
        }
        for (int x = 89; x <= 161; x += 72) dl->AddRectFilled(l.at(x,101), l.at(x+6,102), quiet);
        for (int i = CODE_START; i < CODE_ROWS; ++i) {
            const SDL_Rect r = l.item(i);
            if (row == i) highlight(r, 0, fill);
            label(i == CODE_START ? "Start" : "Back", r.x + r.w/2.f, r.y+2, 16,
                  row == i ? picked : i == CODE_BACK || good ? ink : quiet);
        }
        random_status(page, row, native, line, sizeof(line));
        status = line;
    } else if (page == PAGE_MUSEUM) {
        const SDL_Rect last = l.item(l.rows-1);
        window(44, 32, 168, last.y+last.h - 26, 1);
        for (int i = 0; i < l.rows; ++i) {
            const SDL_Rect r = l.item(i);
            const bool on = row == i, back = i == l.rows-1;
            const ImU32 color = on ? picked : ink;
            if (on) {
                highlight(r, 0, fill);
                draw_game_arrow(dl, l.at(r.x+4,r.y), u, arrow_light, arrow_shadow, still);
            }
            label(back ? "Back" : i < MUSEUM_KINDS ? museum_labels[i] : "Game", r.x+17, r.y, 16, color, 0);
            char count[16] = "";
            if (i == MUSEUM_BOOK) SDL_snprintf(count, sizeof(count), "%d of %d", museum_beaten(), museum_count(MUSEUM_BOOK));
            else if (i < MUSEUM_KINDS) SDL_snprintf(count, sizeof(count), "%d", museum_count((MuseumKind)i));
            else if (!back) SDL_strlcpy(count, museum.redux ? "Redux" : "EarthBound", sizeof(count));
            label(count, r.x+r.w-7, r.y, 16, on ? picked : i < MUSEUM_KINDS ? quiet : ink, 1);
        }
        for (int i = MUSEUM_MUSIC; i <= MUSEUM_MUSIC+1; ++i) {
            const SDL_Rect r = l.item(i);
            dl->AddRectFilled(l.at(r.x+4,r.y-3), l.at(r.x+r.w-4,r.y-2), quiet);
        }
    } else if (page == PAGE_ENEMY) {
        const int pick = museum.pick[MUSEUM_BOOK];
        MuseumEnemy e = {};
        museum_enemy(pick, &e);
        window(8, 38, 240, 161, 1);
        label(museum_name(MUSEUM_BOOK, pick), 128, 42, 16, contrast ? ink : gold);
        if (!contrast) dl->AddRectFilled(l.at(14,62), l.at(118,158), museum_wall);
        museum_draw_picture(dl, l, MAX_CELLS, pick, 2, 0, 16, 64, 100, 92, 2);
        char text[64];
        if (e.beaten == 1) SDL_strlcpy(text, "Beaten once", sizeof(text));
        else SDL_snprintf(text, sizeof(text), "Beaten %d times", e.beaten);
        char weak[64];
        SDL_snprintf(weak, sizeof(weak), e.weak[0] ? "Weak to %s" : "No weak spot", e.weak);
        /* Too many for one line: the last one goes below */
        char *last = text_width(weak, 16) > 104 ? SDL_strrchr(weak, ' ') : nullptr;
        if (last) *last++ = 0;
        label(text, 66, last ? 157 : 160, 16, ink);
        label(weak, 66, last ? 169 : 174, 16, quiet);
        if (last) label(last, 66, 181, 16, quiet);
        const struct { const char *name; int value; } stats[] = {
            {"HP", e.hp}, {"PP", e.pp}, {"Offense", e.offense}, {"Defense", e.defense}, {"Speed", e.speed},
            {"Guts", e.guts}, {"Luck", e.luck}, {"Experience", e.exp}, {"Money", e.money},
        };
        int y = 57;
        auto stat = [&](const char *name, const char *value) {
            label(name, 128, y, 16, quiet, 0);
            label(value, 240, y, 16, ink, 1);
            y += 12;
        };
        for (const auto &s : stats) {
            SDL_snprintf(text, sizeof(text), s.name[0] == 'M' ? "$%d" : "%d", s.value);
            stat(s.name, text);
        }
        SDL_snprintf(text, sizeof(text), "1 in %d", e.drop_odds);
        stat("Drops", !e.drop[0] ? "Nothing" : e.drop_odds > 1 ? text : "Always");
        if (e.drop[0]) label(e.drop, 240, y, 16, contrast ? ink : gold, 1);
    } else if (viewer) {
        const int count = viewer_count(), pick = museum.pick[museum.kind];
        const bool characters = museum.kind == MUSEUM_CHARACTERS;
        const int lines = museum_rows(), view = museum_view();
        SDL_Rect bar;
        if (page == PAGE_SPRITES) {
            window(12, 40, 232, 132, 1);
            if (!contrast) dl->AddRectFilled(l.at(16,44), l.at(240,168), museum_wall);
            /* Whoever is still to be beaten is only a shadow */
            const ImU32 shadow = contrast ? IM_COL32(110,110,110,255) : IM_COL32(30,22,52,255);
            auto tint = [&](int index) {
                MuseumEnemy e;
                return museum.kind != MUSEUM_BOOK || (museum_enemy(index, &e) && e.beaten) ? IM_COL32_WHITE : shadow;
            };
            for (int i = 0; i < l.rows-1; ++i) {
                const int index = museum.top * museum_columns() + i;
                if (index >= count) break;
                const SDL_Rect r = l.item(i);
                if (index == pick) {
                    if (contrast) dl->AddRect(l.at(r.x,r.y), l.at(r.x+r.w,r.y+r.h), IM_COL32_WHITE, 0.f, u);
                    else highlight(r, 0, fill);
                }
                if (characters && index == PICK_RANDOM) label("?", r.x + r.w/2.f, r.y+7, 16, IM_COL32_WHITE);
                else museum_draw_picture(dl, l, i, index, 2, 0, r.x+1, r.y+1, r.w-2, r.h-2, 1, tint(index));
            }
            /* The marked one beside them. Map sprites walk in place and turn:
             * down, left, up, right. */
            const float age = still ? 0 : t - museum.since;
            const bool moves = !museum_battle_art();
            if (characters && pick == PICK_RANDOM) label("?", 208, 90, 32, IM_COL32_WHITE);
            else museum_draw_picture(dl, l, MAX_CELLS, pick, moves ? (2 + (int)(age / 1.6f)) & 3 : 2,
                                moves ? (int)(age * WALK_STEPS) & 1 : 0, 176, 44, 64, 124, 2, tint(pick));
            label(characters ? random_pick_name(pick) : tint(pick) == shadow ? "Not beaten yet" : museum_name(museum.kind, pick), 128, 175, 16, contrast ? ink : gold);
            bar = {174, 46, 2, 120};
        } else {
            window(30, 38, 196, SONG_ROWS*16+16, 1);
            for (int i = 0; i < SONG_ROWS && museum.top+i < lines; ++i) {
                const int song = song_at(museum.top + i);
                const SDL_Rect r = l.item(i);
                if (song < 0) {
                    /* Only a heading has no song, and its first song is on the next row */
                    label(museum_song_group_name(museum_song_group(song_at(museum.top + i + 1))), r.x+4, r.y, 16,
                          contrast ? ink : gold, 0);
                    dl->AddRectFilled(l.at(r.x+4,r.y+15), l.at(r.x+r.w-4,r.y+16), quiet);
                    continue;
                }
                const bool on = song == pick, playing = museum.playing == museum_id(MUSEUM_MUSIC, song);
                if (on) {
                    highlight(r, 0, fill);
                    draw_game_arrow(dl, l.at(r.x+4,r.y), u, arrow_light, arrow_shadow, still);
                }
                label(museum_name(MUSEUM_MUSIC, song), r.x+17, r.y, 16, on ? picked : ink, 0);
                if (playing) label("Playing", r.x+r.w-6, r.y, 16, on ? picked : contrast ? ink : gold, 1);
            }
            label(audible ? "" : "Sound is off. Turn it up in F1, Audio", 128, 183, 16, contrast ? ink : gold);
            bar = {216, 46, 2, SONG_ROWS*16};
        }
        /* Where the list is, beside it */
        if (lines > view)
            dl->AddRectFilled(l.at(bar.x, bar.y + (float)bar.h*museum.top/lines),
                              l.at(bar.x+bar.w, bar.y + (float)bar.h*(museum.top+view)/lines), ink);
    } else if (page == PAGE_OPTIONS) {
        window(36, 54, 184, 124, 1);
        for (int i = 0; i < l.rows; ++i) {
            const SDL_Rect r = l.item(i);
            const bool on = row == i;
            const ImU32 color = on ? picked : ink;
            if (on) {
                highlight(r, 1, fill);
                draw_game_arrow(dl, l.at(r.x+5,r.y+1), u, arrow_light, arrow_shadow, still);
            }
            if (i == l.rows-1) {
                label("Back", r.x+18, r.y+1, 16, color, 0);
                continue;
            }
            const bool first = i == OPTION_REMEMBER;
            const SettingId id = first ? SETTING_SKIP_SELECTOR : selector_options[i-OPTION_FIRST];
            const bool value = first ? remember : settings_get(id) != 0;
            label(first ? "Remember my choice" : settings_info(id)->label, r.x+18, r.y+1, 16, color, 0);
            label(value ? "On" : "Off", r.x+r.w-9, r.y+1, 16, on ? picked : value ? ink : quiet, 1);
        }
        status = row == OPTION_REMEMBER ? "Skips this menu. Undo it in F1, Video" : "Changes save automatically";
    } else {
        const char *details[] = {"The original adventure",
#ifdef __ANDROID__
                                 !available ? "Needs your ROM once to set up" :
#else
                                 rejected ? "Check your Redux pack or paths" :
                                 !available ? "Not available for this launch" :
#endif
                                 native ? "MaternalBound Redux: new story and maps" : "Preview. Update it in EarthBound with F1"};
        card(ROW_EARTHBOUND, "EarthBound", VIEW_DAY, SPRITE_NESS, true, ROW_COMPARE);
        card(ROW_REDUX, "Redux", VIEW_DUSK, SPRITE_PAULA, available || setup_redux, ROW_COMPARE);
        card(ROW_EXTRA, "Extra Modes", VIEW_NIGHT, SPRITE_STARMAN, randoms.allowed, ROW_COMPARE);
        /* Everything else, in one bar */
        window(8, 141, 240, 26, row >= ROW_COMPARE ? 1 : .6f);
        const char *small[] = {"Compare", "Museum", "Options", "Quit"};
        for (int i = 0; i < IM_ARRAYSIZE(small); ++i) {
            const SDL_Rect r = l.item(ROW_COMPARE + i);
            const bool on = row == ROW_COMPARE + i;
            if (on) highlight(r, 0, fill);
            label(small[i], r.x + r.w/2.f, r.y+1, 16, on ? picked : ink);
        }
        status = row == ROW_EXTRA ? randoms.allowed ? "Randomizer and Boss rush" : "Not available for this launch" :
                 row == ROW_COMPARE ? "What's different in Redux" :
                 row == ROW_MUSEUM ? "Sprites, music and enemies you beat" :
                 row == ROW_OPTIONS ? "Startup, sound and accessibility" :
                 row == ROW_QUIT ? "Close SaturnValley" :
                 row == ROW_UPDATE ? "Opens the download page" : details[row];
        if (const char *version = update_available()) {
            char text[48];
            SDL_snprintf(text, sizeof(text), "Version %s is out. Get it", version);
            const SDL_Rect r = l.item(ROW_UPDATE);
            const bool on = row == ROW_UPDATE;
            highlight(r, 0, on ? fill : contrast ? IM_COL32_BLACK : IM_COL32(18,12,46,215));
            label(text, r.x + r.w/2.f, r.y, 16, on ? picked : ink);
        }
    }
    label(status, 128, page == PAGE_OPTIONS ? 182 : page == PAGE_RANDOM ? 185 : page == PAGE_MAIN && l.rows > ROW_UPDATE ? 171 : page == PAGE_EXTRA ? 180 : 175, 16, contrast ? IM_COL32_WHITE : gold);
    label(second, 128, 188, 16, IM_COL32_WHITE);

    if (page == PAGE_RANDOM || page == PAGE_RANDOM_NEW) {
        /* It floats, and jumps about when it is marked. t stays 0 with reduced motion. */
        const bool on = row == guide_mark(page);
        const float lift = on ? 4*SDL_fabsf(SDL_sinf(t*5)) : 1.5f + 1.5f*SDL_sinf(t*2);
        if (on) highlight(guide_spot, 0, fill);
        selector_question(dl, l, guide_spot.x + guide_spot.w/2, guide_spot.y + 23 - SDL_roundf(lift));
    }

    const bool settings = page == PAGE_RANDOM_NEW && row >= TAB_ROWS && random_setting(row) != NEW_CHARACTERS;
    const bool choosing = page == PAGE_SPRITES && museum.kind == MUSEUM_CHARACTERS;
    MuseumEnemy marked;
    const bool opens = page == PAGE_SPRITES && museum_marked_enemy(&marked);
    const int foot = page == PAGE_RANDOM_GUIDE || page == PAGE_RUSH ? 206 : page == PAGE_RANDOM_NEW || page == PAGE_RANDOM_PARTY ? 205 : page == PAGE_MAIN && l.rows > ROW_UPDATE ? 206 : 203;
    /* Prompts use the same key caps and buttons as F1 */
    if (compare) {
        /* Back is the only item, so it needs no prompt */
    } else if (viewer && (prompt == PROMPT_CLICK || prompt == PROMPT_TAP)) {
        const SDL_Rect r = l.item(l.rows-1);
        highlight(r, 0, contrast ? IM_COL32_WHITE : IM_COL32(18,12,46,215));
        label("Back", r.x + r.w/2.f, r.y+2, 16, row == l.rows-1 || contrast ? picked : ink);
        for (int i = ENEMY_BEFORE; page == PAGE_ENEMY && i <= ENEMY_NEXT; ++i) {
            const SDL_Rect a = l.item(i);
            const float x = a.x + a.w/2.f, y = a.y + a.h/2.f, tip = i == ENEMY_NEXT ? 4 : -4;
            highlight(a, 0, contrast ? IM_COL32_WHITE : IM_COL32(18,12,46,215));
            dl->AddTriangleFilled(l.at(x+tip,y), l.at(x-tip,y-tip*1.5f), l.at(x-tip,y+tip*1.5f),
                                  row == i || contrast ? picked : ink);
        }
    } else if (prompt == PROMPT_CLICK || prompt == PROMPT_TAP) {
        label(prompt == PROMPT_TAP ? "Tap to select" : "Click to select", 128, foot, 16, IM_COL32_WHITE);
    } else {
        ImGui::PushFont(ImGui::GetFont(), 16*u);
        const bool keys = prompt == PROMPT_KEYS;
        ImVec2 pen;
        auto word = [&](const char *s, bool draw) {
            if (draw) dl->AddText(pen, IM_COL32_WHITE, s);
            pen.x += ImGui::CalcTextSize(s).x;
        };
        auto button = [&](const char *key, int input, bool draw) {
            /* Measure off screen, so the row can be centred */
            ImVec2 at = draw ? pen : ImVec2(-9999, -9999);
            pen.x += (keys ? draw_key_glyph(dl, at, key) : draw_pad_glyph(dl, at, input, pad)).x + 4*u;
        };
        for (int pass = 0; pass < 2; ++pass) {
            pen = pass ? ImVec2(SDL_roundf(size.x/2 - pen.x/2), l.at(0,viewer ? 201 : foot).y) : ImVec2(0,0);
            if (keys) {
                button("Arrows", 0, pass);
                word(viewer ? "Browse" : page == PAGE_RANDOM_CODE || settings ? "Change" : "Move", pass);
            } else {
                word(viewer ? "D-pad: Browse" : page == PAGE_RANDOM_CODE || settings ? "D-pad: Change" : "D-pad: Move", pass);
            }
            pen.x += 14*u;
            if (page == PAGE_RANDOM_GUIDE) {
                button("Esc", SDL_CONTROLLER_BUTTON_B, pass);
                word("Back", pass);
            } else if (((page != PAGE_SPRITES && page != PAGE_ENEMY) || choosing || opens) && !settings) {
                const int song = museum_id(MUSEUM_MUSIC, museum.pick[MUSEUM_MUSIC]);
                button("Enter", SDL_CONTROLLER_BUTTON_A, pass);
                word(choosing ? "Pick" : opens ? "Open" : page != PAGE_MUSIC ? "Select" : museum.playing && museum.playing == song ? "Stop" : "Play", pass);
            }
            if (viewer || settings) {
                if (page == PAGE_MUSIC || choosing || opens) pen.x += 14*u;
                button("Esc", SDL_CONTROLLER_BUTTON_B, pass);
                word("Back", pass);
            }
        }
        ImGui::PopFont();
    }
    if (fade > 0) dl->AddRectFilled(ImVec2(0,0),size,IM_COL32(0,0,0,int(fade*255)));
    ImGui::Render();
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), menu_renderer);
#ifdef SV_ISOLATED_TEST
    selector_script_shot();
#endif
    SDL_RenderPresent(menu_renderer);
}

/* Enter the Museum, or change the game it shows. The audio driver reads the
 * same pack, so it starts again when the pack changes. */
bool museum_enter(bool redux, bool audio_ready) {
    const bool changed = redux != museum.redux;
    if (!museum_visit(redux)) return false;
    museum.redux = redux;
    for (int &pick : museum.pick) pick = 0;
    museum_forget_pictures();
    if (changed && audio_ready) {
        platform_audio_reset_after_selector();
        museum.playing = 0;
        museum.touched = true;
    }
    return true;
}

/* Back to the main menu with the running game's pack and, if the Museum
 * changed the music, the menu's own song. */
void museum_exit(bool audible, bool audio_ready) {
    const bool redux = game_variant == GAME_REDUX;
    museum_forget_pictures();
    museum_leave();
    if (museum.redux != redux && audio_ready) platform_audio_reset_after_selector();
    museum.redux = redux;
    if (museum.touched) {
        const bool jingle = settings_get(SETTING_STARTUP_JINGLE);
        platform_audio_selector_mix(jingle);
        stop_music();
        if (audible && jingle) change_music(MUSIC_NESSS_HOUSE);
    }
    museum.touched = false;
    museum.playing = 0;
}

void museum_play(int index, bool audible) {
    const int song = museum_id(MUSEUM_MUSIC, index);
    if (!audible || !song) return;
    platform_audio_selector_mix(false); /* the game's own loudness */
    if (museum.playing == song) {
        stop_music();
        museum.playing = 0;
    } else {
        audio_invalidate_music_cache();
        change_music((uint16_t)song);
        museum.playing = song;
    }
    museum.touched = true;
}

/* Bring the marked sprite or song into view */
void museum_follow() {
    const int pick = museum.pick[museum.kind], view = museum_view();
    int row = pick / museum_columns(), first = row;
    if (museum.kind == MUSEUM_MUSIC) {
        row = first = song_row(pick);
        if (!pick || museum_song_group(pick-1) != museum_song_group(pick)) --first; /* with its heading */
    }
    museum.top = SDL_clamp(museum.top, SDL_max(0, row-view+1), first);
}

/* Walk through the sprites, or the songs: there left and right go to the
 * next group. */
bool museum_browse(int move, int slide, float t) {
    const int count = viewer_count();
    if ((!move && !slide) || !count) return false;
    int &pick = museum.pick[museum.kind];
    const int before = pick;
    if (museum.kind != MUSEUM_MUSIC) {
        const int next = pick + move*museum_columns();
        if (slide) pick = (pick + slide + count) % count;
        else if (next >= 0 && pick/museum_columns() + move < museum_rows()) pick = SDL_min(next, count-1);
    } else if (slide) {
        const int group = museum_song_group(pick);
        if (slide > 0) {
            while (pick < count-1 && museum_song_group(pick) == group) ++pick;
            if (museum_song_group(pick) == group) pick = before;
        } else {
            /* The start of this group, or of the one before */
            if (pick && museum_song_group(pick-1) != group) --pick;
            while (pick && museum_song_group(pick-1) == museum_song_group(pick)) --pick;
        }
        /* The group's heading at the top, as far as the list goes */
        museum.top = SDL_min(song_row(pick) - 1, museum_rows() - museum_view());
    } else {
        pick = (pick + move + count) % count;
    }
    museum_follow();
    if (pick == before) return false;
    museum.since = t;
    return true;
}

/* Before PAGE_RANDOM_PARTY, which goes back to the row from */
void random_open_party(int from) {
    randoms.from = from;
    characters_scan();
    museum_forget_pictures();
    museum.kind = MUSEUM_CHARACTERS;
}
/* Show who there is for one of the four */
void random_browse(int hero, float t) {
    randoms.hero = hero;
    museum_forget_pictures();
    museum.kind = MUSEUM_CHARACTERS;
    museum.pick[MUSEUM_CHARACTERS] = random_pick(hero);
    museum.top = 0;
    museum_follow();
    museum.since = t;
}

/* Back from there, with or without a new pick */
void random_picked_one(bool keep) {
    if (keep) {
        const int pick = museum.pick[MUSEUM_CHARACTERS];
        SDL_strlcpy(randoms.picks.name[randoms.hero], pick == PICK_OWN ? "" : pick == PICK_RANDOM ? CHARACTER_RANDOM :
                    characters_name(pick - PICK_FIRST), CHARACTER_NAME);
        characters_save(&randoms.picks);
    }
    museum_forget_pictures();
}

/* A page up or down, for long lists */
bool museum_page(int pages, float t) {
    int &pick = museum.pick[museum.kind];
    const int before = pick, step = museum_view() * (museum.kind == MUSEUM_MUSIC ? 1 : museum_columns());
    pick = SDL_clamp(pick + pages*step, 0, SDL_max(0, viewer_count() - 1));
    museum_follow();
    museum.since = pick == before ? museum.since : t;
    return pick != before;
}

/* The first character that starts with a letter somebody typed. False for any other key. */
bool random_letter(SDL_Keycode key, float t) {
    if (!((key >= 'a' && key <= 'z') || (key >= '0' && key <= '9'))) return false;
    for (int i = 0; i < characters_count(); ++i)
        if (SDL_tolower(characters_name(i)[0]) == key) {
            museum.pick[MUSEUM_CHARACTERS] = PICK_FIRST + i;
            museum_follow();
            museum.since = t;
            break;
        }
    return true;
}

/* The next enemy of the book that was beaten, one way or the other */
bool museum_turn_page(int way) {
    int &pick = museum.pick[MUSEUM_BOOK];
    const int before = pick, count = museum_count(MUSEUM_BOOK);
    MuseumEnemy e;
    if (!way || !count) return false;
    do pick = (pick + way + count) % count;
    while (pick != before && !museum_marked_enemy(&e));
    museum_follow();
    return pick != before;
}

/* The bosses' names and pictures, from the shown game's own data */
bool rush_open_bosses(bool audible, bool audio_ready) {
    RushBoss *bosses = rush_bosses[rush.run.redux];
    if (!bosses[0].name[0]) {
        bool ok = museum_enter(rush.run.redux, audio_ready);
        for (int i = 0; ok && i < BOSS_RUSH_BOSSES; ++i)
            ok = museum_fight(boss_rush_group(i), bosses[i].name, &bosses[i].picture);
        museum_exit(audible, audio_ready);
        if (!ok) {
            bosses[0].name[0] = 0;
            return false;
        }
    }
    museum_forget_pictures();
    museum.kind = MUSEUM_BOSSES;
    return true;
}

/* The mouse wheel moves the list and leaves the mark alone */
void museum_scroll(int rows) {
    museum.top = SDL_clamp(museum.top + rows, 0, SDL_max(0, museum_rows() - museum_view()));
}

/* A finger on a page that scrolls or turns. What it touches is only picked
 * when it lifts, because until then it may be the start of a swipe. */
struct Swipe {
    bool down = false, moved = false;
    SelectorPage page = PAGE_MAIN;
    float x = 0, y = 0;       /* where it came down, in window pixels */
    float from = 0, at = 0;   /* the list's first row then and now, between rows too */
    float speed = 0;      /* rows a second; the list rolls on after a flick */
    float last_y = 0;
    Uint32 last = 0;      /* when it last moved */
} swipe;

bool swipe_page(SelectorPage page) {
    return page == PAGE_SPRITES || page == PAGE_MUSIC || page == PAGE_ENEMY || page == PAGE_RANDOM ||
           page == PAGE_RUSH_ONE;
}

/* The first row in view of a list that a finger can move */
int *swipe_top(SelectorPage page) {
    return page == PAGE_RANDOM ? &randoms.top : page == PAGE_RUSH_ONE ? &rush.top : page == PAGE_ENEMY ? nullptr : &museum.top;
}

void swipe_to(SelectorPage page, float at) {
    const int rows = page == PAGE_RANDOM ? randoms.count - random_view() : page == PAGE_RUSH_ONE ? BOSS_RUSH_BOSSES - ONE_VIEW :
                     museum_rows() - museum_view();
    swipe.at = SDL_clamp(at, 0.f, (float)SDL_max(0, rows));
    if (swipe.at != at) swipe.speed = 0;
    *swipe_top(page) = (int)SDL_lroundf(swipe.at);
}

/* Takes a touch on such a page. True: it was a tap, and e is now a click. */
bool swipe_event(SDL_Event *e, SelectorPage page, bool *turned) {
    enum { SLACK = 6 /* grid units a tap may wander */, TURN = 24 /* and a swipe has to cross */ };
    const int *const top = swipe_top(page);
    if (e->type == SDL_MOUSEBUTTONDOWN) {
        const bool rolling = swipe.speed != 0; /* a touch only stops it */
        swipe = {true, rolling, page, (float)e->button.x, (float)e->button.y, 0, 0, 0, (float)e->button.y, SDL_GetTicks()};
        if (top) swipe.from = swipe.at = (float)*top;
        return false;
    }
    if (!swipe.down) return false;
    if (swipe.page != page) { /* a button or key left the page meanwhile */
        swipe.down = false;
        return false;
    }
    int w, h;
    SDL_GetWindowSize(menu_window, &w, &h);
    const SelectorLayout l(w, h, page);
    const Uint32 now = SDL_GetTicks();
    if (e->type == SDL_MOUSEMOTION) {
        const float dx = (e->motion.x - swipe.x) / l.scale, dy = (e->motion.y - swipe.y) / l.scale;
        if (dx*dx + dy*dy > SLACK*SLACK) swipe.moved = true;
        if (!swipe.moved || !top) return false;
        const float row = l.item(page == PAGE_RANDOM ? RANDOM_SAVED : 0).h;
        const float speed = (swipe.last_y - e->motion.y) / l.scale / row * 1000 / SDL_max(1u, now - swipe.last);
        swipe.speed += (speed - swipe.speed) * .5f;
        swipe.last_y = e->motion.y;
        swipe.last = now;
        swipe_to(page, swipe.from - dy/row);
        return false;
    }
    swipe.down = false;
    if (now - swipe.last > 80) swipe.speed = 0;
    if (!swipe.moved) {
        e->type = SDL_MOUSEBUTTONDOWN;
        return true;
    }
    const float dx = (e->button.x - swipe.x) / l.scale, dy = (e->button.y - swipe.y) / l.scale;
    if (page == PAGE_ENEMY && SDL_fabsf(dx) >= TURN && SDL_fabsf(dx) > SDL_fabsf(dy))
        *turned = museum_turn_page(dx < 0 ? 1 : -1);
    return false;
}

/* The marked boss is the one on the marked row, also when the list moves under it */
void rush_follow(SelectorPage page, int row) {
    if (page == PAGE_RUSH_ONE && row < ONE_VIEW) rush.boss = rush.top + row;
}

/* Once a frame, seconds since the last: lets a flicked list roll to a stop */
void swipe_roll(SelectorPage page, float seconds) {
    if (swipe.down || !swipe.speed) return;
    const int *const top = swipe.page == page ? swipe_top(page) : nullptr;
    if (!top || *top != (int)SDL_lroundf(swipe.at) || SDL_fabsf(swipe.speed) < 2) {
        swipe.speed = 0; /* it came to rest, or something else moved it */
        return;
    }
    swipe_to(page, swipe.at + swipe.speed*seconds);
    swipe.speed *= SDL_expf(-2.5f*seconds);
}
} // namespace

const char *menu_route(void) {
    static char route[BOSS_RUSH_ROUTE_SIZE];
    if (!rush.run.course) return randoms.start[0] ? randoms.start : nullptr;
    boss_rush_route(&rush.run, route);
    return route;
}

bool menu_choose_game(bool audio_ready, bool allow_redux, GameVariant *choice) {
    if (!ready) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SaturnValley",
                                 "Could not initialize the game selector.", menu_window);
        return false;
    }
    if (!ImGui::GetIO().FontDefault && font_get_glyph(FONT_ID_NORMAL, 0))
        install_menu_font();
    apply_theme();
    const bool audible = audio_ready && settings_get(SETTING_MASTER_VOLUME) > 0;
    SelectorPage page = PAGE_MAIN;
    bool rejected = false;
    if (audible && settings_get(SETTING_STARTUP_JINGLE)) {
        platform_audio_selector_mix(true);
        change_music(MUSIC_NESSS_HOUSE);
    }
    bool available = allow_redux && profile_redux_ready();
    bool native = available && profile_redux_native();
#ifdef SV_ISOLATED_TEST
    selector_script_redux(&available, &native);
#endif
    int row = game_variant == GAME_REDUX ? 1 : 0;
    /* The old preview has EarthBound's story and maps, so it gets no visit */
    museum.both = native;
    museum.redux = game_variant == GAME_REDUX;
    randoms.allowed = allow_redux;
    int hold_move = 0, hold_slide = 0; /* a pad direction held in the Museum or on a code */
    Uint32 hold_at = 0;
    bool remember = settings_get(SETTING_SKIP_SELECTOR);
    bool launching = false;
    StickDirection stick = STICK_NONE;
    const Uint32 start = SDL_GetTicks();
    Uint32 selected = 0;
    float heat = 0, last = 0;
#ifdef __ANDROID__
    SelectorPrompt prompt = PROMPT_TAP;
#else
    SelectorPrompt prompt = PROMPT_KEYS;
#endif
    PadStyle pad_style = PADSTYLE_XBOX;
#ifdef __ANDROID__
    android_call("menuShown", true, ""); /* touch the menu itself, not the game's buttons */
#endif
    while (true) {
#ifdef __ANDROID__
        companion_tick(false);
#endif
        int previous = row;
        int cue = 0;
        auto play_random = [&](const char *code) {
            SDL_strlcpy(randoms.start, code, sizeof(randoms.start));
            launching = true;
            selected = SDL_GetTicks();
            cue = 1;
        };
#ifdef SV_ISOLATED_TEST
        const int shown = page == PAGE_SPRITES || page == PAGE_MUSIC || page == PAGE_ENEMY ? museum.pick[museum.kind] : row;
        if (selector_script_open() && !selector_script_step(shown, page)) return false;
#endif
        if (platform_input_quit_requested()) return false; /* told to stop from outside, as a launcher does */
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            input_handle_device_event(&e);
            ImGui_ImplSDL2_ProcessEvent(&e);
            if (e.type == SDL_QUIT || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE))
                return false;
            if (launching) continue;
            bool confirm = false, back = false, click = false, pointed = false;
            int move = 0, slide = 0;
            int turn_letter = 0; /* a click on the arrow above or below a letter */
            int turn_page = 0;
            bool turn_back = false; /* a click on the arrow left of a value */
            const bool viewer = page == PAGE_SPRITES || page == PAGE_MUSIC || page == PAGE_ENEMY;
            if (e.type == SDL_CONTROLLERBUTTONUP || e.type == SDL_CONTROLLERDEVICEREMOVED ||
                (e.type == SDL_CONTROLLERAXISMOTION && !input_menu_stick() &&
                 e.caxis.axis <= SDL_CONTROLLER_AXIS_LEFTY))
                hold_move = hold_slide = 0;
            const bool touch = (e.type == SDL_MOUSEMOTION && e.motion.which == SDL_TOUCH_MOUSEID) ||
                               ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) && e.button.which == SDL_TOUCH_MOUSEID);
            if (touch && swipe_page(page)) {
                bool turned = false;
                prompt = PROMPT_TAP;
                const bool tap = swipe_event(&e, page, &turned);
                if (turned) cue = 3;
                rush_follow(page, row);
                if (!tap) continue;
            }
            if (e.type == SDL_MOUSEWHEEL && page == PAGE_ENEMY && e.wheel.y) {
                if (museum_turn_page(e.wheel.y > 0 ? -1 : 1)) cue = 3;
            } else if (e.type == SDL_MOUSEWHEEL && viewer && e.wheel.y) {
                museum_scroll(e.wheel.y * (page == PAGE_MUSIC ? -2 : -1));
            } else if (e.type == SDL_MOUSEWHEEL && page == PAGE_RANDOM) {
                randoms.top = SDL_clamp(randoms.top - e.wheel.y, 0, randoms.count - random_view());
            } else if (e.type == SDL_MOUSEWHEEL && page == PAGE_RUSH_ONE) {
                rush.top = SDL_clamp(rush.top - e.wheel.y, 0, BOSS_RUSH_BOSSES - ONE_VIEW);
                rush_follow(page, row);
            } else if (e.type == SDL_MOUSEWHEEL && page == PAGE_RANDOM_GUIDE && e.wheel.y) {
                if (guide_turn(e.wheel.y > 0 ? -1 : 1)) cue = 3;
            } else if (e.type == SDL_MOUSEWHEEL && page == PAGE_RANDOM_CODE && e.wheel.y && row < CODE_LETTERS) {
                random_turn(row, e.wheel.y > 0 ? 1 : -1);
                cue = 3;
            } else if (e.type == SDL_KEYDOWN && e.key.repeat) {
                if (!viewer && page != PAGE_RANDOM_CODE && page != PAGE_RUSH_ONE) continue;
                const SDL_Keycode key = e.key.keysym.sym;
                move = (key == SDLK_DOWN) - (key == SDLK_UP);
                slide = (key == SDLK_RIGHT) - (key == SDLK_LEFT);
            } else if (e.type == SDL_KEYDOWN &&
                       (bindings_key_is(ACT_FULLSCREEN, e.key.keysym.scancode) ||
                        (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)))) {
                platform_video_toggle_fullscreen();
                continue;
            } else if (e.type == SDL_KEYDOWN && page == PAGE_RANDOM_CODE &&
                       random_key(&row, e.key.keysym.sym, e.key.keysym.mod)) {
                prompt = PROMPT_KEYS;
                cue = 3;
                continue;
            } else if (e.type == SDL_KEYDOWN && page == PAGE_SPRITES && museum.kind == MUSEUM_CHARACTERS &&
                       random_letter(e.key.keysym.sym, (SDL_GetTicks()-start)*.001f)) {
                prompt = PROMPT_KEYS;
                cue = 3;
                continue;
            } else if (e.type == SDL_KEYDOWN) {
                prompt = PROMPT_KEYS;
                switch (e.key.keysym.sym) {
                case SDLK_PAGEUP: turn_page = -1; break;
                case SDLK_PAGEDOWN: turn_page = 1; break;
                case SDLK_ESCAPE: back = true; break;
                case SDLK_UP: move = -1; break;
                case SDLK_DOWN: move = 1; break;
                case SDLK_LEFT: slide = -1; break;
                case SDLK_RIGHT: slide = 1; break;
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_x: case SDLK_SPACE: confirm = true; break;
                }
            } else if (e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_CONTROLLERAXISMOTION) {
                if (e.type == SDL_CONTROLLERAXISMOTION) {
                    const int axis = e.caxis.axis;
                    if (axis != SDL_CONTROLLER_AXIS_LEFTX && axis != SDL_CONTROLLER_AXIS_LEFTY) continue;
                    const StickDirection was = stick;
                    stick = input_menu_stick();
                    if (!stick || stick == was) continue;
                    move = (stick == STICK_DOWN) - (stick == STICK_UP);
                    slide = (stick == STICK_RIGHT) - (stick == STICK_LEFT);
                } else {
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) turn_page = -1;
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) turn_page = 1;
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) move = -1;
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) move = 1;
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT) slide = -1;
                    if (e.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) slide = 1;
                    /* By label, as in the game: A confirms and B backs out,
                     * so on Nintendo pads A is the right button */
                    SDL_GameController *pad = SDL_GameControllerFromInstanceID(e.cbutton.which);
                    int padin = bindings_pad_input_from_sdl(e.cbutton.button,
                                                            pad ? bindings_pad_style(pad) : PADSTYLE_XBOX);
                    confirm = padin == SDL_CONTROLLER_BUTTON_A || padin == SDL_CONTROLLER_BUTTON_START;
                    back = padin == SDL_CONTROLLER_BUTTON_B;
                }
                if (move || slide) {
                    hold_move = move;
                    hold_slide = slide;
                    hold_at = SDL_GetTicks() + 400;
                }
                prompt = PROMPT_PAD;
                const int glyphs = settings_get(SETTING_GLYPHS);
                SDL_GameController *used = SDL_GameControllerFromInstanceID(
                    e.type == SDL_CONTROLLERBUTTONDOWN ? e.cbutton.which : e.caxis.which);
                pad_style = glyphs == GLYPHS_AUTO || glyphs == GLYPHS_KEYBOARD
                          ? (used ? bindings_pad_style(used) : PADSTYLE_XBOX) : pad_style_of((GlyphStyle)glyphs);
            } else if (e.type == SDL_MOUSEMOTION || (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT)) {
                int w, h;
                SDL_GetWindowSize(menu_window, &w, &h);
                click = e.type == SDL_MOUSEBUTTONDOWN;
                if (!click && !e.motion.xrel && !e.motion.yrel) continue;
                const SelectorLayout layout(w,h,page);
                int hit = layout.hit(click ? e.button.x : e.motion.x, click ? e.button.y : e.motion.y);
                if (hit < 0) continue;
                if (click && page == PAGE_RANDOM_CODE && hit < CODE_LETTERS) {
                    const float y = (e.button.y - layout.top) / layout.scale - layout.item(hit).y;
                    turn_letter = y < 13 ? 1 : y >= 35 ? -1 : 0;
                }
                if (page == PAGE_RANDOM_GUIDE) {
                    if (click && hit > GUIDE_BACK && guide_turn(hit == GUIDE_NEXT ? 1 : -1)) cue = 3;
                    if (hit > GUIDE_BACK || (!click && hit != GUIDE_BACK)) continue;
                }
                if (page == PAGE_RUSH && hit >= RUSH_TABS) {
                    if (!click || rush.run.rules == hit - RUSH_TABS) continue;
                    rush.run.rules = hit - RUSH_TABS;
                    cue = 3;
                    continue;
                }
                if (page == PAGE_RANDOM_NEW) {
                    /* On the way to its rows the pointer may cross other tabs: only a click opens one */
                    if (!click && hit < TAB_SURPRISE) continue;
                    const SDL_Rect r = layout.item(hit);
                    const float x = (e.button.x - layout.left) / layout.scale - (r.x + r.w - VALUE_WIDTH);
                    turn_back = click && x >= 0 && x < 14;
                }
                row = hit;
                pointed = true;
                prompt = (click ? e.button.which : e.motion.which) == SDL_TOUCH_MOUSEID ? PROMPT_TAP : PROMPT_CLICK;
                confirm = click;
            }
            const int count = SelectorLayout(1,1,page).rows;
            if (page == PAGE_ENEMY) {
                if (back || (click && row == count-1)) {
                    page = PAGE_SPRITES;
                    row = 0;
                    cue = 2;
                } else if (click) {
                    if (museum_turn_page(row == ENEMY_NEXT ? 1 : -1)) cue = 3;
                    if (prompt == PROMPT_TAP) row = ENEMY_BACK; /* a finger doesn't stay on the arrow */
                } else if (museum_turn_page(slide ? slide : move ? move : turn_page)) {
                    cue = 3;
                }
                continue;
            }
            if (viewer) {
                /* What the pointer is on: a sprite, a song, or nothing */
                const int spot = !pointed || row >= count-1 ? -1 : page == PAGE_MUSIC ? song_at(museum.top + row) :
                                 museum.top * museum_columns() + row;
                if (spot >= 0 && spot < viewer_count() && spot != museum.pick[museum.kind]) {
                    museum.pick[museum.kind] = spot;
                    museum.since = (SDL_GetTicks()-start)*.001f;
                    cue = 3;
                }
                const bool characters = museum.kind == MUSEUM_CHARACTERS;
                if (back || (click && row == count-1)) {
                    if (characters) random_picked_one(false);
                    row = characters ? randoms.hero : (int)museum.kind;
                    page = characters ? PAGE_RANDOM_PARTY : PAGE_MUSEUM;
                    cue = 2;
                    continue;
                }
                if (characters && confirm && (!click || (spot >= 0 && spot < viewer_count()))) {
                    random_picked_one(true);
                    row = randoms.hero;
                    page = PAGE_RANDOM_PARTY;
                    cue = 1;
                    continue;
                }
                MuseumEnemy marked;
                if (page == PAGE_SPRITES && confirm && museum_marked_enemy(&marked) &&
                    (!click || (spot >= 0 && spot < viewer_count()))) {
                    page = PAGE_ENEMY;
                    row = ENEMY_BACK;
                    cue = 1;
                    continue;
                }
                if (page == PAGE_MUSIC && confirm && (!click || spot >= 0)) museum_play(museum.pick[MUSEUM_MUSIC], audible);
                if (turn_page && museum_page(turn_page, (SDL_GetTicks()-start)*.001f)) cue = 3;
                if (museum_browse(move, slide, (SDL_GetTicks()-start)*.001f)) cue = 3;
                continue;
            }
            if (page == PAGE_RANDOM_CODE) {
                RandomizerOptions o;
                if (back || (confirm && row == CODE_BACK)) {
                    page = PAGE_RANDOM;
                    row = RANDOM_ENTER;
                    cue = 2;
                } else if (slide) {
                    row = (row + slide + count) % count;
                } else if (row < CODE_LETTERS && (move || turn_letter)) {
                    random_turn(row, move ? -move : turn_letter);
                    cue = 3;
                } else if (move < 0) {
                    row = CODE_LETTERS - 1;
                } else if (confirm && row < CODE_LETTERS) {
                    row += !click;
                } else if (confirm && random_code_problem(native, &o)) {
                    cue = 125;
                } else if (confirm) {
                    char code[RANDOMIZER_CODE_SIZE];
                    randomizer_code(&o, code);
                    play_random(code);
                }
                continue;
            }
            if (page == PAGE_RANDOM_PARTY) {
                if (back || (confirm && row == PARTY_BACK)) {
                    museum_forget_pictures();
                    page = PAGE_RANDOM_NEW;
                    row = randoms.from;
                    cue = 2;
                } else if (confirm && row == PARTY_FOLDER) {
                    characters_open_folder();
                    cue = 1;
                } else if (confirm) {
                    /* There may be more since the page opened */
                    if (characters_scan()) {
                        random_browse(row, (SDL_GetTicks()-start)*.001f);
                        page = PAGE_SPRITES;
                        row = 0;
                    }
                    cue = characters_count() ? 1 : 125;
                } else if (row >= CHARACTER_HEROES) {
                    row = move ? move < 0 ? CHARACTER_HEROES - 1 : 0 :
                          slide && PARTY_FOLDER >= 0 ? PARTY_FOLDER + PARTY_BACK - row : row;
                } else if (move) {
                    row = row + move < 0 ? (int)CHARACTER_HEROES : row + move;
                }
                continue;
            }
            if (page == PAGE_RANDOM_GUIDE) {
                if (back || (confirm && row == GUIDE_BACK)) {
                    page = guide.from;
                    row = guide_mark(page);
                    cue = 2;
                } else if (move || click) {
                    row = (row + move + GUIDE_BACK + 1) % (GUIDE_BACK + 1);
                    if (row != GUIDE_BACK && row != guide.topic) {
                        guide.topic = row;
                        guide.page = 0;
                    }
                } else if ((slide || turn_page || confirm) && guide_turn(slide ? slide : turn_page ? turn_page : 1)) {
                    cue = 3;
                }
                continue;
            }
            if (confirm && (page == PAGE_RANDOM || page == PAGE_RANDOM_NEW) && row == guide_mark(page)) {
                guide_open(page);
                page = PAGE_RANDOM_GUIDE;
                row = GUIDE_BASICS;
                cue = 1;
                continue;
            }
            if (page == PAGE_RANDOM_NEW) {
                const int setting = random_setting(row);
                if (setting >= 0) {
                    if (back) {
                        row = randoms.tab;
                        cue = 2;
                    } else if (setting == NEW_CHARACTERS && confirm) {
                        random_open_party(row);
                        page = PAGE_RANDOM_PARTY;
                        row = 0;
                        cue = 1;
                    } else if (move) {
                        row = TAB_ROWS + (row - TAB_ROWS + move + count - TAB_ROWS) % (count - TAB_ROWS);
                    } else if (confirm || (slide && setting != NEW_SAVE && setting != NEW_CHARACTERS)) {
                        cue = random_change(setting, slide ? slide : turn_back ? -1 : 1) ? 122 : 125;
                    }
                } else if (back || (confirm && row == TAB_BACK)) {
                    page = PAGE_RANDOM;
                    row = RANDOM_NEW;
                    cue = 2;
                } else if (confirm && row == TAB_SURPRISE) {
                    random_surprise();
                    cue = 122;
                } else if (confirm && row == TAB_START) {
                    if (random_ready()) {
                        char code[RANDOMIZER_CODE_SIZE];
                        randomizer_new_code(randoms.next, code);
                        play_random(code);
                    } else {
                        random_open_party(row);
                        page = PAGE_RANDOM_PARTY;
                        row = 0;
                        cue = 1;
                    }
                } else {
                    row = (row + move + TAB_ROWS) % TAB_ROWS;
                    if (row < TAB_SURPRISE) randoms.tab = row;
                    if (slide > 0 || (confirm && !click)) row = TAB_ROWS;
                    if (confirm) cue = 1;
                }
                continue;
            }
            if (page == PAGE_RANDOM && random_scroll(row, move)) {
                cue = 3;
                continue;
            }
            if (page == PAGE_EXTRA) {
                if (move) row = row == EXTRA_BACK ? (int)EXTRA_RANDOM : (int)EXTRA_BACK;
                else if (slide && row != EXTRA_BACK) row = slide < 0 ? EXTRA_RANDOM : EXTRA_RUSH;
                if (back || (confirm && row == EXTRA_BACK)) {
                    page = PAGE_MAIN;
                    row = ROW_EXTRA;
                    cue = 2;
                } else if (confirm && row == EXTRA_RANDOM) {
                    random_open(native);
                    page = PAGE_RANDOM;
                    row = randoms.count ? RANDOM_SAVED : RANDOM_NEW;
                    cue = 1;
                } else if (confirm) {
                    rush_show(native && game_variant == GAME_REDUX);
                    page = PAGE_RUSH;
                    row = 0;
                    cue = 1;
                }
                continue;
            }
            if (page == PAGE_RUSH) {
                const int turn = turn_page ? turn_page : row < BOSS_RUSH_COURSES ? slide : 0;
                if (turn) {
                    rush.run.rules = (rush.run.rules + turn + BOSS_RUSH_RULES) % BOSS_RUSH_RULES;
                    cue = 3;
                } else if (slide) {
                    row = SDL_clamp(row + slide, (int)RUSH_ONE, (int)RUSH_BACK);
                } else if (move) {
                    row = row >= RUSH_ONE ? move > 0 ? 0 : BOSS_RUSH_COURSES - 1 : row + move < 0 ? (int)RUSH_ONE : row + move;
                } else if (back || (confirm && row == RUSH_BACK)) {
                    shuffle_deal();
                    page = PAGE_EXTRA;
                    row = EXTRA_RUSH;
                    cue = 2;
                } else if (confirm && row == RUSH_GAME) {
                    if (native) rush_show(!rush.run.redux);
                    cue = native ? 122 : 125;
                } else if (confirm && row == RUSH_ONE) {
                    const bool ok = rush_open_bosses(audible, audio_ready);
                    if (ok) {
                        page = PAGE_RUSH_ONE;
                        row = rush_mark(rush.boss);
                    }
                    cue = ok ? 1 : 125;
                } else if (confirm) {
                    rush.run.course = row + 1;
                    launching = true;
                    selected = SDL_GetTicks();
                    cue = 1;
                }
                continue;
            }
            if (page == PAGE_RUSH_ONE) {
                const int leap = slide ? slide : turn_page;
                if (back || (confirm && row == ONE_BACK)) {
                    museum_forget_pictures();
                    page = PAGE_RUSH;
                    row = RUSH_ONE;
                    cue = 2;
                } else if (row == ONE_BACK && (move || leap)) {
                    row = rush_mark(move + leap > 0 ? 0 : BOSS_RUSH_BOSSES - 1);
                } else if (leap) {
                    row = rush_mark(rush.boss + leap * ONE_VIEW);
                    cue = 3;
                } else if (move) {
                    const int boss = rush.boss + move;
                    row = boss < 0 || boss >= BOSS_RUSH_BOSSES ? (int)ONE_BACK : rush_mark(boss);
                    cue = 3;
                } else if (row < ONE_VIEW) {
                    rush.boss = rush.top + row; /* where the pointer is */
                    if (confirm) {
                        rush.run.course = BOSS_RUSH_COURSES + 1 + rush.boss;
                        rush.run.rules = BOSS_RUSH_NORMAL;
                        launching = true;
                        selected = SDL_GetTicks();
                        cue = 1;
                    }
                }
                continue;
            }
            if (page != PAGE_MAIN) {
                row = (row + move + count) % count;
            } else if (!click && (move || slide)) {
                /* Left and right walk along the cards or the bar; up and down switch between them */
                const bool bar = row >= ROW_COMPARE;
                if (row == ROW_UPDATE) row = move < 0 ? (int)ROW_COMPARE : row;
                else if (move > 0 && bar && count > ROW_UPDATE) row = ROW_UPDATE;
                else if (move) row = bar ? SDL_min(row - ROW_COMPARE, (int)ROW_EXTRA) : ROW_COMPARE + row;
                else row = SDL_clamp(row + slide, bar ? (int)ROW_COMPARE : (int)ROW_EARTHBOUND,
                                     bar ? (int)ROW_QUIT : (int)ROW_EXTRA);
            }
            /* Back goes to Quit Game first; only Back on Quit Game quits */
            if (back && page == PAGE_MAIN) {
                if (row == ROW_QUIT) return false;
                row = ROW_QUIT;
                continue;
            }
            if (confirm && page == PAGE_MAIN && row == ROW_QUIT) return false;
            if (confirm && page == PAGE_MAIN && row == ROW_UPDATE) {
                update_open_page();
                cue = 1;
                continue;
            }
            if (row != ROW_REDUX || page != PAGE_MAIN) rejected = false;
            if (page == PAGE_RANDOM) {
                const char *code = random_saved(row);
                RandomizerOptions o;
                if (back || (confirm && row == count-2)) {
                    shuffle_deal();
                    page = PAGE_EXTRA;
                    row = EXTRA_RANDOM;
                    cue = 2;
                } else if (confirm && code) {
                    if (randomizer_parse(code, &o) && (native || !o.redux)) play_random(code);
                    else cue = 125;
                } else if (confirm) {
                    page = row == RANDOM_NEW ? PAGE_RANDOM_NEW : PAGE_RANDOM_CODE;
                    randoms.tab = TAB_ADVENTURE;
                    row = 0;
                    cue = 1;
                }
                continue;
            }
            if (page == PAGE_MUSEUM) {
                const bool turn = museum.both && row == MUSEUM_ROW_GAME && (confirm || slide);
                if (back || (confirm && row == count-1)) {
                    museum_exit(audible, audio_ready);
                    page = PAGE_MAIN;
                    row = ROW_MUSEUM;
                    cue = 2;
                } else if (turn) {
                    cue = museum_enter(!museum.redux, audio_ready) ? 122 : 125;
                } else if (confirm) {
                    museum.kind = (MuseumKind)row;
                    page = museum.kind == MUSEUM_MUSIC ? PAGE_MUSIC : PAGE_SPRITES;
                    museum.top = 0;
                    museum_follow();
                    museum.since = (SDL_GetTicks()-start)*.001f;
                    row = 0;
                    cue = 1;
                }
                continue;
            }
            if (page != PAGE_MAIN && (back || confirm)) {
                if (back || row == count-1) {
                    row = page == PAGE_OPTIONS ? ROW_OPTIONS : ROW_COMPARE;
                    page = PAGE_MAIN;
                    cue = 2; // Soft horizontal cursor cue for Back.
                } else if (page == PAGE_OPTIONS && row == OPTION_REMEMBER) {
                    remember = !remember; /* saved with the choice */
                    cue = 122;
                } else {
                    SettingId id = selector_options[row-OPTION_FIRST];
                    settings_set(id, !settings_get(id));
                    if (id == SETTING_STARTUP_JINGLE && audible) {
                        platform_audio_selector_mix(settings_get(id));
                        if (settings_get(id)) change_music(MUSIC_NESSS_HOUSE);
                        else stop_music();
                    }
                    cue = 122;
                }
                continue;
            }
            if (page != PAGE_MAIN) continue;
            if (confirm && row == ROW_EXTRA) {
                if (randoms.allowed) {
                    shuffle_deal();
                    page = PAGE_EXTRA;
                    row = EXTRA_RANDOM;
                }
                cue = randoms.allowed ? 1 : 125;
                continue;
            }
            if (confirm && row == ROW_MUSEUM) {
                const bool ok = museum_enter(native && game_variant == GAME_REDUX, audio_ready);
                if (ok) {
                    page = PAGE_MUSEUM;
                    row = 0;
                }
                cue = ok ? 1 : 125;
                continue;
            }
            if (confirm && (row == ROW_OPTIONS || row == ROW_COMPARE)) {
                page = row == ROW_OPTIONS ? PAGE_OPTIONS : PAGE_COMPARE;
                row = 0;
                cue = 1;
                continue;
            }
#ifdef __ANDROID__
            if (confirm && row == ROW_REDUX && !available && android_call("openSetup", true, ""))
                return false;
#endif
            if (confirm && row == ROW_REDUX) rejected = !available;
            // File select cursor, naming backspace, text input and confirm.
            if (confirm) cue = rejected ? 125 : 1;
            if (confirm && (row == 0 || (row == 1 && available))) {
                *choice = row == 1 ? GAME_REDUX : GAME_EARTHBOUND;
                launching = true;
                selected = SDL_GetTicks();
            }
        }
        if ((hold_move || hold_slide) && (page == PAGE_SPRITES || page == PAGE_MUSIC || page == PAGE_ENEMY) &&
            SDL_TICKS_PASSED(SDL_GetTicks(), hold_at)) {
            hold_at = SDL_GetTicks() + 90;
            if (page == PAGE_ENEMY ? museum_turn_page(hold_slide ? hold_slide : hold_move)
                                   : museum_browse(hold_move, hold_slide, (SDL_GetTicks()-start)*.001f)) cue = 3;
        }
        if (hold_move && page == PAGE_RUSH_ONE && row < ONE_VIEW && SDL_TICKS_PASSED(SDL_GetTicks(), hold_at)) {
            hold_at = SDL_GetTicks() + 90;
            row = rush_mark(rush.boss + hold_move);
        }
        if (hold_move && page == PAGE_RANDOM_CODE && row < CODE_LETTERS && SDL_TICKS_PASSED(SDL_GetTicks(), hold_at)) {
            hold_at = SDL_GetTicks() + 90;
            random_turn(row, -hold_move);
            cue = 3;
        }
        if (audible && settings_get(SETTING_SELECTOR_SOUNDS) && (cue || previous != row))
            play_sfx(cue ? cue : 3);
        if (audible)
            audio_process_sfx_queue();
        Uint32 now = SDL_GetTicks();
        float t = (now-start)*.001f;
        heat += (((page == PAGE_MAIN && row == ROW_REDUX) || (page >= PAGE_MUSEUM && museum.redux) ||
                  (page == PAGE_RANDOM_NEW && randoms.next.redux) || ((page == PAGE_RUSH || page == PAGE_RUSH_ONE) && rush.run.redux) ? 1.f : 0.f) - heat) * SDL_min(1.f, (t-last)*8);
        swipe_roll(page, SDL_min(.1f, t-last));
        rush_follow(page, row);
        last = t;
        float fade = launching ? SDL_min(1.f,(now-selected)/250.f) : SDL_max(0.f,1.f-t*4);
        bool still = settings_get(SETTING_REDUCE_SELECTOR_MOTION);
        selector_draw(row, remember, page, rejected, available, native, prompt, pad_style, audible, still ? 0 : t,
                      still ? 0 : heat, still ? 0 : fade);
        if (launching && fade >= 1) break;
        Uint32 elapsed = SDL_GetTicks()-now;
        if (elapsed < 16) SDL_Delay(16-elapsed);
    }
#ifdef __ANDROID__
    android_call("menuShown", false, "");
#endif
    if (menu_route()) return true; /* leaves the startup choice alone */
    if (allow_redux) profile_remember(*choice, remember);
    if (*choice == game_variant)
        settings_set(SETTING_SKIP_SELECTOR, remember);
    if (hint_until) hint_until = SDL_GetTicks() + 8000;
    return true;
}
