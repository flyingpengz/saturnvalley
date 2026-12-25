/* The lists and pictures behind the game selector's Museum page. */
#include "sdl2_museum.h"
#include "sdl2_enemy_book.h"
#include "sdl2_portrait.h"
#include "sdl2_profile.h"
#include "data/assets.h"
#ifdef EB_RUNTIME_ASSETS
#include "data/asset_pack.h"
#endif
#include "entity/sprite.h"
#include "game/battle.h"
#include "game/inventory.h"
#define MUSIC_INCLUDE_NAMES
#include "music_generated.h"
#include <SDL.h>
#include <string.h>

#define MAX_ENTRIES 512
#define NAME_SIZE 48

typedef struct {
    uint16_t id;
    char name[NAME_SIZE];
} Entry;
static Entry entries[MUSEUM_KINDS][MAX_ENTRIES];
static int counts[MUSEUM_KINDS];
static uint16_t beaten[ENEMY_BOOK_SIZE];  /* by enemy */
static int beaten_named[MAX_ENTRIES];     /* by entry of the book */

static const char *const sprite_names[] = {
#include "sdl2_museum_names.inl"
};

/* Number ranges, first and last. Map sprites on no list are People, except
 * those without a caption, which are Objects. */
typedef struct { uint16_t first, last; } Range;
static const Range party_sprites[] = {
    {1, 32}, {34, 43}, {46, 47}, {49, 51}, {335, 343}, {345, 345}, {359, 359}, {362, 362}, {370, 370},
    {378, 380}, {383, 383}, {393, 395}, {399, 399}, {435, 435}, {437, 437}, {453, 454}, {457, 457},
};
static const Range creature_sprites[] = {
    {87, 87}, {107, 107}, {129, 134}, {160, 160}, {188, 188}, {252, 252}, {258, 258}, {264, 264}, {271, 272},
    {274, 274}, {276, 334}, {347, 347}, {361, 361}, {363, 365}, {371, 371}, {389, 389}, {400, 401}, {413, 413},
    {415, 419}, {432, 432}, {436, 436}, {438, 438}, {443, 444}, {451, 451}, {455, 455}, {458, 458}, {461, 461},
};
static const Range object_sprites[] = {
    {33, 33}, {100, 100}, {190, 190}, {192, 221}, {223, 251}, {253, 257}, {259, 263}, {265, 270}, {273, 273},
    {275, 275}, {344, 344}, {348, 353}, {356, 356}, {358, 358}, {360, 360}, {366, 369}, {372, 377},
    {384, 385}, {402, 412}, {414, 414}, {420, 424}, {426, 427}, {429, 431}, {433, 433}, {442, 442},
    {447, 447}, {449, 449}, {452, 452}, {459, 460}, {462, 463},
};
/* Songs on no list go under Story */
enum { SONGS_PLACES, SONGS_SANCTUARIES, SONGS_BATTLES, SONGS_STORY, SONGS_JINGLES };
static const Range place_songs[] = {
    {16, 23}, {25, 26}, {28, 29}, {40, 41}, {43, 57}, {59, 59}, {61, 68}, {71, 71}, {106, 106}, {108, 108},
    {117, 118}, {120, 120}, {125, 125}, {129, 129}, {132, 132}, {136, 136}, {140, 140}, {151, 152}, {159, 159},
};
static const Range sanctuary_songs[] = {{30, 39}, {42, 42}, {69, 70}, {160, 169}, {189, 189}};
static const Range battle_songs[] = {
    {8, 9}, {72, 75}, {96, 105}, {134, 134}, {141, 141}, {148, 148}, {155, 155}, {176, 176}, {179, 179},
    {182, 182}, {185, 187}, {190, 190},
};
static const Range jingle_songs[] = {
    {5, 7}, {11, 15}, {27, 27}, {90, 90}, {109, 109}, {115, 116}, {123, 123}, {135, 135}, {137, 139},
    {150, 150}, {156, 156}, {173, 173}, {178, 178}, {181, 181}, {183, 184}, {188, 188},
};

static bool listed(int id, const Range *list, size_t count) {
    for (size_t i = 0; i < count; i++)
        if (id >= list[i].first && id <= list[i].last)
            return true;
    return false;
}
#define LISTED(id, list) listed(id, list, SDL_arraysize(list))

static int song_group(int id) {
    return LISTED(id, place_songs) ? SONGS_PLACES : LISTED(id, sanctuary_songs) ? SONGS_SANCTUARIES :
           LISTED(id, battle_songs) ? SONGS_BATTLES : LISTED(id, jingle_songs) ? SONGS_JINGLES : SONGS_STORY;
}

/* name is a NAME_SIZE buffer */
static void replace_all(char *name, const char *from, const char *to) {
    char out[NAME_SIZE] = "";
    const char *rest = name, *hit;
    while ((hit = strstr(rest, from)) != NULL) {
        size_t used = strlen(out);
        SDL_snprintf(out + used, sizeof(out) - used, "%.*s%s", (int)(hit - rest), rest, to);
        rest = hit + strlen(from);
    }
    SDL_strlcat(out, rest, sizeof(out));
    SDL_strlcpy(name, out, NAME_SIZE);
}

bool museum_sprite_name(int id, bool redux, char *name) {
    if (id < 0 || id >= (int)SDL_arraysize(sprite_names) || !sprite_names[id])
        return false;
    SDL_strlcpy(name, sprite_names[id], NAME_SIZE);
    if (redux)
        replace_all(name, "Pokey", "Porky");
    return true;
}

static Entry *add(MuseumKind kind, int id, const char *name) {
    if (counts[kind] >= MAX_ENTRIES)
        return NULL;
    Entry *e = &entries[kind][counts[kind]++];
    e->id = (uint16_t)id;
    SDL_strlcpy(e->name, name, sizeof(e->name));
    return e;
}

static bool blank(const MuseumPicture *p) {
    for (int i = 0; i < p->width * p->height; i++)
        if (p->pixels[i])
            return false;
    return true;
}

static bool character_picture(int id, int facing, int step, MuseumPicture *out) {
    static OverworldPortrait frame;
    if (!read_overworld_frame((uint16_t)id, facing, step, &frame))
        return false;
    out->width = frame.width;
    out->height = frame.height;
    for (int y = 0; y < frame.height; y++)
        memcpy(out->pixels + y * frame.width, frame.indices[y], (size_t)frame.width);
    memcpy(out->palette, frame.palette, sizeof(out->palette));
    return true;
}

static const EnemyData *enemy_table(int *count) {
    *count = (int)(ASSET_SIZE(ASSET_DATA_ENEMY_CONFIGURATION_TABLE_BIN) / sizeof(EnemyData));
    return (const EnemyData *)ASSET_DATA(ASSET_DATA_ENEMY_CONFIGURATION_TABLE_BIN);
}

static bool enemy_picture(int id, MuseumPicture *out) {
    int count;
    const EnemyData *enemies = enemy_table(&count);
    BattleSpriteView view;
    if (!enemies || id >= count ||
        !battle_sprite_read(enemies[id].battle_sprite, enemies[id].battle_sprite_palette, &view))
        return false;
    out->width = view.width;
    out->height = view.height;
    for (int y = 0; y < view.height; y++) {
        for (int x = 0; x < view.width; x++) {
            /* 32x32 blocks of 4x4 tiles; a 4bpp tile is 32 bytes */
            int block = y / 32 * (view.width / 32) + x / 32;
            int tile = y % 32 / 8 * 4 + x % 32 / 8;
            const uint8_t *line = view.gfx + block * 512 + tile * 32 + y % 8 * 2;
            int bit = 7 - x % 8;
            out->pixels[y * view.width + x] =
                (uint8_t)(((line[0] >> bit) & 1) | (((line[1] >> bit) & 1) << 1) |
                          (((line[16] >> bit) & 1) << 2) | (((line[17] >> bit) & 1) << 3));
        }
    }
    for (int i = 0; i < 16; i++)
        out->palette[i] = read_u16_le(view.palette + i * 2);
    return true;
}

MuseumKind museum_sprite_kind(int id, bool redux) {
    char name[NAME_SIZE];
    return LISTED(id, party_sprites) ? MUSEUM_PARTY : LISTED(id, creature_sprites) ? MUSEUM_CREATURES :
           !museum_sprite_name(id, redux, name) || LISTED(id, object_sprites) ? MUSEUM_OBJECTS : MUSEUM_PEOPLE;
}

static void load_characters(bool redux) {
    static MuseumPicture picture;
    for (int id = 1; id < sprite_grouping_ptr_count; id++) {
        if (!character_picture(id, 2, 0, &picture) || blank(&picture))
            continue;
        char name[NAME_SIZE];
        if (!museum_sprite_name(id, redux, name))
            SDL_snprintf(name, sizeof(name), "Sprite %d", id);
        add(museum_sprite_kind(id, redux), id, name);
    }
}

/* The game's text is ASCII + 0x30 */
static void read_text(const uint8_t *text, int size, char *name) {
    name[0] = '\0';
    for (int i = 0; i < size && text[i]; i++) {
        int c = text[i] - 0x30;
        name[i] = (char)(c == '`' ? ' ' : c >= ' ' && c <= '~' ? c : '?');
        name[i + 1] = '\0';
    }
}

/* The enemies in any battle. Some are left over and never show up. */
static void find_fought(bool fought[ENEMY_BOOK_SIZE]) {
    const uint8_t *pointers = ASSET_DATA(ASSET_DATA_BTL_ENTRY_PTR_TABLE_BIN);
    const uint8_t *groups = ASSET_DATA(ASSET_DATA_ENEMY_BATTLE_GROUPS_TABLE_BIN);
    const size_t size = ASSET_SIZE(ASSET_DATA_ENEMY_BATTLE_GROUPS_TABLE_BIN);
    memset(fought, 0, ENEMY_BOOK_SIZE * sizeof(*fought));
    if (!pointers || !groups)
        return;
    /* 8 bytes a battle, the first four its address; there, a count and an enemy each, up to 0xFF */
    for (size_t i = 0; i + 8 <= ASSET_SIZE(ASSET_DATA_BTL_ENTRY_PTR_TABLE_BIN); i += 8) {
        const uint32_t address = read_u16_le(pointers + i) | (uint32_t)read_u16_le(pointers + i + 2) << 16;
        if (address < ENEMY_BATTLE_GROUPS_ROM_BASE)
            continue;
        for (size_t at = address - ENEMY_BATTLE_GROUPS_ROM_BASE; at + 3 <= size && groups[at] != 0xFF; at += 3) {
            const uint16_t id = read_u16_le(groups + at + 1);
            if (id < ENEMY_BOOK_SIZE)
                fought[id] = true;
        }
    }
}

/* The game has copies of some enemies, all in one place here. It shows the first copy that was beaten. */
static void add_to_book(int id, const char *name) {
    for (int i = 0; i < counts[MUSEUM_BOOK]; i++) {
        Entry *e = &entries[MUSEUM_BOOK][i];
        if (strcmp(e->name, name) != 0)
            continue;
        if (!beaten_named[i] && beaten[id])
            e->id = (uint16_t)id;
        beaten_named[i] += beaten[id];
        return;
    }
    if (add(MUSEUM_BOOK, id, name))
        beaten_named[counts[MUSEUM_BOOK] - 1] = beaten[id];
}

static void load_enemies(void) {
    static MuseumPicture picture;
    bool fought[ENEMY_BOOK_SIZE];
    find_fought(fought);
    int count;
    const EnemyData *enemies = enemy_table(&count);
    if (!enemies)
        return;
    for (int id = 1; id < count; id++) {
        char name[NAME_SIZE];
        read_text(enemies[id].name, ENEMY_NAME_SIZE, name);
        replace_all(name, "|", "Ness"); /* stands for the player's name */
        if (!name[0] || !strcmp(name, "Debug") || !enemy_picture(id, &picture) || blank(&picture))
            continue;
        if (id < ENEMY_BOOK_SIZE && (fought[id] || beaten[id]))
            add_to_book(id, name);
        /* Boss and scripted copies repeat the same picture and name */
        bool seen = false;
        for (int i = 0; i < counts[MUSEUM_ENEMIES] && !seen; i++) {
            const Entry *e = &entries[MUSEUM_ENEMIES][i];
            seen = enemies[e->id].battle_sprite == enemies[id].battle_sprite &&
                   enemies[e->id].battle_sprite_palette == enemies[id].battle_sprite_palette &&
                   !strcmp(e->name, name);
        }
        if (!seen)
            add(MUSEUM_ENEMIES, id, name);
    }
}

void museum_song_name(int id, bool redux, char *name) {
    static const char *const spelling[][2] = {
        {"Nesss", "Ness's"}, {"Pokeys", "Pokey's"}, {"Paulas", "Paula's"}, {"Jackies", "Jackie's"},
        {"Neighbours", "Neighbor's"}, {"Dr Andonuts Lab", "Dr. Andonuts's Lab"}, {"Vs ", "Vs. "},
        {"Struttin ", "Struttin' "}, {"Runaway 5", "Runaway Five"}, {"Theatre", "Theater"},
        {" Of ", " of "}, {" The ", " the "}, {" At ", " at "}, {" To ", " to "}, {" And ", " and "},
        {" A Boss", " a Boss"}, {"Starman Jr", "Starman Jr."}, {"Bgm", "Music"},
        {"Soundstone Recording", "Sound Stone:"}, {"Soundstone", "Sound Stone"},
        {"Peaceful Rest Valley2", "Peaceful Rest Valley 2"},
    };
    SDL_strlcpy(name, id >= 0 && id < MUSIC_TRACK_COUNT ? MUSIC_TRACK_NAMES[id] : "", NAME_SIZE);
    for (size_t j = 0; j < SDL_arraysize(spelling); j++)
        replace_all(name, spelling[j][0], spelling[j][1]);
    if (redux)
        replace_all(name, "Pokey", "Porky");
}

static void load_music(bool redux) {
    int songs = SDL_min(MUSIC_TRACK_COUNT, (int)(ASSET_SIZE(ASSET_MUSIC_DATASET_TABLE_BIN) / 3) + 1);
    for (int i = 0; i < songs * MUSEUM_SONG_GROUPS; i++) {
        const int id = i % songs; /* every group in turn */
        if (id == 0 || id == MUSIC_NONE2 || song_group(id) != i / songs)
            continue;
        char name[NAME_SIZE];
        museum_song_name(id, redux, name);
        add(MUSEUM_MUSIC, id, name);
    }
}

bool museum_visit(bool redux) {
    const GameVariant want = redux ? GAME_REDUX : GAME_EARTHBOUND;
    GameProfile owner;
#ifdef EB_RUNTIME_ASSETS
    if (want == game_variant) {
        asset_pack_visit(NULL, want);
    } else {
        GameProfile other;
        if (!profile_locate(&other, want))
            return false;
        const char *pack = other.pack;
#ifdef SV_ISOLATED_TEST
        const char *candidate = SDL_getenv("EB_MUSEUM_REDUX_PACK");
        if (redux && candidate && *candidate)
            pack = candidate;
#endif
        if (!asset_pack_visit(pack, want))
            return false;
    }
    load_sprite_data();
#else
    if (redux != (game_variant == GAME_REDUX))
        return false;
#endif
    memset(counts, 0, sizeof(counts));
    memset(beaten, 0, sizeof(beaten));
    if (profile_locate(&owner, want))
        enemy_book_read(&owner, beaten);
    load_characters(redux);
    load_enemies();
    load_music(redux);
    return true;
}

void museum_leave(void) {
#ifdef EB_RUNTIME_ASSETS
    asset_pack_visit(NULL, game_variant);
    load_sprite_data();
#endif
}

int museum_count(MuseumKind kind) {
    return counts[kind];
}

const char *museum_name(MuseumKind kind, int index) {
    return index >= 0 && index < counts[kind] ? entries[kind][index].name : "";
}

int museum_id(MuseumKind kind, int index) {
    return index >= 0 && index < counts[kind] ? entries[kind][index].id : 0;
}

int museum_song_group(int index) {
    return song_group(museum_id(MUSEUM_MUSIC, index));
}

const char *museum_song_group_name(int group) {
    static const char *const names[MUSEUM_SONG_GROUPS] = {"Places", "Sanctuaries", "Battles", "Story", "Jingles"};
    return names[group];
}

int museum_beaten(void) {
    int n = 0;
    for (int i = 0; i < counts[MUSEUM_BOOK]; i++)
        n += beaten_named[i] > 0;
    return n;
}

bool museum_enemy(int index, MuseumEnemy *out) {
    int count;
    const EnemyData *enemies = enemy_table(&count);
    if (!enemies || index < 0 || index >= counts[MUSEUM_BOOK] || entries[MUSEUM_BOOK][index].id >= count)
        return false;
    const EnemyData *e = &enemies[entries[MUSEUM_BOOK][index].id];
    *out = (MuseumEnemy){
        .beaten = beaten_named[index],
        .hp = e->hp, .pp = e->pp, .offense = e->offense, .defense = e->defense,
        .speed = e->speed, .guts = e->guts, .luck = e->luck, .exp = (int)e->exp, .money = e->money,
        .drop_odds = 128 >> SDL_min(e->item_drop_rate, 7), /* as battle.c rolls it */
    };
    const ItemConfig *items = (const ItemConfig *)ASSET_DATA(ASSET_DATA_ITEM_CONFIGURATION_TABLE_BIN);
    if (items && e->item_dropped &&
        e->item_dropped < ASSET_SIZE(ASSET_DATA_ITEM_CONFIGURATION_TABLE_BIN) / sizeof(ItemConfig))
        read_text(items[e->item_dropped].name, ITEM_NAME_LEN, out->drop);
    const struct { const char *name; uint8_t resists; } psi[] = {
        {"Fire", e->fire_vulnerability}, {"Freeze", e->freeze_vulnerability}, {"Flash", e->flash_vulnerability},
    };
    for (size_t i = 0; i < SDL_arraysize(psi); i++) {
        if (psi[i].resists)
            continue;
        if (out->weak[0])
            SDL_strlcat(out->weak, ", ", sizeof(out->weak));
        SDL_strlcat(out->weak, psi[i].name, sizeof(out->weak));
    }
    return true;
}

bool museum_fight(int group, char *name, MuseumPicture *out) {
    const uint8_t *pointers = ASSET_DATA(ASSET_DATA_BTL_ENTRY_PTR_TABLE_BIN);
    const uint8_t *groups = ASSET_DATA(ASSET_DATA_ENEMY_BATTLE_GROUPS_TABLE_BIN);
    int count;
    const EnemyData *enemies = enemy_table(&count);
    if (!pointers || !groups || !enemies || (size_t)group * 8 + 8 > ASSET_SIZE(ASSET_DATA_BTL_ENTRY_PTR_TABLE_BIN))
        return false;
    pointers += group * 8;
    const size_t at = (read_u16_le(pointers) | (uint32_t)read_u16_le(pointers + 2) << 16) - ENEMY_BATTLE_GROUPS_ROM_BASE;
    if (at + 3 > ASSET_SIZE(ASSET_DATA_ENEMY_BATTLE_GROUPS_TABLE_BIN))
        return false;
    const int id = read_u16_le(groups + at + 1);
    if (id >= count)
        return false;
    read_text(enemies[id].name, ENEMY_NAME_SIZE, name);
    replace_all(name, "|", "Ness");
    return enemy_picture(id, out);
}

bool museum_picture(MuseumKind kind, int index, int facing, int step, MuseumPicture *out) {
    if (index < 0 || index >= counts[kind])
        return false;
    int id = entries[kind][index].id;
    if (kind < MUSEUM_ENEMIES)
        return character_picture(id, facing, step, out);
    if ((kind != MUSEUM_ENEMIES && kind != MUSEUM_BOOK) || !enemy_picture(id, out))
        return false;
    for (int i = 0; kind == MUSEUM_BOOK && !beaten_named[index] && i < 16; i++)
        out->palette[i] = 0x7FFF;
    return true;
}
