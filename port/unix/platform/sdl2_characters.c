#include "sdl2_characters.h"
#include "sdl2_backups.h"
#include "sdl2_fs.h"
#include "sdl2_png.h"
#include "sdl2_profile.h"
#include "data/asset_pack.h"
#include "data/assets.h"
#include "entity/sprite.h"
#include "game/randomizer_internal.h"
#include <SDL.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_CHARACTERS = 4096, DEPTH = 5, FRAMES = 16, SHEET_SIDE = 4, WALKING = 1, CLIMBING = 17, CLIMBING_ON = 21 };

typedef struct {
    char name[CHARACTER_NAME];
    char *path; /* its folder, or its only sheet */
    bool folder;
    bool ours;  /* the path is one in characters.zip */
} Character;
static Character *characters;
static int count, room;
static CharacterPicks playing;

/* ---- The folder ---- */

static bool characters_folder(char *out, size_t size) {
    if (!profile_shared_path("characters", out, size))
        return false;
    make_dir(out);
    return true;
}

static void add_character(const char *name, size_t length, const char *path, bool folder, bool ours) {
    if (count >= MAX_CHARACTERS || !length || length >= CHARACTER_NAME)
        return;
    if (count == room) {
        Character *grown = realloc(characters, (size_t)(room * 2 + 64) * sizeof(*characters));
        if (!grown)
            return;
        characters = grown;
        room = room * 2 + 64;
    }
    Character *c = &characters[count];
    c->path = SDL_strdup(path);
    if (!c->path)
        return;
    memcpy(c->name, name, length);
    c->name[length] = '\0';
    c->folder = folder;
    c->ours = ours;
    count++;
}

static bool exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

/* A sheet on its own, named after somebody: big enough for a person who walks */
static bool lone_sheet(const char *path) {
    uint8_t head[24] = {0};
    FILE *f = fopen(path, "rb");
    const bool read = f && fread(head, 1, sizeof(head), f) == sizeof(head);
    if (f)
        fclose(f);
    return read && !memcmp(head + 1, "PNG", 3) && head[18] == 0 && head[19] == 64 && head[22] == 0 && head[23] == 96;
}

static void look_in(const char *path, const char *name, int depth) {
    char next[1200];
    snprintf(next, sizeof(next), "%.1000s/001.png", path);
    if (depth && exists(next)) {
        add_character(name, strlen(name), path, true, false);
        return;
    }
    DIR *d = opendir(path);
    const struct dirent *e;
    while (d && (e = readdir(d)) != NULL) {
        const char *entry = e->d_name, *end = strrchr(entry, '.');
        const size_t length = strlen(entry);
        /* "themes" has sheets for holidays, for people who are there already */
        if (entry[0] == '.' || strlen(path) + length + 2 > 1000 || !strcmp(entry, "themes") || !strcmp(entry, "node_modules"))
            continue;
        snprintf(next, sizeof(next), "%.900s/%.255s", path, entry);
        if (end && !SDL_strcasecmp(end, ".png")) {
            if (strspn(entry, "0123456789") < (size_t)(end - entry) && lone_sheet(next))
                add_character(entry, (size_t)(end - entry), next, false, false);
        } else if (depth < DEPTH) {
            look_in(next, entry, depth + 1);
        }
    }
    if (d)
        closedir(d);
}

/* ---- characters.zip ---- */

/* It is in memory once it was needed. The build makes it, but it is a file like
 * any other by then, so its lengths are checked too. */
typedef struct {
    char name[96];
    const uint8_t *data;
    size_t packed, size;
    bool deflated;
} Entry;
static Entry *entries;
static int entry_count;

static void open_zip(void) {
    enum { END = 22, LISTED = 46, LOCAL = 30 };
    static bool tried;
    char path[1200];
    if (tried)
        return;
    tried = true;
#ifdef __ANDROID__
    char *base = SDL_strdup(""); /* SDL finds it inside the app */
#else
    char *base = SDL_GetBasePath();
#endif
    if (!base)
        return;
    snprintf(path, sizeof(path), "%.1100scharacters.zip", base);
    SDL_free(base);
    size_t size = 0;
    uint8_t *zip = SDL_LoadFile(path, &size); /* kept: the entries point into it */
    size_t end = size;
    while (end >= END && memcmp(zip + end - END, "PK\5\6", 4) != 0)
        end--;
    if (end < END) {
        SDL_Log("No characters in %s", path);
        SDL_free(zip);
        return;
    }
    const int listed = (int)get16(zip + end - END + 10);
    size_t at = get32(zip + end - END + 16);
    entries = calloc((size_t)listed + 1, sizeof(*entries));
    for (int i = 0; entries && i < listed; i++) {
        if (at > size || size - at < LISTED || memcmp(zip + at, "PK\1\2", 4) != 0)
            break;
        const uint8_t *head = zip + at;
        const size_t length = get16(head + 28), local = get32(head + 42);
        if (size - at - LISTED < length)
            break;
        at += LISTED + length + get16(head + 30) + get16(head + 32);
        Entry *e = &entries[entry_count];
        e->packed = get32(head + 20);
        e->size = get32(head + 24);
        e->deflated = get16(head + 10) == 8;
        if (length >= sizeof(e->name) || local > size || size - local < LOCAL)
            continue;
        const size_t start = local + LOCAL + get16(zip + local + 26) + get16(zip + local + 28);
        if (!e->size || e->size > 1 << 20 || start > size || size - start < e->packed || (!e->deflated && e->packed != e->size))
            continue;
        memcpy(e->name, head + LISTED, length);
        e->name[length] = '\0';
        e->data = zip + start;
        entry_count++;
    }
}

/* Every "somebody/001.png", and every sheet that is named after somebody */
static void look_in_zip(void) {
    static const char walking[] = "/001.png";
    open_zip();
    for (int i = 0; i < entry_count; i++) {
        char path[sizeof(entries->name)];
        SDL_strlcpy(path, entries[i].name, sizeof(path));
        char *file = strrchr(path, '/'), *end = strrchr(path, '.');
        const bool folder = file && !strcmp(file, walking);
        if (folder)
            *file = '\0';
        else if (!file || !end || end < file || SDL_isdigit(file[1]))
            continue;
        const char *slash = strrchr(path, '/'), *name = slash ? slash + 1 : path;
        add_character(name, folder ? strlen(name) : (size_t)(end - name), path, folder, true);
    }
}

static uint32_t *read_zipped(const char *path, int max_size, int *w, int *h) {
    for (int i = 0; i < entry_count; i++) {
        const Entry *e = &entries[i];
        if (strcmp(e->name, path) != 0)
            continue;
        if (!e->deflated)
            return png_decode(e->data, e->size, max_size, w, h);
        uint8_t *file = malloc(e->size);
        uint32_t *pixels = file && inflate_all(e->data, e->packed, file, e->size) ?
                           png_decode(file, e->size, max_size, w, h) : NULL;
        free(file);
        return pixels;
    }
    return NULL;
}

/* The player's own come before ours with the same name */
static int by_name(const void *a, const void *b) {
    const Character *x = a, *y = b;
    const int order = SDL_strcasecmp(x->name, y->name);
    return order ? order : x->ours != y->ours ? x->ours - y->ours : strcmp(x->path, y->path);
}

int characters_scan(void) {
    char path[1024];
    while (count)
        SDL_free(characters[--count].path);
    look_in_zip();
    if (characters_folder(path, sizeof(path)))
        look_in(path, "", 0);
    if (count)
        qsort(characters, (size_t)count, sizeof(*characters), by_name);
    /* The first of those with the same name */
    int kept = 0;
    for (int i = 0; i < count; i++) {
        if (kept && !SDL_strcasecmp(characters[kept - 1].name, characters[i].name))
            SDL_free(characters[i].path);
        else
            characters[kept++] = characters[i];
    }
    return count = kept;
}

int characters_count(void) { return count; }
const char *characters_name(int index) { return index >= 0 && index < count ? characters[index].name : ""; }

int characters_find(const char *name) {
    for (int i = 0; i < count; i++)
        if (!SDL_strcasecmp(characters[i].name, name))
            return i;
    return -1;
}

void characters_caption(const char *name, char *out, size_t size) {
    size_t n = 0;
    for (const char *c = name; *c && n + 2 < size; c++) {
        if (c > name && *c >= 'A' && *c <= 'Z' && c[-1] >= 'a' && c[-1] <= 'z')
            out[n++] = ' ';
        out[n++] = *c == '_' ? ' ' : *c;
    }
    if (size)
        out[n] = '\0';
}

void characters_open_folder(void) {
    char path[1024];
    if (characters_folder(path, sizeof(path)))
        open_folder(path);
}

/* ---- Sheets ---- */

/* Sixteen frames in the game's own order: two for up, right, down and left,
 * then for up right, down right, down left and up left. */
typedef struct {
    int width, height; /* of a frame */
    int palette;
    uint8_t frame[FRAMES];           /* the one to show for each: some sheets leave the last ones empty */
    uint8_t pixels[128 * 4 * 128 * 4]; /* row by row, 0 is clear */
} Sheet;

static bool empty_frame(const Sheet *s, int frame) {
    const int stride = s->width * SHEET_SIDE;
    const uint8_t *from = s->pixels + (frame / SHEET_SIDE * s->height) * stride + frame % SHEET_SIDE * s->width;
    for (int y = 0; y < s->height; y++)
        for (int x = 0; x < s->width; x++)
            if (from[y * stride + x])
                return false;
    return true;
}

static int color_distance(uint32_t pixel, unsigned color) {
    const int r = (int)(pixel >> 19 & 31) - (int)(color & 31), g = (int)(pixel >> 11 & 31) - (int)(color >> 5 & 31),
              b = (int)(pixel >> 3 & 31) - (int)(color >> 10 & 31);
    return r * r + g * g + b * b;
}

static int nearest(uint32_t pixel, const uint8_t *colors, int *distance) {
    int best = 1;
    *distance = 1 << 20;
    for (int i = 1; i < 16; i++) {
        const int now = color_distance(pixel, get16(colors + i * 2));
        if (now < *distance) {
            *distance = now;
            best = i;
        }
    }
    return best;
}

/* Colors become those of the one of the game's eight sprite palettes that suits the sheet best */
static bool read_sheet(int index, int number, Sheet *s) {
    const Character *c = &characters[index];
    char path[1200];
    int w, h;
    if (!c->folder && number != WALKING)
        return false;
    if (c->folder)
        snprintf(path, sizeof(path), "%.1000s/%03d.png", c->path, number);
    else
        snprintf(path, sizeof(path), "%.1000s", c->path);
    const uint8_t *colors = ASSET_DATA(ASSET_SPRITE_GROUP_PALETTES_PAL);
    if (!colors || ASSET_SIZE(ASSET_SPRITE_GROUP_PALETTES_PAL) < 8 * 32)
        return false;
    uint32_t *pixels = c->ours ? read_zipped(path, 128 * SHEET_SIDE, &w, &h)
                               : png_read(path, 128 * SHEET_SIDE, &w, &h);
    if (!pixels)
        return false;
    s->width = w / SHEET_SIDE;
    s->height = h / SHEET_SIDE;
    const bool fits = w % (8 * SHEET_SIDE) == 0 && h % (8 * SHEET_SIDE) == 0;
    /* A sheet has few colors: go through each once */
    static uint32_t seen[256];
    int kinds = 0;
    uint64_t least = UINT64_MAX;
    for (int i = 0; fits && i < w * h; i++) {
        int k = 0;
        while (k < kinds && seen[k] != pixels[i])
            k++;
        if (k == kinds && kinds < 256 && pixels[i] >> 31)
            seen[kinds++] = pixels[i];
    }
    for (int p = 0; p < 8; p++) {
        uint64_t sum = 0;
        for (int k = 0; k < kinds; k++) {
            int distance;
            nearest(seen[k], colors + p * 32, &distance);
            sum += (uint64_t)distance;
        }
        if (sum < least) {
            least = sum;
            s->palette = p;
        }
    }
    uint32_t last = 0;
    int last_color = 0, distance;
    for (int i = 0; fits && i < w * h; i++) {
        if (!i || pixels[i] != last)
            last_color = pixels[i] >> 31 ? nearest(pixels[i], colors + s->palette * 32, &distance) : 0;
        last = pixels[i];
        s->pixels[i] = (uint8_t)last_color;
    }
    free(pixels);
    if (!fits || !kinds)
        return false;
    /* Without its own frames, a diagonal is the side it goes to */
    enum { RIGHT = 2, DOWN = 4, LEFT = 6 };
    static const uint8_t sides[FRAMES / 4] = {RIGHT, RIGHT, LEFT, LEFT};
    for (int i = 0; i < FRAMES; i++) {
        const int side = i < FRAMES / 2 ? DOWN : sides[i / 2 - FRAMES / 4];
        s->frame[i] = (uint8_t)(!empty_frame(s, i) ? i : !empty_frame(s, i ^ 1) ? i ^ 1 :
                                !empty_frame(s, side + i % 2) ? side + i % 2 : side);
    }
    return true;
}

bool characters_picture(int index, int facing, int step, MuseumPicture *out) {
    static Sheet sheet;
    const uint8_t *colors = ASSET_DATA(ASSET_SPRITE_GROUP_PALETTES_PAL);
    if (index < 0 || index >= count || !read_sheet(index, WALKING, &sheet))
        return false;
    const int frame = sheet.frame[(facing & 3) * 2 + (step & 1)], stride = sheet.width * SHEET_SIDE;
    out->width = sheet.width;
    out->height = sheet.height;
    for (int y = 0; y < sheet.height; y++)
        memcpy(out->pixels + y * sheet.width,
               sheet.pixels + (frame / SHEET_SIDE * sheet.height + y) * stride + frame % SHEET_SIDE * sheet.width,
               (size_t)sheet.width);
    for (int i = 0; i < 16; i++)
        out->palette[i] = (uint16_t)get16(colors + sheet.palette * 32 + i * 2);
    return true;
}

/* ---- Who is picked ---- */

static const char *const heroes[CHARACTER_HEROES] = {"Ness", "Paula", "Jeff", "Poo"};

static void read_picks(const char *path, CharacterPicks *picks) {
    char line[128];
    memset(picks, 0, sizeof(*picks));
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *name = strchr(line, '=');
        for (int i = 0; name && i < CHARACTER_HEROES; i++)
            if (!strncmp(line, heroes[i], strlen(heroes[i])) && line + strlen(heroes[i]) == name)
                SDL_strlcpy(picks->name[i], name + 1, CHARACTER_NAME);
    }
    if (f)
        fclose(f);
}

static void write_picks(const char *path, const CharacterPicks *picks) {
    FILE *f = fopen(path, "w");
    for (int i = 0; f && i < CHARACTER_HEROES; i++)
        fprintf(f, "%s=%s\n", heroes[i], picks->name[i]);
    if (f && fclose(f) != 0)
        SDL_Log("Could not save who the characters look like");
}

void characters_load(CharacterPicks *picks) {
    char path[1024];
    memset(picks, 0, sizeof(*picks));
    if (profile_shared_path("characters.txt", path, sizeof(path)))
        read_picks(path, picks);
}

void characters_save(const CharacterPicks *picks) {
    char path[1024];
    if (profile_shared_path("characters.txt", path, sizeof(path)))
        write_picks(path, picks);
}

void characters_begin(const char *folder, bool fresh, uint32_t seed) {
    char path[1200];
    snprintf(path, sizeof(path), "%.1000s/characters.txt", folder);
    if (!fresh) {
        read_picks(path, &playing);
        return;
    }
    characters_load(&playing);
    Random random = random_stream(seed, 200);
    for (int i = 0; i < CHARACTER_HEROES; i++) {
        if (strcmp(playing.name[i], CHARACTER_RANDOM) != 0)
            continue;
        if (!count)
            characters_scan();
        bool taken = true;
        for (int tries = 0; taken && tries < 100; tries++) {
            SDL_strlcpy(playing.name[i], count ? characters_name((int)random_below(&random, (size_t)count)) : "", CHARACTER_NAME);
            taken = false;
            for (int j = 0; j < CHARACTER_HEROES; j++)
                taken = taken || (j != i && playing.name[i][0] && !SDL_strcasecmp(playing.name[j], playing.name[i]));
        }
    }
    write_picks(path, &playing);
}

const char *characters_picked(int hero) { return playing.name[hero]; }

/* ---- Into the game ---- */

#ifdef EB_RUNTIME_ASSETS
enum { BANK = 0x10000, SPRITES_ROM = 0x1A7F, GROUP_SIZE_16 = SPRITE_GROUPING_HEADER_SIZE + FRAMES * 2 };

/* The sheet for each of a hero's sprites. Those with 0 are for all four, whose
 * numbers follow each other. From 466 on they are in Redux only. */
static const struct { uint8_t hero; uint16_t sheet, sprite; } poses[] = {
    {0, WALKING, 1}, {0, WALKING, 466}, {0, 8, 8}, {0, CLIMBING, 17}, {0, CLIMBING_ON, 21}, {0, 27, 27}, {0, 335, 335},
    /* Ness: a robot, in Magicant, on his bike, asleep, in his pajamas and in scenes */
    {1, 5, 5}, {1, 6, 6}, {1, 7, 7}, {1, 14, 14}, {1, 16, 16}, {1, 378, 378}, {1, 437, 437}, {1, 437, 470},
    {1, 437, 471}, {1, 453, 453}, {1, 457, 457},
    {2, 16, 393}, {2, 453, 454}, {3, 16, 394}, {3, 15, 15}, {4, 16, 395}, {4, 362, 362},
};

/* The planes of 8x8 tiles, left to right and then down. Where they start in the bank, or -1. */
static int add_frame(uint8_t *bank, size_t *used, const Sheet *s, int frame) {
    const int stride = s->width * SHEET_SIDE;
    const size_t size = (size_t)(s->width * s->height / 2);
    const uint8_t *from = s->pixels + (frame / SHEET_SIDE * s->height) * stride + frame % SHEET_SIDE * s->width;
    if (*used + size > BANK)
        return -1;
    uint8_t *to = bank + *used;
    memset(to, 0, size);
    for (int y = 0; y < s->height; y++)
        for (int x = 0; x < s->width; x++) {
            const int color = from[y * stride + x], bit = 7 - x % 8;
            uint8_t *line = to + (y / 8 * (s->width / 8) + x / 8) * 32 + y % 8 * 2;
            line[0] |= (uint8_t)((color & 1) << bit);
            line[1] |= (uint8_t)((color >> 1 & 1) << bit);
            line[16] |= (uint8_t)((color >> 2 & 1) << bit);
            line[17] |= (uint8_t)((color >> 3 & 1) << bit);
        }
    *used += size;
    return (int)(*used - size);
}

/* One hero's sprites, with their pictures in a bank of their own */
static void dress(RandomizerTables *t, int hero, int character, uint8_t *bank, unsigned bank_number, Sheet *sheet) {
    size_t used = 0;
    int loaded = 0, at[FRAMES];
    for (size_t i = 0; i < SDL_arraysize(poses); i++) {
        if (poses[i].hero && poses[i].hero != hero + 1)
            continue;
        const size_t sprite = poses[i].sprite + (poses[i].hero ? 0u : (unsigned)hero);
        if ((sprite + 1) * 4 > t->sprite_ptrs.size)
            continue;
        uint8_t *pointer = t->sprite_ptrs.data + sprite * 4;
        const size_t old = (uint16_t)(get16(pointer) - SPRITES_ROM);
        if (old + SPRITE_GROUPING_HEADER_SIZE > t->sprites.size)
            continue;
        if (poses[i].sheet != loaded) {
            bool climbs = false;
            loaded = 0;
            bool ok = read_sheet(character, poses[i].sheet, sheet);
            if (!ok && (poses[i].sheet == CLIMBING || poses[i].sheet == CLIMBING_ON || poses[i].sheet == 6 || poses[i].sheet == 437)) {
                climbs = poses[i].sheet == CLIMBING || poses[i].sheet == CLIMBING_ON;
                ok = read_sheet(character, WALKING, sheet);
            }
            if (!ok)
                continue;
            for (int f = 0; f < FRAMES; f++) {
                const int frame = sheet->frame[climbs ? f % 2 : f]; /* from behind */
                at[f] = -1;
                for (int g = 0; g < f && at[f] < 0; g++)
                    if (sheet->frame[climbs ? g % 2 : g] == frame)
                        at[f] = at[g];
                if (at[f] < 0)
                    at[f] = add_frame(bank, &used, sheet, frame);
                if (at[f] < 0)
                    return; /* full */
            }
            loaded = poses[i].sheet;
        }
        /* Every size is part of a script somewhere, so it has to stay */
        const uint8_t *was = t->sprites.data + old;
        if (was[0] * 8 != sheet->height || (was[1] >> 4) * 8 != sheet->width)
            continue;
        uint8_t *group = t->sprites.data + t->sprites.size;
        memcpy(group, was, SPRITE_GROUPING_HEADER_SIZE);
        group[3] = (uint8_t)((was[3] & ~0x0E) | sheet->palette << 1);
        group[8] = (uint8_t)bank_number;
        for (int f = 0; f < FRAMES; f++)
            put16(group + SPRITE_GROUPING_HEADER_SIZE + f * 2, (unsigned)at[f]);
        put16(pointer, (unsigned)(t->sprites.size + SPRITES_ROM));
        t->sprites.size += GROUP_SIZE_16;
    }
}

void characters_apply(RandomizerTables *t) {
    enum { HEAD = 8 };
    _Static_assert(CHARACTER_HEROES * SDL_arraysize(poses) * GROUP_SIZE_16 <= CHARACTERS_SPRITE_ROOM, "room for all of them");
    int who[CHARACTER_HEROES], wanted = 0;
    if (!count)
        for (int i = 0; i < CHARACTER_HEROES; i++)
            if (playing.name[i][0]) {
                characters_scan();
                break;
            }
    for (int i = 0; i < CHARACTER_HEROES; i++) {
        who[i] = playing.name[i][0] ? characters_find(playing.name[i]) : -1;
        wanted += who[i] >= 0;
    }
    if (!wanted)
        return;
    /* All the banks behind one header, which sprite.c knows from Redux */
    const uint8_t *first = ASSET_DATA(ASSET_OVERWORLD_SPRITES_BANKS(11));
    const size_t size = ASSET_SIZE(ASSET_OVERWORLD_SPRITES_BANKS(11));
    const bool joined = first && size >= HEAD && !memcmp(first, "SVSB", 4);
    const unsigned start = joined ? first[4] : SPRITE_BANK_FIRST, banks = joined ? first[5] : SPRITE_BANK_COUNT;
    if ((joined && size != HEAD + (size_t)banks * BANK) || banks + (unsigned)wanted > SPRITE_BANK_MAX ||
        start + banks + (unsigned)wanted > 0x40)
        return;
    const size_t total = HEAD + (size_t)(banks + (unsigned)wanted) * BANK;
    uint8_t *all = calloc(1, total);
    Sheet *sheet = malloc(sizeof(*sheet));
    if (!all || !sheet) {
        free(all);
        free(sheet);
        return;
    }
    if (joined) {
        memcpy(all, first, size);
    } else {
        memcpy(all, "SVSB", 4);
        all[4] = (uint8_t)start;
        for (unsigned i = 0; i < banks; i++) {
            const uint8_t *bank = ASSET_DATA(ASSET_OVERWORLD_SPRITES_BANKS(11 + i));
            const size_t length = ASSET_SIZE(ASSET_OVERWORLD_SPRITES_BANKS(11 + i));
            if (bank)
                memcpy(all + HEAD + (size_t)i * BANK, bank, length < BANK ? length : BANK);
        }
    }
    all[5] = (uint8_t)(banks + (unsigned)wanted);
    /* The pack keeps this from here on, and the pictures still to come go in it */
    if (!asset_pack_override(ASSET_OVERWORLD_SPRITES_BANKS(11), all, total)) {
        SDL_Log("Could not add the characters");
        free(all);
        free(sheet);
        return;
    }
    unsigned next = banks;
    for (int i = 0; i < CHARACTER_HEROES; i++)
        if (who[i] >= 0) {
            dress(t, i, who[i], all + HEAD + (size_t)next * BANK, start + next, sheet);
            next++;
        }
    free(sheet);
}
#endif
