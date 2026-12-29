/*
 * Scripted input for automated playtests.
 *
 *   --input FILE     batch: play FILE, quit the game when it runs out
 *   --session FIFO   interactive: read commands from FIFO forever. When no
 *                    command is pending the game blocks (no frame advances),
 *                    so a driver (playtest/pt.py) can step it deterministically
 *                    across separate invocations.
 *
 * One command per line, '#' starts a comment. Frame-taking commands:
 *
 *   N BUTTONS        hold BUTTONS for N frames. BUTTONS is '-' (nothing) or a
 *                    '+'-joined list: A B X Y L R START SELECT UP DOWN LEFT RIGHT
 *   wait N           N frames with nothing held
 *   press BUTTONS [COUNT]
 *                    tap BUTTONS COUNT times (2 frames down, 4 up each)
 *   until COND [MAX] [PATTERN]
 *                    play PATTERN until COND holds or MAX frames pass (default
 *                    3600); in/out/idle/input must hold 3 frames in a row
 *                    (buttons released meanwhile) so the next press lands.
 *                    PATTERN is '|'-separated BUTTONS cycled every 48
 *                    frames; a trailing '*' on a segment taps it (pressed every
 *                    other frame). Default PATTERN is '-'. PATTERN 'advance'
 *                    taps A only while a text prompt waits for a button (it
 *                    never opens a menu or picks a menu item); 'advance3'
 *                    holds each tap 3 frames. COND is one of
 *                      in:M / out:M  mode M (name or number) is / isn't on the
 *                                    mode stack
 *                      idle          player can walk: mode stack is just
 *                                    OVERWORLD, no battle/interaction/fade
 *                      input         idle, or a menu / text prompt / target
 *                                    select is waiting for a button
 *                      text          any window text was printed
 *                      said:WORD     printed text contained WORD
 *                      battle        an enemy was touched / a battle started
 *                      x<N x>N y<N y>N  the leader's world pixel position
 *                                    has passed N, or a battle started
 *                                    (for walking routes)
 *   end | quit       stop playback and quit the game
 *
 * Instant commands (take no frame; they act on the state after all earlier
 * input):
 *
 *   winshot PATH     (windowed runs) save the next presented window, F1
 *                    menu included, as a BMP. Prints WINSHOT path. Scripts
 *                    keep running while the F1 menu is open.
 *   winsize W H      (windowed runs) resize the game window
 *   typetext TEXT    type TEXT into the F1 menu's field
 *   shot [--crop W H] [--zoom N] [PATH|LABEL]
 *                    write the current frame as a PNG (PATH if it ends in
 *                    .png, else shots/NNNN[-LABEL].png). Prints SHOT path.
 *                    --crop: a WxH box centred on the leader; --zoom: scale up
 *   backdrop PATH.png  write a second screen's picture of the battle
 *   state [LABEL]    print STATE/PARTY/FOLLOW(/NEAR/ENEMIES) lines
 *   text             print the text in every open window (WIN) and the
 *                    active menu (MENU)
 *   say ADDR         run the text script at SNES address ADDR (hex), as
 *                    talking to an NPC would
 *   sync ID          print "SYNC ID" (the session driver waits for it)
 *   note TEXT        print "> TEXT" verbatim (pt.py logs each command batch)
 *   mark TEXT        print "MARK n=FRAMES frame=F TEXT": FRAMES is the number
 *                    of frames recorded so far (pt.py video chapters)
 *   record on|off    resume / pause --record-video/--record-audio
 *   frac             print FRAC: the leader's and entity slot 24's sub-pixel x,y
 *   ents             print ENT lines: every entity with a script (slot, event
 *                    script id, sprite, NPC id, position, vars 0-7), to see
 *                    what a stuck cutscene's actors are waiting on
 *   padlog FILE|off  write the pad of every later frame to FILE (one hex
 *                    word per line), for turning an 'until' run into a
 *                    fixed-length script
 *   flag N [0|1]     read / write event flag N
 *   learnpsi ID    learn a special party PSI ability (1-4) while idle
 *   join CHAR        add a playable party member (1-4) on an idle overworld
 *   store ITEM      place one item in Escargo Express storage while idle
 *   give ITEM [CHAR] give item id to party member CHAR (1-6; default first
 *                    with room); prints who got it, or FAILED if full
 *   status CHAR GROUP VALUE
 *                    set afflictions[GROUP-1] = VALUE (GROUP 1-7, numbered as
 *                    the text CCs; 0 clears), or party_status if GROUP is 8.
 *                    In a battle, also sets the member's battler (a
 *                    shield gets one hit left)
 *   debug on|off     set ow.debug_flag (no debug menu, unlike aux F5)
 *   money N          set money on hand
 *   sfx N            play sound effect N (1-127)
 *   music [N]        print the current song / play song N (0-191; 0 stops)
 *   rng [A B]        print / set the game RNG state (rng_state.a/.b, the
 *                    asm's RAND_A/RAND_B), for seeding port vs emu runs
 *   enemy ID         print an enemy's stats as they are now, with hard mode and
 *                    New Game Plus counted in
 *   ehp ENEMY N      in a battle, set enemy [ENEMY]'s HP and HP target
 *   hpt              print each party member's HP/PP rolling targets, exp,
 *                    and the bank balance
 *   hp CHAR N | pp CHAR N   set current (and rolling target) HP/PP; in a
 *                    battle, also the member's battler HP/PP (and its target)
 *   heal             restore every party member's HP/PP to max (as hp/pp)
 *   aux NAME         pulse an aux key for one frame: F8 (F1 also accepted) F5 F6 F7
 *                    TAB (fast-forward toggle)
 *   mouse X Y [click|move]
 *                    put the pointer on game-picture pixel (X,Y) for this frame;
 *                    'click' also presses the left button (the menu or battle
 *                    target under it is picked), 'move' only hovers
 *   key NAME         (windowed runs) press a PC key by its SDL name, for the F1 menu
 *   focus on|off     (windowed runs) the window gains or loses keyboard focus
 *   crash [abort|loop]
 *                    (QA builds) crash on purpose, for the crash log
 *   winclick X Y     (windowed runs) left-click window pixel (X,Y), for the F1 menu
 *   goods            print the item ids in each member's bag
 *   stamina          print Redux's running state
 *   rewind [on|off]  hold or release the Rewind button; prints REWIND with the
 *                    kept moments left, the bytes they use and the game's frame
 *   run on|off       hold or release the Run action (the QOL run button)
 *
 * Root-boundary commands (applied between frames, at the main loop root):
 *
 *   teleport X Y [DIR]  move the party to world pixel (X,Y), reloading the
 *                    map/NPCs/music (initialize_map, as the debug teleport),
 *                    then respawn Buzz Buzz and pending deliveries as the PSI
 *                    Teleport arrival does. DIR 0-7 (0=up, clockwise; default
 *                    4=down). Needs idle (prints ERR otherwise).
 *   viewport WxH     ask for a new viewport size (runtime-viewport builds); it
 *                    takes effect at the next map load (warp, teleport, door)
 *   warp NAME|N      teleport to a PSI Teleport destination (town), by index
 *                    or name prefix; 'warps' lists them
 *   vpad add KIND | vpad remove | vpad CONTROL VALUE
 *                    plug in / unplug a software controller (KIND xbox, ps4,
 *                    ps5, switch, switch2, generic) or set one of its
 *                    buttons (a, b, x, y, dpup, start ... 1/0) or axes
 *                    (leftx, lefttrigger ... -32768..32767)
 *   pads             print PADS: the device used last, its button layout,
 *                    the SNES pad the keyboard and pads give this frame, and
 *                    a PAD line per open controller
 *   bindpad ACTION BUTTON
 *                    bind a pad button (label space: a, b, x, y, leftshoulder,
 *                    lefttrigger ...) to ACTION (settings.ini name), as the
 *                    Controls tab does
 *   party [heal | level CHAR N]
 *                    the Cheats tab's Heal party or Set level, then a line
 *                    with level, EXP, HP, PP and stats per character
 *   autosave [load]  whether there is an autosave and how many this run made,
 *                    or load it, as F1 > Saves does
 *   setting KEY VALUE
 *                    change a setting for this run, as the F1 menu does (KEY
 *                    as in settings.ini, e.g. gameplay.context_action 1);
 *                    headless runs never write settings.ini
 *   colmap X0 Y0 X1 Y1 PATH
 *                    write the collision byte of every 8px tile between world
 *                    pixels (X0,Y0) and (X1,Y1) to PATH: u16 tile x, tile y,
 *                    width, height, then one byte per tile (0xC0 = solid).
 *                    For route planning; tiles in another tileset's area
 *                    read 0xFF (unknown)
 *   snap NAME | restore NAME
 *                    save / load an in-process savestate at snaps/NAME.*
 *
 * Window text is captured as it is printed (text_trace_hook) and echoed as
 * "TEXT w<id>| ..." lines when each line completes.
 */
#include "core/viewport.h"
#include "platform/platform.h"
#include "sdl2_menu.h"
#include "sdl2_png.h"
#include "sdl2_profile.h"
#include "sdl2_crash.h"
#include "sdl2_input.h"
#include "battle_backdrop.h"
#include "sdl2_autosave.h"
#include "sdl2_bindings.h"
#include "sdl2_settings.h"
#include "sdl2_video.h"
#include "sdl2_rumble.h"
#include "include/pad.h"
#include "include/constants.h"
#include "core/math.h"
#include "data/assets.h"
#include "include/binary.h"
#include "core/memory.h"
#include "core/rewind.h"
#include "core/mode_stack.h"
#include "entity/entity.h"
#include "game/audio.h"
#include "game/battle.h"
#include "game/cheats.h"
#include "game/difficulty.h"
#include "game/display_text.h"
#include "game/fade.h"
#include "game/display_text_internal.h"
#include "game/game_state.h"
#include "game/inventory.h"
#include "game/map_loader.h"
#include "game/overworld.h"
#include "game/position_buffer.h"
#include "game/text.h"
#include "game/window.h"
#include "game_main.h"
#include "snes/ppu.h"
#include "sdl2_fs.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* sdl2_video.c */
extern int video_frames_rendered;
const pixel_t *video_last_frame(void);
/* sdl2_savestate.c */
void platform_savestate_set_path(const char *prefix);
/* sdl2_record.c */
bool record_video_active(void);
void record_set_paused(bool paused);
uint32_t record_frames(void);

static FILE *script_file;
static int script_line_no;
static uint16_t hold_pad;
static int hold_frames;
static int shot_counter;
static int last_poll_render_count = -1;
static bool frame_was_rendered;  /* this poll's frame reached the framebuffer */

/* press: remaining taps and the frame within the current tap */
static uint16_t press_pad;
static int press_left;
static int press_phase;

/* Active 'until' command */
enum { UC_IN, UC_OUT, UC_IDLE, UC_INPUT, UC_TEXT, UC_SAID, UC_BATTLE, UC_POS };
static bool until_active;
static int until_kind;
static int until_mode;
static int until_left;
static int until_elapsed;
static char until_pattern[128];
static char until_word[64];
static char until_axis, until_cmp;  /* UC_POS: 'x'/'y', '<'/'>' */
static int until_pos;

/* Deferred work */
static bool capture_waiting;     /* snap/restore issued, waiting for the root boundary */
static bool capture_is_load;
static char capture_name[64];
static bool teleport_pending;
static uint16_t teleport_x, teleport_y, teleport_dir;
static bool in_root_action;      /* nested frames from a root action: don't read commands */

static const char *const mode_names[GAME_MODE_COUNT] = {
    [GAME_MODE_NONE] = "NONE", [GAME_MODE_FADE_WAIT] = "FADE_WAIT",
    [GAME_MODE_NUMBER_SELECT] = "NUMBER_SELECT", [GAME_MODE_CHAR_SELECT] = "CHAR_SELECT",
    [GAME_MODE_TEXT_DELAY] = "TEXT_DELAY", [GAME_MODE_ACTIONSCRIPT_WAIT] = "ACTIONSCRIPT_WAIT",
    [GAME_MODE_TEXT_PROMPT] = "TEXT_PROMPT", [GAME_MODE_SELECTION_MENU] = "SELECTION_MENU",
    [GAME_MODE_TOWN_MAP] = "TOWN_MAP", [GAME_MODE_SOUND_STONE] = "SOUND_STONE",
    [GAME_MODE_DEBUG_YMENU] = "DEBUG_YMENU", [GAME_MODE_BATTLE_WAIT] = "BATTLE_WAIT",
    [GAME_MODE_BATTLE_ROW_SELECT] = "BATTLE_ROW_SELECT",
    [GAME_MODE_BATTLE_ENEMY_SELECT] = "BATTLE_ENEMY_SELECT",
    [GAME_MODE_NAMING_EVENTS] = "NAMING_EVENTS", [GAME_MODE_TEXT_INPUT] = "TEXT_INPUT",
    [GAME_MODE_NAMING_PROMPT] = "NAMING_PROMPT", [GAME_MODE_SCREEN_TRANSITION] = "SCREEN_TRANSITION",
    [GAME_MODE_PALETTE_FADE] = "PALETTE_FADE", [GAME_MODE_MAP_PALETTE_FADE] = "MAP_PALETTE_FADE",
    [GAME_MODE_MOSAIC_FADE] = "MOSAIC_FADE", [GAME_MODE_FLYOVER] = "FLYOVER",
    [GAME_MODE_INTRO_LOGO] = "INTRO_LOGO", [GAME_MODE_GAS_STATION] = "GAS_STATION",
    [GAME_MODE_TITLE_SCREEN] = "TITLE_SCREEN", [GAME_MODE_ATTRACT] = "ATTRACT",
    [GAME_MODE_FILE_MENU] = "FILE_MENU", [GAME_MODE_INIT_INTRO] = "INIT_INTRO",
    [GAME_MODE_DISPLAY_TEXT] = "DISPLAY_TEXT", [GAME_MODE_ENTITY_FADE_WAIT] = "ENTITY_FADE_WAIT",
    [GAME_MODE_TEXT_WAIT_FADE] = "TEXT_WAIT_FADE",
    [GAME_MODE_PROCESS_INTERACTION] = "PROCESS_INTERACTION",
    [GAME_MODE_DOOR_TRANSITION] = "DOOR_TRANSITION", [GAME_MODE_QUICK_CHECKTALK] = "QUICK_CHECKTALK",
    [GAME_MODE_PAUSE_MENU] = "PAUSE_MENU", [GAME_MODE_EQUIP_MENU] = "EQUIP_MENU",
    [GAME_MODE_STATUS_MENU] = "STATUS_MENU", [GAME_MODE_HPPP_DISPLAY] = "HPPP_DISPLAY",
    [GAME_MODE_PSI_MENU] = "PSI_MENU", [GAME_MODE_USE_ITEM] = "USE_ITEM",
    [GAME_MODE_TELEPORT_MENU] = "TELEPORT_MENU",
    [GAME_MODE_DETERMINE_TARGETING] = "DETERMINE_TARGETING", [GAME_MODE_LEVEL_UP] = "LEVEL_UP",
    [GAME_MODE_BATTLE_PSI_MENU] = "BATTLE_PSI_MENU", [GAME_MODE_BATTLE_MENU] = "BATTLE_MENU",
    [GAME_MODE_BATTLE] = "BATTLE", [GAME_MODE_INSTANT_WIN] = "INSTANT_WIN",
    [GAME_MODE_BATTLE_ENTRY] = "BATTLE_ENTRY", [GAME_MODE_BATTLE_SCRIPTED] = "BATTLE_SCRIPTED",
    [GAME_MODE_BATTLE_ACTION] = "BATTLE_ACTION", [GAME_MODE_BATTLE_CALC] = "BATTLE_CALC",
    [GAME_MODE_BATTLE_REVIVE] = "BATTLE_REVIVE", [GAME_MODE_BATTLE_APPLY] = "BATTLE_APPLY",
    [GAME_MODE_BATTLE_KO] = "BATTLE_KO", [GAME_MODE_CHECK_DEAD_PLAYERS] = "CHECK_DEAD_PLAYERS",
    [GAME_MODE_ACTIONSCRIPT_FRAME] = "ACTIONSCRIPT_FRAME",
    [GAME_MODE_PP_RECOVERY_FLASH] = "PP_RECOVERY_FLASH", [GAME_MODE_TELEPORT] = "TELEPORT",
    [GAME_MODE_BICYCLE_DISMOUNT] = "BICYCLE_DISMOUNT", [GAME_MODE_HP_ALERT] = "HP_ALERT",
    [GAME_MODE_GAME_OVER] = "GAME_OVER", [GAME_MODE_OVERWORLD] = "OVERWORLD",
    [GAME_MODE_DEBUG_GOODS] = "DEBUG_GOODS", [GAME_MODE_DEBUG_MENU] = "DEBUG_MENU",
    [GAME_MODE_TELEPORT_TO] = "TELEPORT_TO", [GAME_MODE_NEW_GAME_NAMING] = "NEW_GAME_NAMING",
    [GAME_MODE_SPECIAL_EVENT] = "SPECIAL_EVENT", [GAME_MODE_ENTER_NAME] = "ENTER_NAME",
    [GAME_MODE_LOAD_BATTLE_SCENE] = "LOAD_BATTLE_SCENE", [GAME_MODE_STORE_MENU] = "STORE_MENU",
    [GAME_MODE_ESCARGO_MENU] = "ESCARGO_MENU", [GAME_MODE_TELEPHONE_MENU] = "TELEPHONE_MENU",
    [GAME_MODE_WAIT_FRAMES] = "WAIT_FRAMES", [GAME_MODE_ENDING] = "ENDING",
    [GAME_MODE_WINDOW_BORDER_ANIM] = "WINDOW_BORDER_ANIM",
};

static const char *const dir_names[8] = {
    "UP", "UP_RIGHT", "RIGHT", "DOWN_RIGHT", "DOWN", "DOWN_LEFT", "LEFT", "UP_LEFT",
};

static void script_error(const char *fmt, const char *arg) {
    printf("ERR line %d: ", script_line_no);
    printf(fmt, arg);
    printf("\n");
    fflush(stdout);
}

const char *mode_name(int mode) {
    if (mode >= 0 && mode < GAME_MODE_COUNT && mode_names[mode])
        return mode_names[mode];
    return "?";
}

static int parse_mode(const char *s) {
    if (isdigit((unsigned char)s[0]))
        return atoi(s);
    for (int i = 0; i < GAME_MODE_COUNT; i++)
        if (mode_names[i] && strcmp(mode_names[i], s) == 0)
            return i;
    return -1;
}

static bool mode_on_stack(int mode) {
    for (int i = 0; i < g_mode_stack.depth; i++)
        if (g_mode_stack.mode[i] == mode)
            return true;
    return false;
}

static int top_mode(void) {
    return g_mode_stack.depth ? g_mode_stack.mode[g_mode_stack.depth - 1] : GAME_MODE_NONE;
}

/* ---- Window text capture (text_trace_hook) ---- */

#define TT_LINES  16
#define TT_GLYPHS 72

typedef struct {
    uint16_t x;
    char c;
} Glyph;

typedef struct {
    uint8_t n;
    Glyph g[TT_GLYPHS];
} TextLine;

static TextLine tt_lines[MAX_WINDOWS][TT_LINES];

/* Per window: where the previous character went. After a character the game
 * sets cursor_pixel_x = vwf_x (VWF-buffer relative); an explicit reposition
 * sets it window-relative. So "cursor_pixel_x == vwf_x" means "continues the
 * previous character", advanced by however far vwf_x moved. */
static struct {
    int y;
    int x;          /* window-relative pixel x of the previous character */
    int vwf;        /* vwf_x when it was printed */
    bool valid;
} tt_pos[MAX_WINDOWS];

/* Transcript: the line currently being printed, echoed as TEXT when done */
static char said_line[160];
static int said_len;
static int said_slot = -1, said_y = -1, said_last_x;
static uint8_t said_window_id;
static unsigned text_chars_printed;
#define UNTIL_SAID_KEEP 512
static char until_said[2048];
static int until_said_len;

static int window_slot(uint16_t window_id) {
    for (int i = 0; i < MAX_WINDOWS; i++)
        if (win.windows[i].active && win.windows[i].id == window_id)
            return i;
    return -1;
}

static void said_flush(void) {
    while (said_len > 0 && said_line[said_len - 1] == ' ')
        said_len--;
    if (said_len > 0) {
        said_line[said_len] = '\0';
        printf("TEXT w%u| %s\n", said_window_id, said_line);
        fflush(stdout);
    }
    said_len = 0;
    said_slot = -1;
    said_y = -1;
}

static void tt_clear_slot(int slot) {
    memset(tt_lines[slot], 0, sizeof(tt_lines[slot]));
    tt_pos[slot].valid = false;
}

static void text_trace(int event, uint16_t window_id, uint8_t eb_char) {
    int slot = window_slot(window_id);
    if (slot < 0)
        return;
    WindowInfo *w = &win.windows[slot];

    if (event != TEXT_TRACE_CHAR) {
        if (slot == said_slot)
            said_flush();
        if (event == TEXT_TRACE_SCROLL) {
            memmove(&tt_lines[slot][0], &tt_lines[slot][1], sizeof(TextLine) * (TT_LINES - 1));
            memset(&tt_lines[slot][TT_LINES - 1], 0, sizeof(TextLine));
            tt_pos[slot].y--;
        } else {
            tt_clear_slot(slot);
        }
        return;
    }

    char c = (eb_char >= 0x50 && eb_char <= 0xCF) ? eb_char_to_ascii(eb_char) : 0;
    if ((unsigned char)c >= 0x80) c = '?'; /* accented letters */
    if (!c)
        return;
    int y = w->text_y;
    int x = w->cursor_pixel_x;
    int span_from = -1; /* the previous character's pixels: (span_from, x) */
    if (tt_pos[slot].valid && tt_pos[slot].y == y && w->cursor_pixel_x == vwf_x) {
        int adv = (int)vwf_x - tt_pos[slot].vwf;
        if (adv < 0)
            adv += VWF_BUFFER_TILES * 8;
        x = tt_pos[slot].x + adv;
        span_from = tt_pos[slot].x;
    }
    tt_pos[slot].y = y;
    tt_pos[slot].x = x;
    tt_pos[slot].vwf = vwf_x;
    tt_pos[slot].valid = true;

    /* Grid copy: overwrite whatever glyph sat at this x, keep sorted by x.
     * Glyphs inside the previous character's span were drawn over too: when
     * a menu row is blanked without a trace event and dialogue prints there
     * ("Yes  No" then "@Ready!"), the old glyphs fall between the new ones. */
    if (y >= 0 && y < TT_LINES) {
        TextLine *ln = &tt_lines[slot][y];
        int j = 0;
        for (int i = 0; i < ln->n; i++) {
            int gx = ln->g[i].x;
            bool covered = (gx + 1 >= x && gx <= x + 1) || (span_from >= 0 && gx > span_from && gx < x);
            if (!covered)
                ln->g[j++] = ln->g[i];
        }
        ln->n = (uint8_t)j;
        if (ln->n < TT_GLYPHS) {
            int at = ln->n;
            while (at > 0 && ln->g[at - 1].x > x) {
                ln->g[at] = ln->g[at - 1];
                at--;
            }
            ln->g[at] = (Glyph){ (uint16_t)x, c };
            ln->n++;
        }
    }

    /* Transcript, in print order; a '@' bullet starts a new statement */
    if (slot != said_slot || y != said_y || x < said_last_x || c == '@')
        said_flush();
    if (said_len > 0 && x > said_last_x + 14 && said_len < (int)sizeof(said_line) - 3) {
        said_line[said_len++] = ' ';
        said_line[said_len++] = ' ';
    }
    if (said_len < (int)sizeof(said_line) - 1)
        said_line[said_len++] = c;
    said_slot = slot;
    said_y = y;
    said_window_id = (uint8_t)window_id;
    said_last_x = x;
    text_chars_printed++;
    if (until_active) {
        /* A sliding window over the printed text: said:WORD is checked every
         * frame, so when it fills, only the most recent text is kept */
        if (until_said_len >= (int)sizeof(until_said) - 1) {
            memmove(until_said, until_said + until_said_len - UNTIL_SAID_KEEP, UNTIL_SAID_KEEP);
            until_said_len = UNTIL_SAID_KEEP;
        }
        until_said[until_said_len++] = c;
        until_said[until_said_len] = '\0';
    }
}

/* Whether the window still shows something where a captured glyph went.
 * Some game paths blank a window's tilemap (or a row of it) without a trace
 * event; a glyph whose tile cells are all blank is no longer on screen. A text
 * line is 2 tile rows; a glyph (<= 8 px wide) touches tile columns x/8 and
 * (x+7)/8. */
static bool glyph_visible(const WindowInfo *w, int y, int x) {
    if (!w->content_tilemap || w->width < 3)
        return false;
    int cw = w->width - 2;
    for (int col = x / 8; col <= (x + 7) / 8 && col < cw; col++) {
        int upper = y * cw * 2 + col, lower = upper + cw;
        if (lower < w->content_tilemap_size && (w->content_tilemap[upper] || w->content_tilemap[lower]))
            return true;
    }
    return false;
}

/* Render one captured line as ASCII, spacing out column gaps. Glyphs whose
 * tiles have since been blanked are skipped. */
static void line_text(const WindowInfo *w, int y, const TextLine *ln, char *out, size_t cap) {
    size_t n = 0;
    int prev_x = -1;
    for (int i = 0; i < ln->n && n + 3 < cap; i++) {
        if (!glyph_visible(w, y, ln->g[i].x))
            continue;
        if (prev_x >= 0 && ln->g[i].x > prev_x + 14)
            out[n++] = ' ', out[n++] = ' ';
        out[n++] = ln->g[i].c;
        prev_x = ln->g[i].x;
    }
    while (n > 0 && out[n - 1] == ' ')
        n--;
    out[n] = '\0';
}

/* A window title as ASCII, with accented letters as '?'. */
static const char *title_text(const WindowInfo *w) {
    static char out[sizeof(w->title) + 1];
    size_t n = 0;
    for (; n < sizeof(w->title) && w->title[n]; n++)
        out[n] = (unsigned char)w->title[n] < 0x80 ? w->title[n] : '?';
    out[n] = '\0';
    return out;
}

static void print_windows(void) {
    said_flush();
    /* Walk the draw-order list bottom to top */
    for (int s = win.window_head; s >= 0 && s < MAX_WINDOWS; s = win.windows[s].next) {
        WindowInfo *w = &win.windows[s];
        if (!w->active)
            continue;
        bool any = false;
        for (int y = 0; y < TT_LINES; y++) {
            char buf[256];
            line_text(w, y, &tt_lines[s][y], buf, sizeof(buf));
            if (!buf[0])
                continue;
            printf("WIN w%u%s%s%s%s| %s\n", w->id, w->id == win.current_focus_window ? "*" : "",
                   w->title[0] ? " [" : "", title_text(w), w->title[0] ? "]" : "", buf);
            any = true;
        }
        if (!any && w->title[0])
            printf("WIN w%u| [%s]\n", w->id, title_text(w));
    }
    /* The focused menu (if a menu is being driven) */
    WindowInfo *f = win.current_focus_window != WINDOW_ID_NONE ? get_window(win.current_focus_window) : NULL;
    if (f && f->menu_count > 0) {
        printf("MENU_FONT w%u=%u\n", f->id, f->font);
        printf("MENU w%u|", f->id);
        for (int i = 0; i < f->menu_count && i < 24; i++) {
            printf(" %s", i == f->current_option ? ">[" : "[");
            for (const char *c = window_menu_item(f, i)->label; *c; c++)
                putchar((unsigned char)*c < 0x80 ? *c : '?'); /* accented letters */
            putchar(']');
        }
        printf("\n");
    }
    fflush(stdout);
}

/* ---- State queries ---- */

/* Why the player can't walk right now, or NULL if they can. */
static const char *not_idle_reason(void) {
    if (g_mode_stack.depth != 1 || g_mode_stack.mode[0] != GAME_MODE_OVERWORLD)
        return "modes";
    if (ow.battle_mode || ow.battle_swirl_countdown || ow.enemy_has_been_touched)
        return "battle";
    if (ow.pending_interactions)
        return "interaction";
    if (ow.input_disable_frame_counter)
        return "input-disabled";
    if (entities.tick_callback_hi[PARTY_LEADER_ENTITY_INDEX] & (OBJECT_TICK_DISABLED | OBJECT_MOVE_DISABLED))
        return "leader-frozen";
    /* The leader moves by itself: an escalator ride, a stairs walk, a
     * camera_mode auto-move, or a replayed auto-movement (door/escalator
     * approach). UPDATE_LEADER_MOVEMENT ignores the pad meanwhile. */
    if (game_state.walking_style == WALKING_STYLE_ESCALATOR)
        return "escalator";
    if (game_state.walking_style == WALKING_STYLE_STAIRS)
        return "stairs";
    if (game_state.camera_mode)
        return "auto-move";
    if (ow.demo_frames_left || (ow.player_movement_flags & 0x02))
        return "auto-walk";
    /* The brightness this logic frame ended with: ppu.inidisp already holds
     * the next NMI's fade step, which the original applies after its
     * WAIT_UNTIL_NEXT_FRAME. */
    if ((g_inidisp_logic_end & 0x80) || (g_inidisp_logic_end & 0x0F) != 0x0F)
        return "fade";
    return NULL;
}

static bool player_idle(void) {
    return not_idle_reason() == NULL;
}

/* A text prompt is waiting for a button (TP_TEXTSPEED advances by itself) */
static bool text_prompt_waiting(void) {
    if (top_mode() != GAME_MODE_TEXT_PROMPT)
        return false;
    uint8_t phase = g_mode_stack.state[g_mode_stack.depth - 1].text_prompt.phase;
    return phase == TP_WAIT_BUTTON || phase == TP_TRIANGLE;
}

static bool waiting_for_input(void) {
    if (player_idle() || text_prompt_waiting())
        return true;
    switch (top_mode()) {
    case GAME_MODE_SELECTION_MENU:
    case GAME_MODE_CHAR_SELECT:
    case GAME_MODE_NUMBER_SELECT:
    case GAME_MODE_TEXT_INPUT:
    case GAME_MODE_NAMING_PROMPT:
    case GAME_MODE_BATTLE_ENEMY_SELECT:
    case GAME_MODE_BATTLE_ROW_SELECT:
        return true;
    default:
        return false;
    }
}

static void print_eb(const uint8_t *s, int max) {
    for (int i = 0; i < max && s[i]; i++)
        putchar(s[i] < 0xB0 ? eb_char_to_ascii(s[i]) : '?');
}

/* Affliction names by group (0-based) and value; NULL = print the number */
static const char *const status_names[7][8] = {
    { NULL, "unconscious", "diamondized", "paralyzed", "nauseous", "poisoned", "sunstroke", "cold" },
    { NULL, "mushroomized", "possessed" },
    { NULL, "asleep", "crying", "immobilized", "solidified" },
    { NULL, "strange" },
    { NULL, "cant-concentrate", NULL, NULL, "cant-concentrate4" },
    { NULL, "homesick" },
    { NULL, "psi-shield-power", "psi-shield", "shield-power", "shield" },
};

/* " st=G:NAME,..." for every nonzero affliction group (1-based, as `status`) */
static void print_afflictions(const CharStruct *c) {
    bool any = false;
    for (int g = 0; g < 7; g++) {
        uint8_t v = c->afflictions[g];
        if (!v)
            continue;
        printf("%s%d:", any ? "," : " st=", g + 1);
        if (v < 8 && status_names[g][v])
            printf("%s", status_names[g][v]);
        else
            printf("%u", v);
        any = true;
    }
}

/* Surface flags (SURFACE_FLAGS in include/enums.asm) as words */
static void print_surface(uint16_t sf) {
    printf(" surface=0x%02X", sf & 0xFF);
    if (!(sf & 0xFF))
        return;
    printf("(");
    const char *sep = "";
    if ((sf & 0x0C) == 0x0C)
        printf("%sdeep-water", sep), sep = ",";
    else if (sf & 0x08)
        printf("%sshallow-water", sep), sep = ",";
    else if (sf & 0x04)
        printf("%ssunstroke", sep), sep = ",";
    if (sf & 0x10)
        printf("%sladder-stairs", sep), sep = ",";
    if (sf & 0x01)
        printf("%shide-lower", sep), sep = ",";
    if (sf & 0x02)
        printf("%shide-upper", sep), sep = ",";
    if (sf & 0x80)
        printf("%ssolid", sep), sep = ",";
    printf(")");
}

static void print_state(const char *label) {
    said_flush();
    printf("STATE %s frame=%u modes=[", label[0] ? label : "-", (unsigned)core.frame_counter);
    for (int i = 0; i < g_mode_stack.depth; i++)
        printf("%s%s", i ? ">" : "", mode_name(g_mode_stack.mode[i]));
    uint16_t dir = game_state.leader_direction;
    const char *why = not_idle_reason();
    printf("] idle=%s input=%d pos=(%u,%u) dir=%s music=%u money=%u battle=%u ow_enemies=%u",
           why ? why : "yes", waiting_for_input(), game_state.leader_x_coord, game_state.leader_y_coord,
           dir < 8 ? dir_names[dir] : "?", ml.current_map_music_track, (unsigned)game_state.money_carried,
           ow.battle_mode, ow.overworld_enemy_count);
    /* Post-battle invulnerability: the party sprites blink every other frame */
    if (ow.player_intangibility_frames)
        printf(" blink=%u", ow.player_intangibility_frames);
    if (ppu.tm_hdma_active)
        printf(" bars=%u", bt.letterbox_top_end);
    print_surface(game_state.trodden_tile_type);
    if (game_state.walking_style)
        printf(" walk=%u", game_state.walking_style);
    if (game_state.party_status)
        printf(" party_status=%u", game_state.party_status);
    if (ow.debug_flag)
        printf(" debug=1");
    printf("\n");

    printf("PARTY");
    for (int i = 0; i < game_state.party_count && i < 6; i++) {
        uint8_t id = game_state.party_members[i];
        if (id < 1 || id > TOTAL_PARTY_COUNT)
            continue;
        const CharStruct *c = &party_characters[id - 1];
        printf("%s %u:", i ? " |" : "", id);
        uint8_t name[CHARACTER_NAME_SIZE + 1];
        character_name(id - 1, name);
        print_eb(name, CHARACTER_NAME_SIZE);
        printf(" L%u HP %u/%u PP %u/%u", c->level, c->current_hp, c->max_hp, c->current_pp, c->max_pp);
        print_afflictions(c);
    }
    printf("\n");

    /* In battle = BATTLE_MODE_FLAG; it is cleared at the
     * battle's teardown, before the BATTLE mode pops and the map reloads. */
    bool in_battle = bt.battle_mode_flag != 0;

    /* Followers: (dx,dy) of each party entity from the leader entity, in
     * party order. A hidden follower (spacing / no sprite) is marked. */
    if (!in_battle && (game_state.party_count > 1 || ow.mini_ghost_entity_id >= 0)) {
        int lead = game_state.current_party_members;
        printf("FOLLOW");
        for (int i = 0; i < game_state.party_count && i < TOTAL_PARTY_COUNT; i++) {
            int e = read_u16_le(&game_state.party_entity_slots[i * 2]);
            if (e == lead || e < 0 || e >= MAX_ENTITIES || entities.script_table[e] == ENTITY_NONE)
                continue;
            printf(" %u:(%+d,%+d)%s", game_state.party_order[i], entities.abs_x[e] - entities.abs_x[lead],
                   entities.abs_y[e] - entities.abs_y[lead], entities.animation_frame[e] == -1 ? "hidden" : "");
        }
        if (ow.mini_ghost_entity_id >= 0 && ow.mini_ghost_entity_id < MAX_ENTITIES) {
            int g = ow.mini_ghost_entity_id;
            printf(" ghost:(%+d,%+d)%s", entities.abs_x[g] - entities.abs_x[lead],
                   entities.abs_y[g] - entities.abs_y[lead], entities.animation_frame[g] == -1 ? "hidden" : "");
        }
        printf("\n");
    }

    /* Nearby overworld entities (not the party), relative to the leader */
    if (!in_battle) {
        bool any = false;
        for (int e = entities.first_entity; e >= 0 && e < MAX_ENTITIES; e = entities.next_entity[e]) {
            if (e >= PARTY_LEADER_ENTITY_INDEX || entities.script_table[e] == ENTITY_NONE ||
                entities.npc_ids[e] == 0xFFFF)
                continue;
            int dx = entities.abs_x[e] - (int)game_state.leader_x_coord;
            int dy = entities.abs_y[e] - (int)game_state.leader_y_coord;
            bool enemy = (entities.npc_ids[e] & 0x8000) != 0;
            if (!enemy && (dx < -160 || dx > 160 || dy < -128 || dy > 128))
                continue;
            printf(any ? " |" : "NEAR");
            any = true;
            if (enemy && enemy_config_table && entities.enemy_ids[e] >= 0) {
                printf(" enemy ");
                print_eb(enemy_config_table[entities.enemy_ids[e]].name, ENEMY_NAME_SIZE);
            } else {
                printf(" npc%u", entities.npc_ids[e]);
            }
            printf(" (%+d,%+d)", dx, dy);
        }
        if (any)
            printf("\n");
    }

    if (in_battle && enemy_config_table) {
        printf("ENEMIES");
        for (int i = FIRST_ENEMY_INDEX; i < BATTLER_COUNT; i++) {
            const Battler *b = &bt.battlers_table[i];
            if (!b->consciousness)
                continue;
            printf(" [%d] ", i - FIRST_ENEMY_INDEX);
            print_eb(enemy_config_table[b->id].name, ENEMY_NAME_SIZE);
            printf(" hp=%u/%u", b->hp, b->hp_max);
        }
        printf("\n");
    }
    fflush(stdout);
}

/* ---- Screenshot ---- */

static bool write_png(const char *path, const pixel_t *fb, int w, int h) {
    uint32_t *pixels = malloc((size_t)w * (size_t)h * sizeof(*pixels));
    if (!pixels)
        return false;
    for (int i = 0; i < w * h; i++)
        pixels[i] = pixel_to_rgb888(fb[i]);
    bool ok = png_write(path, pixels, w, h);
    free(pixels);
    return ok;
}

/* shot [--crop W H] [--zoom N] [LABEL|PATH.png]
 * --crop cuts a WxH box centred on the party leader (clamped to the frame);
 * --zoom scales the result up N times (nearest neighbour). */
static void take_shot(const char *line) {
    /* The frame just rendered shows the state after all earlier input. If
     * frame-skip dropped this frame's render, render it now. */
    if (!frame_was_rendered) {
        platform_render_frame(NULL);
        frame_was_rendered = true;
    }
    char buf[256], arg[128] = "";
    int cw = 0, ch = 0, zoom = 1;
    snprintf(buf, sizeof(buf), "%s", line);
    char *save = NULL;
    strtok_r(buf, " \t\r\n", &save); /* "shot" */
    for (char *tok = strtok_r(NULL, " \t\r\n", &save); tok; tok = strtok_r(NULL, " \t\r\n", &save)) {
        if (strcmp(tok, "--crop") == 0) {
            char *w = strtok_r(NULL, " \t\r\n", &save), *h = w ? strtok_r(NULL, " \t\r\n", &save) : NULL;
            cw = w ? atoi(w) : 0;
            ch = h ? atoi(h) : 0;
            if (cw <= 0 || ch <= 0) {
                script_error("usage: shot --crop W H [--zoom N] [LABEL]%s", "");
                return;
            }
        } else if (strcmp(tok, "--zoom") == 0) {
            char *z = strtok_r(NULL, " \t\r\n", &save);
            zoom = z ? atoi(z) : 0;
            if (zoom < 1 || zoom > 16) {
                script_error("usage: shot ... --zoom N (1-16)%s", "");
                return;
            }
        } else {
            snprintf(arg, sizeof(arg), "%s", tok);
        }
    }

    const pixel_t *fb = video_last_frame();
    char path[256];
    size_t len = strlen(arg);
    if (len > 4 && strcmp(arg + len - 4, ".png") == 0) {
        snprintf(path, sizeof(path), "%s", arg);
    } else {
        make_dir("shots");
        snprintf(path, sizeof(path), "shots/%04d%s%s.png", shot_counter, arg[0] ? "-" : "", arg);
    }
    shot_counter++;

    int x0 = 0, y0 = 0, w = EB_VIEWPORT_WIDTH, h = EB_VIEWPORT_HEIGHT;
    if (cw > 0) {
        int lead = game_state.current_party_members;
        /* screen_x/y are already viewport pixels (BG scroll includes the pad) */
        int cx = entities.screen_x[lead];
        int cy = entities.screen_y[lead] - 8; /* feet -> body */
        w = cw < EB_VIEWPORT_WIDTH ? cw : EB_VIEWPORT_WIDTH;
        h = ch < EB_VIEWPORT_HEIGHT ? ch : EB_VIEWPORT_HEIGHT;
        x0 = cx - w / 2;
        y0 = cy - h / 2;
        x0 = x0 < 0 ? 0 : (x0 > EB_VIEWPORT_WIDTH - w ? EB_VIEWPORT_WIDTH - w : x0);
        y0 = y0 < 0 ? 0 : (y0 > EB_VIEWPORT_HEIGHT - h ? EB_VIEWPORT_HEIGHT - h : y0);
    }
    bool ok = false;
    if (fb && x0 == 0 && y0 == 0 && w == EB_VIEWPORT_WIDTH && h == EB_VIEWPORT_HEIGHT && zoom == 1) {
        ok = write_png(path, fb, w, h);
    } else if (fb) {
        int ow_ = w * zoom, oh = h * zoom;
        pixel_t *out = malloc(sizeof(pixel_t) * (size_t)ow_ * (size_t)oh);
        if (out) {
            for (int y = 0; y < oh; y++)
                for (int x = 0; x < ow_; x++)
                    out[y * ow_ + x] = fb[(y0 + y / zoom) * EB_VIEWPORT_WIDTH + x0 + x / zoom];
            ok = write_png(path, out, ow_, oh);
            free(out);
        }
    }
    if (ok) {
        printf("SHOT %s frame=%u", path, (unsigned)core.frame_counter);
        if (cw > 0 || zoom > 1)
            printf(" box=%d,%d,%dx%d zoom=%d", x0, y0, w, h, zoom);
        printf("\n");
    } else {
        script_error("cannot write screenshot %s", path);
    }
    fflush(stdout);
}

/* ---- Script input ---- */

static bool open_script(const char *path, bool session) {
    if (session) {
        /* O_RDWR keeps a writer open ourselves, so the FIFO never reports EOF
         * between driver writes; reads simply block until a command arrives. */
        int fd = open(path, O_RDWR);
        script_file = fd >= 0 ? fdopen(fd, "r") : NULL;
    } else {
        script_file = fopen(path, "r");
    }
    if (!script_file) {
        fprintf(stderr, "input script: cannot open %s\n", path);
        return false;
    }
    text_trace_hook = text_trace;
    return true;
}

bool input_script_open(const char *path) {
    return open_script(path, false);
}

bool input_script_open_session(const char *path) {
    return open_script(path, true);
}

bool input_script_active(void) {
    return script_file != NULL || hold_frames > 0 || until_active || press_left > 0;
}

static uint16_t parse_buttons(char *s) {
    static const struct { const char *name; uint16_t bit; } names[] = {
        {"A", PAD_A}, {"B", PAD_B}, {"X", PAD_X}, {"Y", PAD_Y},
        {"L", PAD_L}, {"R", PAD_R}, {"START", PAD_START}, {"SELECT", PAD_SELECT},
        {"UP", PAD_UP}, {"DOWN", PAD_DOWN}, {"LEFT", PAD_LEFT}, {"RIGHT", PAD_RIGHT},
    };
    uint16_t pad = 0;
    if (strcmp(s, "-") == 0 || !s[0])
        return 0;
    char *save = NULL;
    for (char *tok = strtok_r(s, "+", &save); tok; tok = strtok_r(NULL, "+", &save)) {
        for (char *p = tok; *p; p++)
            *p = (char)toupper((unsigned char)*p);
        size_t i;
        for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
            if (strcmp(tok, names[i].name) == 0) {
                pad |= names[i].bit;
                break;
            }
        }
        if (i == sizeof(names) / sizeof(names[0]))
            script_error("unknown button '%s'", tok);
    }
    return pad;
}

/* in/out/idle/input must hold this many frames in a row (with buttons
 * released meanwhile): a menu or prompt ignores input on its first frame, so
 * a press sent at once would be lost */
#define UNTIL_STABLE_FRAMES 3
static int until_stable;

static bool until_settled(bool cond) {
    until_stable = cond ? until_stable + 1 : 0;
    return until_stable >= UNTIL_STABLE_FRAMES;
}

static bool until_met(void) {
    switch (until_kind) {
    case UC_IN: return until_settled(mode_on_stack(until_mode));
    case UC_OUT: return until_settled(!mode_on_stack(until_mode));
    case UC_IDLE: return until_settled(player_idle());
    case UC_INPUT: return until_settled(waiting_for_input());
    case UC_TEXT: return until_said_len > 0;
    case UC_SAID: return strstr(until_said, until_word) != NULL;
    case UC_BATTLE:
        return ow.battle_mode || ow.battle_swirl_countdown || ow.enemy_has_been_touched ||
               mode_on_stack(GAME_MODE_BATTLE);
    case UC_POS: {
        /* A battle also ends the walk, so a route can fight and replan. */
        if (ow.battle_mode || ow.battle_swirl_countdown || ow.enemy_has_been_touched ||
            mode_on_stack(GAME_MODE_BATTLE))
            return true;
        int v = until_axis == 'x' ? game_state.leader_x_coord : game_state.leader_y_coord;
        return until_cmp == '<' ? v < until_pos : v > until_pos;
    }
    default: return true;
    }
}

/* One frame of an 'until' command. Returns false once it has finished. */
static bool until_step(uint16_t *pad) {
    bool met = until_met();
    if (met || until_left <= 0) {

        printf("UNTIL %s after %d frames (frame=%u)\n", met ? "met" : "TIMEOUT", until_elapsed,
               (unsigned)core.frame_counter);
        fflush(stdout);
        until_active = false;
        return false;
    }
    if (strcmp(until_pattern, "advance") == 0 || strcmp(until_pattern, "advance3") == 0) {
        /* Tap A only while a text prompt waits for it. advance3 holds each
         * tap 3 frames (3 up): a tap the original reads late after a lag
         * frame still lands */
        int period = until_pattern[7] == '3' ? 6 : 2;
        *pad = (text_prompt_waiting() && (until_elapsed % period) < period / 2) ? PAD_A : 0;
        until_elapsed++;
        until_left--;
        return true;
    }
    char buf[128];
    int nseg = 1;
    for (const char *c = until_pattern; *c; c++)
        nseg += (*c == '|');
    int seg = (until_elapsed / 48) % nseg;
    const char *start = until_pattern;
    for (int i = 0; i < seg; i++)
        start = strchr(start, '|') + 1;
    size_t len = strcspn(start, "|");
    memcpy(buf, start, len);
    buf[len] = '\0';
    bool tap = len > 0 && buf[len - 1] == '*';
    if (tap)
        buf[len - 1] = '\0';
    *pad = parse_buttons(buf);
    if ((tap && (until_elapsed & 1)) || until_stable > 0)
        *pad = 0; /* release while an idle/input condition settles */
    until_elapsed++;
    until_left--;
    return true;
}

static bool start_until(const char *line) {
    char cond[96] = "", a2[128] = "", a3[128] = "";
    int n = sscanf(line, "%*s %95s %127s %127s", cond, a2, a3);
    if (n < 1) {
        script_error("bad until%s", "");
        return false;
    }
    int max = 3600;
    const char *pattern = "-";
    if (n >= 2 && isdigit((unsigned char)a2[0])) {
        max = atoi(a2);
        if (n >= 3)
            pattern = a3;
    } else if (n >= 2) {
        pattern = a2;
    }
    if (strncmp(cond, "in:", 3) == 0 || strncmp(cond, "out:", 4) == 0) {
        until_kind = cond[0] == 'i' ? UC_IN : UC_OUT;
        until_mode = parse_mode(strchr(cond, ':') + 1);
        if (until_mode < 0) {
            script_error("unknown mode in '%s'", cond);
            return false;
        }
    } else if (strncmp(cond, "said:", 5) == 0) {
        until_kind = UC_SAID;
        snprintf(until_word, sizeof(until_word), "%.*s", (int)sizeof(until_word) - 1, cond + 5);
    } else if (strcmp(cond, "idle") == 0) {
        until_kind = UC_IDLE;
    } else if (strcmp(cond, "input") == 0) {
        until_kind = UC_INPUT;
    } else if (strcmp(cond, "text") == 0) {
        until_kind = UC_TEXT;
    } else if (strcmp(cond, "battle") == 0) {
        until_kind = UC_BATTLE;
    } else if ((cond[0] == 'x' || cond[0] == 'y') && (cond[1] == '<' || cond[1] == '>') &&
               isdigit((unsigned char)cond[2])) {
        until_kind = UC_POS;
        until_axis = cond[0];
        until_cmp = cond[1];
        until_pos = atoi(cond + 2);
    } else {
        script_error("unknown until condition '%s'", cond);
        return false;
    }
    until_left = max;
    until_elapsed = 0;
    until_stable = 0;
    until_said_len = 0;
    until_said[0] = '\0';
    snprintf(until_pattern, sizeof(until_pattern), "%s", pattern);
    until_active = true;
    return true;
}

static CharStruct *party_char(int id) {
    if (id < 1 || id > TOTAL_PARTY_COUNT) {
        script_error("bad character id%s", "");
        return NULL;
    }
    return &party_characters[id - 1];
}

/* During a battle, the battler for party member CHAR_INDEX (0-based), or
 * NULL. The battler keeps its own HP/PP targets and afflictions: damage is
 * taken from battler.hp_target (REDUCE_HP), which SET_HP then copies to the
 * char_struct's current_hp_target, and the afflictions are copied back to the
 * char_struct after each action. So a poke to the char_struct alone is
 * overwritten (or undone by the next hit) until the battle ends. */
static Battler *party_battler(int char_index) {
    if (!mode_on_stack(GAME_MODE_BATTLE))
        return NULL;
    for (int i = 0; i < FIRST_ENEMY_INDEX; i++) {
        Battler *b = &bt.battlers_table[i];
        if (b->consciousness && b->ally_or_enemy == 0 && b->npc_id == 0 && b->row == char_index)
            return b;
    }
    return NULL;
}

/* Set a party member's HP / PP (current and roller target), and its battler's */
static void poke_hp(CharStruct *c, uint16_t hp) {
    c->current_hp = c->current_hp_target = hp;
    Battler *b = party_battler((int)(c - party_characters));
    if (b)
        b->hp = b->hp_target = hp;
}

static void poke_pp(CharStruct *c, uint16_t pp) {
    c->current_pp = c->current_pp_target = pp;
    Battler *b = party_battler((int)(c - party_characters));
    if (b)
        b->pp = b->pp_target = pp;
}

/* Run one instant/deferred command. Returns false if the command must end
 * this frame's command processing (it waits on the root boundary). */
static FILE *pad_log;

/* `egroup N`: the battle group forced onto every overworld enemy, -1 = off. */
static int egroup_override = -1;

/* Every overworld enemy (ENTITY_NPC_IDS = group + 0x8000) gets battle group
 * egroup_override, and the enemies of that group (ENEMY_BATTLE_GROUPS_TABLE,
 * each repeated by its count) in turn as its ENTITY_ENEMY_IDS: the touched one
 * is what INITIATE_ENEMY_ENCOUNTER puts in the battle, and the group's others
 * join from the enemies around it that pathfind in. Returns the count. */
static int egroup_apply(void) {
    if (egroup_override < 0)
        return 0;
    const uint8_t *ptrs = ASSET_DATA(ASSET_DATA_BTL_ENTRY_PTR_TABLE_BIN);
    const uint8_t *groups = ASSET_DATA(ASSET_DATA_ENEMY_BATTLE_GROUPS_TABLE_BIN);
    const uint8_t *e8 = ptrs + (uint32_t)egroup_override * 8;
    const uint8_t *g = groups + (((uint32_t)e8[0] | (uint32_t)e8[1] << 8 | (uint32_t)e8[2] << 16) - 0xD0D52D);
    int16_t list[16];
    int len = 0;
    for (; *g != 0xFF; g += 3)
        for (int c = 0; c < *g && len < 16; c++)
            list[len++] = (int16_t)read_u16_le(g + 1);
    int n = 0;
    for (int e = 0; e < MAX_ENTITIES; e++) {
        if (entities.script_table[e] == -1 || entities.npc_ids[e] == 0xFFFF ||
            !(entities.npc_ids[e] & 0x8000))
            continue;
        entities.npc_ids[e] = (uint16_t)(0x8000 | egroup_override);
        if (len)
            entities.enemy_ids[e] = list[n % len];
        n++;
    }
    return n;
}

/* The game's only window. SDL can number it above 1. */
static SDL_Window *script_window(void) {
    SDL_Window *w = NULL;
    for (Uint32 id = 1; !w && id < 8; id++)
        w = SDL_GetWindowFromID(id);
    return w;
}

/* backdrop PATH.png: a second screen's picture of the battle */
static void backdrop_command(const char *path) {
    static uint32_t picture[BACKDROP_WIDTH * BACKDROP_HEIGHT];
    if (!battle_backdrop(picture)) {
        script_error("no battle to draw%s", "");
        return;
    }
    if (!png_write(path, picture, BACKDROP_WIDTH, BACKDROP_HEIGHT))
        script_error("cannot write %s", path);
}

static bool run_command(const char *cmd, const char *arg, const char *line, uint16_t *aux) {
    int v1 = 0, v2 = 0, v3 = 0;
    int nv = sscanf(line, "%*s %d %d %d", &v1, &v2, &v3);

    if (strcmp(cmd, "padlog") == 0) {
        if (pad_log)
            fclose(pad_log);
        pad_log = strcmp(arg, "off") == 0 ? NULL : fopen(arg, "w");
        printf("PADLOG %s\n", pad_log ? arg : "off");
    } else if (strcmp(cmd, "shot") == 0) {
        take_shot(line);
    } else if (strcmp(cmd, "winshot") == 0) {
        platform_video_request_window_shot(arg);
    } else if (strcmp(cmd, "state") == 0) {
        print_state(arg);
    } else if (strcmp(cmd, "text") == 0) {
        print_windows();
    } else if (strcmp(cmd, "say") == 0) {
        /* Run a text script by SNES address, as an NPC or object would. */
        unsigned long addr = strtoul(arg, NULL, 16);
        if (!arg[0] || addr < 0x100000 || addr > 0xFFFFFF) {
            script_error("usage: say ADDR (hex text address)%s", "");
        } else {
            /* NPC scripts print into the text window talk_to opens. */
            create_window(WINDOW_TEXT_STANDARD);
            freeze_and_queue_text_interaction((uint32_t)addr);
            printf("SAY %06lX\n", addr);
        }
    } else if (strcmp(cmd, "sync") == 0) {
        said_flush();
        printf("SYNC %s frame=%u\n", arg, (unsigned)core.frame_counter);
        fflush(stdout);
    } else if (strcmp(cmd, "flag") == 0) {
        if (nv < 1 || v1 < 1 || v1 >= EVENT_FLAG_COUNT) {
            script_error("usage: flag N [0|1]%s", "");
        } else {
            if (nv >= 2) {
                if (v2)
                    event_flag_set((uint16_t)v1);
                else
                    event_flag_clear((uint16_t)v1);
            }
            printf("FLAG %d = %d\n", v1, event_flag_get((uint16_t)v1));
        }
    } else if (strcmp(cmd, "learnpsi") == 0) {
        if (nv != 1 || v1 < 1 || v1 > 4)
            script_error("usage: learnpsi ID (1-4)%s", "");
        else if (!player_idle())
            script_error("learnpsi needs an idle overworld: %s", not_idle_reason());
        else
            learn_special_psi((uint16_t)v1);
    } else if (strcmp(cmd, "join") == 0) {
        if (nv != 1 || v1 < 1 || v1 > 8)
            script_error("usage: join CHAR (1-8; 5 to 8 are guests)%s", "");
        else if (!player_idle())
            script_error("join needs an idle overworld: %s", not_idle_reason());
        else
            add_char_to_party((uint16_t)v1);
    } else if (strcmp(cmd, "store") == 0) {
        if (nv != 1 || v1 < 1 || v1 > 253 || !get_item_entry((uint16_t)v1))
            script_error("usage: store ITEM (1-253)%s", "");
        else if (!player_idle())
            script_error("store needs an idle overworld: %s", not_idle_reason());
        else if (!escargo_express_store((uint16_t)v1))
            script_error("Escargo Express storage is full%s", "");
    } else if (strcmp(cmd, "give") == 0) {
        const ItemConfig *item = nv >= 1 && v1 >= 1 && v1 <= 0xFF ? get_item_entry((uint16_t)v1) : NULL;
        if (!item) {
            script_error("usage: give ITEM [CHAR] (ITEM = item id 1-253)%s", "");
        } else if (nv >= 2 && !party_char(v2)) {
            /* party_char printed the error */
        } else {
            /* Write the item into the first empty slot directly:
             * GIVE_ITEM_TO_CHARACTER would also start a timed transformation (Fresh Egg,
             * Chick: a RAND call and the 60-frame check timer) or update the teddy bear
             * party, which the original never sees, so the 2 sides would part there */
            uint16_t got = 0;
            int n = nv >= 2 ? 1 : (game_state.party_count < 6 ? game_state.party_count : 6);
            for (int i = 0; i < n && !got; i++) {
                int c = nv >= 2 ? v2 : game_state.party_members[i];
                if (c < 1 || c > 6)
                    continue;
                for (int k = 0; k < ITEM_INVENTORY_SIZE; k++) {
                    if (party_characters[c - 1].items[k] == 0) {
                        party_characters[c - 1].items[k] = (uint8_t)v1;
                        got = (uint16_t)c;
                        break;
                    }
                }
            }
            printf("GIVE item %d (", v1);
            print_eb(item->name, ITEM_NAME_LEN);
            if (got) {
                printf(") -> char %u ", got);
                uint8_t name[CHARACTER_NAME_SIZE + 1];
                character_name(got - 1, name);
                print_eb(name, CHARACTER_NAME_SIZE);
                printf("\n");
            } else if (nv >= 2) {
                printf(") FAILED: char %d's inventory is full\n", v2);
            } else {
                printf(") FAILED: every party inventory is full\n");
            }
        }
    } else if (strcmp(cmd, "peek") == 0) {
        /* peek BUFFER [INDEX] [COUNT]: 16-bit words of ert.buffer from 2*INDEX (the asm's
         * BUFFER, $7F0000). No other symbol exists here. */
        char sym[32] = "";
        int idx = 0, cnt = 1;
        int np = sscanf(line, "%*s %31s %i %i", sym, &idx, &cnt);
        if (np < 1 || strcmp(sym, "BUFFER") != 0 || idx < 0 || cnt < 1) {
            printf("ERR usage: peek BUFFER [INDEX] [COUNT]\n");
        } else {
            printf("PEEK BUFFER[%d]", idx);
            for (int k = 0; k < cnt; k++) {
                size_t off = (size_t)(2 * (idx + k));
                if (off + 2 <= BUFFER_SIZE)
                    printf(" %04X", read_u16_le(&ert.buffer[off]));
                else
                    printf(" ----");
            }
            printf("\n");
        }
    } else if (strcmp(cmd, "colmap") == 0) {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        char path[1024] = "";
        if (sscanf(line, "%*s %i %i %i %i %1023s", &x0, &y0, &x1, &y1, path) != 5 || x1 < x0 || y1 < y0 ||
            x0 < 0 || y0 < 0 || x1 >= 0x10000 || y1 >= 0x10000) {
            script_error("usage: colmap X0 Y0 X1 Y1 PATH%s", "");
            return true;
        }
        uint16_t tx = (uint16_t)(x0 / 8), ty = (uint16_t)(y0 / 8);
        uint16_t w = (uint16_t)(x1 / 8 - tx + 1), h = (uint16_t)(y1 / 8 - ty + 1);
        FILE *f = fopen(path, "wb");
        if (!f) {
            script_error("cannot write %s", path);
            return true;
        }
        uint8_t head[8] = {(uint8_t)tx, (uint8_t)(tx >> 8), (uint8_t)ty, (uint8_t)(ty >> 8),
                           (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)h, (uint8_t)(h >> 8)};
        fwrite(head, 1, sizeof(head), f);
        for (uint16_t y = 0; y < h; y++)
            for (uint16_t x = 0; x < w; x++)
                fputc(map_collision_flags_at((int16_t)(tx + x), (int16_t)(ty + y)), f);
        fclose(f);
        printf("COLMAP %s %ux%u tiles from (%u,%u)\n", path, w, h, tx, ty);
    } else if (strcmp(cmd, "ents") == 0) {
        for (int i = 0; i < MAX_ENTITIES; i++) {
            if (entities.script_table[i] < 0)
                continue;
            printf("ENT %d script=%d sprite=%d npc=%u pos=(%d,%d) vars=", i, entities.script_table[i],
                   entities.sprite_ids[i], entities.npc_ids[i], entities.abs_x[i], entities.abs_y[i]);
            for (int v = 0; v < 8; v++)
                printf("%s%d", v ? "," : "", entities.var[v][i]);
            printf("\n");
        }
    } else if (strcmp(cmd, "frac") == 0) {
        /* Sub-pixel positions: the leader's (game_state) and entity slot 24's */
        printf("FRAC leader=%04X,%04X ent24=%04X,%04X bright=%02X fade=%d/%d\n", game_state.leader_x_frac,
               game_state.leader_y_frac, entities.frac_x[24], entities.frac_y[24], g_inidisp_logic_end, fade_state.step, fade_state.counter);
    } else if (strcmp(cmd, "hpt") == 0) {
        printf("HPT");
        for (int i = 0; i < game_state.party_count && i < 6; i++) {
            uint8_t id = game_state.party_members[i];
            if (id < 1 || id > TOTAL_PARTY_COUNT)
                continue;
            const CharStruct *c = &party_characters[id - 1];
            printf(" %u:%u/%u", id, c->current_hp_target, c->current_pp_target);
        }
        printf(" exp");
        for (int i = 0; i < game_state.party_count && i < 6; i++) {
            uint8_t id = game_state.party_members[i];
            if (id >= 1 && id <= TOTAL_PARTY_COUNT)
                printf(" %u", (unsigned)party_characters[id - 1].exp);
        }
        printf(" bank %u\n", (unsigned)game_state.bank_balance);
    } else if (strcmp(cmd, "rng") == 0) {
        if (nv >= 2) {
            rng_state.a = (uint16_t)v1;
            rng_state.b = (uint16_t)v2;
        }
        printf("RNG %u %u\n", (unsigned)rng_state.a, (unsigned)rng_state.b);
    } else if (strcmp(cmd, "fc") == 0) {
        /* The asm's FRAME_COUNTER is 1 byte; seed it before comparing
         * runs (its phase picks the HP/PP roller's member, blink phases...). */
        if (nv >= 1)
            core.frame_counter = (uint16_t)((core.frame_counter & 0xFF00) | (v1 & 0xFF));
        printf("FC %u\n", (unsigned)(core.frame_counter & 0xFF));
    } else if (strcmp(cmd, "digest") == 0) {
        /* Raw state for comparing runs: event flags (hex), each party member's items, every live
         * entity (slot:script@x,y/dir/sprite), open windows and the focus. */
        printf("DIGEST flags=");
        for (int i = 0; i < EVENT_FLAG_COUNT / 8; i++)
            printf("%02x", event_flags[i]);
        printf(" items=");
        for (int i = 0; i < game_state.party_count && i < 6; i++) {
            uint8_t id = game_state.party_members[i];
            if (id < 1 || id > TOTAL_PARTY_COUNT)
                continue;
            printf("%s%u:", i ? "," : "", id);
            for (int k = 0; k < 14; k++)
                printf("%02x", party_characters[id - 1].items[k]);
        }
#ifdef EB_ENABLE_AUDIO
        printf(" bgm=%u", audio_state.current_music_track);
#endif
        printf(" ents=");
        bool first = true;
        for (int e = 0; e < MAX_ENTITIES; e++) {
            if (entities.script_table[e] == ENTITY_NONE)
                continue;
            printf("%s%d:%d@%d,%d/%d/%d", first ? "" : ",", e, entities.script_table[e], entities.abs_x[e],
                   entities.abs_y[e], entities.directions[e], entities.sprite_ids[e]);
            first = false;
        }
        printf(" wins=");
        first = true;
        for (int s = win.window_head; s >= 0 && s < MAX_WINDOWS; s = win.windows[s].next) {
            WindowInfo *w = &win.windows[s];
            if (!w->active)
                continue;
            printf("%s%u:%u,%u,%ux%u", first ? "" : ",", w->id, w->x, w->y, w->width, w->height);
            first = false;
        }
        printf(" focus=%d\n", win.current_focus_window == WINDOW_ID_NONE ? -1 : (int)win.current_focus_window);
    } else if (strcmp(cmd, "money") == 0) {
        if (nv >= 1)   /* bare `money` only reports */
            game_state.money_carried = (uint32_t)v1;
        printf("MONEY %u\n", (unsigned)game_state.money_carried);
    } else if (strcmp(cmd, "sfx") == 0) {
        if (nv < 1 || v1 < 1 || v1 > 127)
            script_error("usage: sfx N (1-127)%s", "");
        else
            play_sfx((uint16_t)v1);
    } else if (strcmp(cmd, "music") == 0) {
        if (nv >= 1 && (v1 < 0 || v1 > 191))
            script_error("usage: music [N] (0-191)%s", "");
        else if (nv >= 1)
            change_music((uint16_t)v1);
        printf("MUSIC %u\n", (unsigned)get_current_music());
    } else if (strcmp(cmd, "hp") == 0 || strcmp(cmd, "pp") == 0) {
        CharStruct *c = nv >= 2 ? party_char(v1) : NULL;
        if (c && cmd[0] == 'h')
            poke_hp(c, (uint16_t)v2);
        else if (c)
            poke_pp(c, (uint16_t)v2);
    } else if (strcmp(cmd, "enemy") == 0) {
        if (nv < 1 || v1 < 0 || v1 > 230) {
            script_error("usage: enemy ID (0-230)%s", "");
        } else {
            const EnemyData *e = &enemy_config_table[v1];
            printf("ENEMY %d level=%u hp=%u offense=%u defense=%u speed=%u exp=%u money=%u plus=%d\n", v1, e->level, e->hp,
                   e->offense & 0xFF, e->defense & 0xFF, e->speed, (unsigned)e->exp, e->money, new_game_plus());
        }
    } else if (strcmp(cmd, "ehp") == 0) {
        /* ENEMIES index (battler slot - FIRST_ENEMY_INDEX): set hp and hp_target */
        int slot = FIRST_ENEMY_INDEX + v1;
        if (nv < 2 || !mode_on_stack(GAME_MODE_BATTLE) || v1 < 0 || slot >= BATTLER_COUNT || v2 < 0) {
            script_error("usage: ehp ENEMY N (in a battle)%s", "");
        } else {
            Battler *b = &bt.battlers_table[slot];
            b->hp = b->hp_target = (uint16_t)v2;
            if (nv >= 3 && v3 > 0)
                b->hp_max = (uint16_t)v3;   /* `ehp ENEMY N MAX`: also the max (SET_HP clamps to it) */
            printf("EHP [%d] hp=%u\n", v1, (unsigned)b->hp);
        }
    } else if (strcmp(cmd, "egroup") == 0) {
        /* Every overworld enemy's battle group (ENTITY_NPC_IDS = group + 0x8000,
         * read by INITIATE_ENEMY_ENCOUNTER) becomes N, now and at every later
         * frame (enemies spawned later too), until `egroup off`: touching one
         * starts enemy group N's battle. Sprite and ENTITY_ENEMY_IDS stay. */
        if (arg && strncmp(arg, "off", 3) == 0) {
            egroup_override = -1;
            printf("EGROUP off\n");
        } else if (nv < 1 || v1 < 0 || v1 > 0x7FFF) {
            script_error("usage: egroup N|off%s", "");
        } else {
            egroup_override = v1;
            printf("EGROUP %d n=%d\n", v1, egroup_apply());
        }
    } else if (strcmp(cmd, "effect") == 0) {
        /* A battle animation or screen effect, as a battle text would start it. */
        if (nv != 1 || !bt.battle_mode_flag)
            script_error("usage, in a battle: effect N%s", "");
        else
            apply_psi_battle_effect((uint16_t)v1);
    } else if (strcmp(cmd, "heal") == 0) {
        for (int i = 0; i < TOTAL_PARTY_COUNT; i++) {
            CharStruct *c = &party_characters[i];
            poke_hp(c, c->max_hp);
            poke_pp(c, c->max_pp);
        }
    } else if (strcmp(cmd, "party") == 0) {
        /* The Cheats tab's Heal party and Set level; without either, just print */
        int member = 0, level = 0;
        if (strcmp(arg, "heal") == 0)
            printf("PARTY heal %s\n", cheats_heal_party() ? "ok" : "refused");
        else if (sscanf(line, "%*s level %d %d", &member, &level) == 2)
            printf("PARTY level %s\n", cheats_set_level(member, level) ? "ok" : "refused");
        for (int i = 0; i < 4; i++) {
            const CharStruct *c = &party_characters[i];
            printf("PARTY %d in=%d level %u exp %u hp %u/%u pp %u/%u stats %u %u %u %u %u %u %u afflictions", i + 1,
                   check_character_in_party((uint16_t)(i + 1)) != 0, c->level, (unsigned)c->exp, c->current_hp, c->max_hp,
                   c->current_pp, c->max_pp, c->base_offense, c->base_defense, c->base_speed, c->base_guts, c->base_vitality,
                   c->base_iq, c->base_luck);
            for (int g = 0; g < 7; g++)
                printf(" %u", c->afflictions[g]);
            printf("\n");
        }
    } else if (strcmp(cmd, "status") == 0) {
        /* GROUP 1-7 = afflictions[GROUP-1] (as the text CCs number them),
         * 8 = party_status. VALUE is the stored value (0 clears). */
        CharStruct *c = nv >= 3 ? party_char(v1) : NULL;
        if (nv < 3 || v2 < 1 || v2 > 8 || v3 < 0 || v3 > 255) {
            script_error("usage: status CHAR GROUP VALUE (GROUP 1-7 affliction, 8 party_status)%s", "");
        } else if (v2 == 8) {
            game_state.party_status = (uint8_t)v3;
            printf("STATUS party_status=%d\n", v3);
        } else if (c) {
            c->afflictions[v2 - 1] = (uint8_t)v3;
            Battler *b = party_battler(v1 - 1);
            if (b)
                b->afflictions[v2 - 1] = (uint8_t)v3;
            if (b && v2 - 1 == STATUS_GROUP_SHIELD)
                b->shield_hp = v3 ? 1 : 0;
            printf("STATUS char %d group %d = %d", v1, v2, v3);
            if (v3 < 8 && status_names[v2 - 1][v3])
                printf(" (%s)", status_names[v2 - 1][v3]);
            printf("\n");
        }
    } else if (strcmp(cmd, "record") == 0) {
        /* Pause / resume --record-video/--record-audio (no-op otherwise) */
        if (strcmp(arg, "on") == 0)
            record_set_paused(false);
        else if (strcmp(arg, "off") == 0)
            record_set_paused(true);
        else
            script_error("usage: record on|off%s", "");
    } else if (strcmp(cmd, "debug") == 0) {
        /* Set ow.debug_flag directly. Unlike `aux F5` (AUX_DEBUG_TOGGLE in
         * game_main.c), this doesn't also request the debug menu. */
        if (strcmp(arg, "on") == 0 || strcmp(arg, "1") == 0)
            ow.debug_flag = 1;
        else if (strcmp(arg, "off") == 0 || strcmp(arg, "0") == 0)
            ow.debug_flag = 0;
        else if (arg[0])
            script_error("usage: debug [on|off]%s", "");
        printf("DEBUG %s\n", ow.debug_flag ? "on" : "off");
    } else if (strcmp(cmd, "aux") == 0) {
        /* F8 is the dump key; F1 (its old key, now the settings menu) still works in scripts */
        if (strcmp(arg, "F8") == 0 || strcmp(arg, "F1") == 0) *aux |= AUX_DEBUG_DUMP;
        else if (strcmp(arg, "F5") == 0) *aux |= AUX_DEBUG_TOGGLE;
        else if (strcmp(arg, "F6") == 0) *aux |= AUX_SAVESTATE;
        else if (strcmp(arg, "F7") == 0) *aux |= AUX_LOAD_STATE;
        else if (strcmp(arg, "GOODS") == 0) *aux |= AUX_GOODS;
        else if (strcmp(arg, "PSI") == 0) *aux |= AUX_PSI;
        else if (strcmp(arg, "EQUIP") == 0) *aux |= AUX_EQUIP;
        else if (strcmp(arg, "TAB") == 0) *aux |= AUX_FAST_FORWARD;
        else script_error("unknown aux '%s'", arg);
    } else if (strcmp(cmd, "rumble") == 0) { /* how many so far, and the last */
        int strength, ms, n = rumble_count(&strength, &ms);
        printf("RUMBLE %s %d last %d%% %dms\n", arg, n, strength, ms);
    } else if (strcmp(cmd, "backdrop") == 0) {
        backdrop_command(arg);
    } else if (strcmp(cmd, "mouse") == 0) {
        int x = 0, y = 0;
        char how[16] = "";
        if (sscanf(line, "%*s %d %d %15s", &x, &y, how) < 2 ||
            (how[0] && strcmp(how, "click") != 0 && strcmp(how, "move") != 0))
            script_error("usage: mouse X Y [click|move], got '%s'", arg);
        else
            platform_input_mouse_inject(x, y, strcmp(how, "click") == 0);
    } else if (strcmp(cmd, "type") == 0) {
        /* Text typed on the next frame, as on the desktop keyboard (the naming
           keyboard). \\b in the string is a Backspace. */
        platform_input_text_inject(arg);
        printf("TYPE %s\n", arg);
    } else if (strcmp(cmd, "run") == 0) {
        /* Hold or release the Run action (the QOL run button option). */
        if (strcmp(arg, "on") == 0 || strcmp(arg, "1") == 0)
            platform_input_run_inject(true);
        else if (strcmp(arg, "off") == 0 || strcmp(arg, "0") == 0)
            platform_input_run_inject(false);
        else
            script_error("usage: run on|off%s", "");
        printf("RUN %s\n", arg);
    } else if (strcmp(cmd, "rewind") == 0) {
        if (strcmp(arg, "on") == 0 || strcmp(arg, "off") == 0)
            platform_input_rewind_inject(arg[1] == 'n');
        else if (arg[0])
            script_error("usage: rewind [on|off]%s", "");
        printf("REWIND %s steps=%u bytes=%u frame=%u music=%u\n", arg, (unsigned)rewind_steps_left(),
               (unsigned)rewind_bytes_used(), (unsigned)core.frame_counter, (unsigned)audio_music_stamp());
    } else if (strcmp(cmd, "stamina") == 0) {
        redux_stamina_print();
    } else if (strcmp(cmd, "vpad") == 0) {
        char what[32] = "", val[32] = "";
        sscanf(line, "%*s %31s %31s", what, val);
        bool ok;
        if (strcmp(what, "add") == 0)
            ok = input_vpad_add(val);
        else if (strcmp(what, "remove") == 0)
            ok = (input_vpad_remove(), true);
        else
            ok = val[0] && input_vpad_set(what, atoi(val));
        if (!ok)
            script_error("vpad failed: '%s'", arg);
        printf("VPAD %s %s\n", what, val);
    } else if (strcmp(cmd, "key") == 0) {
        SDL_Event e;
        SDL_zero(e); /* "= {0}" may clear only a union's first member */
        e.type = SDL_KEYDOWN;
        e.key.keysym.sym = SDL_GetKeyFromName(arg);
        e.key.keysym.scancode = SDL_GetScancodeFromKey(e.key.keysym.sym);
        e.key.windowID = SDL_GetWindowID(script_window()); /* the menu ignores keys for no window */
        e.key.state = SDL_PRESSED;
        SDL_PushEvent(&e);
        e.type = SDL_KEYUP;
        e.key.state = SDL_RELEASED;
        SDL_PushEvent(&e);
    } else if (strcmp(cmd, "typetext") == 0) {
        /* Text typed into a field of the F1 menu. It goes straight there: SDL2 on
         * top of SDL3 crashes on a text event that the program itself pushes. */
        SDL_Event e;
        SDL_zero(e);
        e.type = SDL_TEXTINPUT;
        e.text.windowID = SDL_GetWindowID(script_window());
        SDL_strlcpy(e.text.text, arg, sizeof(e.text.text));
        menu_handle_event(&e);
    } else if (strcmp(cmd, "focus") == 0) {
        SDL_Event e;
        SDL_zero(e);
        e.type = SDL_WINDOWEVENT;
        e.window.event = strcmp(arg, "off") == 0 ? SDL_WINDOWEVENT_FOCUS_LOST : SDL_WINDOWEVENT_FOCUS_GAINED;
        e.window.windowID = SDL_GetWindowID(script_window());
        SDL_PushEvent(&e);
#ifdef SV_ISOLATED_TEST
    } else if (strcmp(cmd, "crash") == 0) {
        fflush(stdout);
        crash_log_test(arg);
#endif
    } else if (strcmp(cmd, "winsize") == 0) {
        int w = 0, h = 0;
        SDL_Window *window = script_window();
        if (sscanf(line, "%*s %d %d", &w, &h) != 2 || !window)
            script_error("winsize needs W H and a window: '%s'", line);
        else
            SDL_SetWindowSize(window, w, h);
    } else if (strcmp(cmd, "winclick") == 0) {
        int x = 0, y = 0;
        if (sscanf(line, "%*s %d %d", &x, &y) != 2)
            script_error("winclick needs X Y: '%s'", line);
        SDL_Event e;
        SDL_zero(e);
        e.type = SDL_MOUSEMOTION;
        e.motion.windowID = SDL_GetWindowID(script_window());
        e.motion.x = x;
        e.motion.y = y;
        SDL_PushEvent(&e);
        for (int down = 1; down >= 0; down--) {
            SDL_zero(e);
            e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
            e.button.windowID = SDL_GetWindowID(script_window());
            e.button.button = SDL_BUTTON_LEFT;
            e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
            e.button.x = x;
            e.button.y = y;
            SDL_PushEvent(&e);
        }
    } else if (strcmp(cmd, "goods") == 0) {
        for (int c = 0; c < 4; c++) {
            printf("GOODS %d:", c + 1);
            for (int k = 0; k < ITEM_INVENTORY_SIZE; k++)
                printf(" %u", party_characters[c].items[k]);
            printf("\n");
        }
    } else if (strcmp(cmd, "pads") == 0) {
        static const char *const styles[PADSTYLE_COUNT] = {"xbox", "playstation", "nintendo"};
        printf("PADS last=%s style=%s live=0x%04x\n",
               input_last_device() == INPUT_DEVICE_PAD ? "pad" : "keyboard",
               styles[input_last_pad_style()], input_live_pad());
        for (int i = 0; input_pad_description(i); i++)
            printf("PAD %d %s\n", i, input_pad_description(i));
    } else if (strcmp(cmd, "bindpad") == 0) {
        char act[32] = "", btn[32] = "";
        sscanf(line, "%*s %31s %31s", act, btn);
        int padin = strcmp(btn, "lefttrigger") == 0    ? PADIN_LEFT_TRIGGER
                    : strcmp(btn, "righttrigger") == 0 ? PADIN_RIGHT_TRIGGER
                    : strcmp(btn, "none") == 0         ? PADIN_NONE
                                                       : SDL_GameControllerGetButtonFromString(btn);
        int a = 0;
        while (a < ACT_COUNT && strcmp(bindings_action((InputAction)a)->key, act) != 0)
            a++;
        if (a == ACT_COUNT || (padin == SDL_CONTROLLER_BUTTON_INVALID && strcmp(btn, "none") != 0))
            script_error("usage: bindpad ACTION BUTTON, got '%s'", arg);
        else
            bindings_set_pad((InputAction)a, padin);
        printf("BINDPAD %s %s\n", act, btn);
    } else if (strcmp(cmd, "autosave") == 0) {
        if (strcmp(arg, "load") == 0)
            menu_load_autosave();
        printf("AUTOSAVE %s made=%u\n", autosave_time() ? "there" : "none", autosave_count());
    } else if (strcmp(cmd, "setting") == 0) {
        char key[64] = "";
        int value = 0;
        int id = 0;
        if (sscanf(line, "%*s %63s %d", key, &value) == 2)
            while (id < SETTING_COUNT && strcmp(settings_info((SettingId)id)->key, key) != 0)
                id++;
        if (!key[0] || id == SETTING_COUNT)
            script_error("usage: setting KEY VALUE, got '%s'", arg);
        else
            settings_set((SettingId)id, value);
        printf("SETTING %s %d\n", key, value);
    } else if (strcmp(cmd, "warps") == 0) {
        PsiDestination route;
        for (int i = 1; psi_menu_destination(i, &route); i++)
            printf("WARP %d %s (%u,%u)\n", i, route.name, route.x * 8u, route.y * 8u);
    } else if (strcmp(cmd, "viewport") == 0) {
        /* As the settings menu's aspect ratio: takes effect at the next map load */
        int w = 0, h = 0;
        if (record_video_active() || platform_video_capture_active()) {
            script_error("viewport is fixed while capturing video, got '%s'", arg);
            return false;
        }
        if (sscanf(arg, "%dx%d", &w, &h) != 2 || !viewport_request(w, h))
            script_error("usage: viewport WxH (a size the build allows), got '%s'", arg);
        printf("VIEWPORT request %dx%d\n", w, h);
    } else if (strcmp(cmd, "teleport") == 0 || strcmp(cmd, "warp") == 0) {
        if (cmd[0] == 'w') {
            /* PSI Teleport destination by index or (case-insensitive) name prefix */
            PsiDestination route;
            bool found = false;
            for (int i = 1; arg[0] && psi_menu_destination(i, &route); i++) {
                if ((isdigit((unsigned char)arg[0]) && atoi(arg) == i) ||
                    strncasecmp(route.name, arg, strlen(arg)) == 0) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                script_error("unknown warp '%s' (see 'warps')", arg);
                return true;
            }
            teleport_x = route.x * 8;
            teleport_y = route.y * 8;
            teleport_dir = 4;
        } else {
            if (nv < 2) {
                script_error("usage: teleport X Y [DIR]%s", "");
                return true;
            }
            teleport_x = (uint16_t)v1;
            teleport_y = (uint16_t)v2;
            teleport_dir = nv >= 3 ? (uint16_t)(v3 & 7) : 4;
        }
        if (!player_idle()) {
            printf("ERR %s needs the player idle on the overworld (not idle: %s)\n", cmd, not_idle_reason());
            fflush(stdout);
            return true;
        }
        teleport_pending = true;
        return false;
    } else if (strcmp(cmd, "snap") == 0 || strcmp(cmd, "restore") == 0) {
        if (!arg[0] || strchr(arg, '/')) {
            script_error("usage: snap|restore NAME%s", "");
            return true;
        }
        char prefix[1024];
        if (strchr(arg, '\\') || strchr(arg, ':') ||
            snprintf(prefix, sizeof(prefix), "%s/%s", profile.snapshots, arg) >= (int)sizeof(prefix)) {
            script_error("invalid snapshot name: %s", arg);
            return true;
        }
        make_dir(profile.snapshots);
        snprintf(capture_name, sizeof(capture_name), "%s", arg);
        capture_is_load = cmd[0] == 'r';
        platform_savestate_set_path(prefix);
        if (capture_is_load)
            host_request_load();
        else
            host_request_capture();
        capture_waiting = true;
        return false;
    } else if (strcmp(cmd, "end") == 0 || strcmp(cmd, "quit") == 0) {
        fclose(script_file);
        script_file = NULL;
        platform_request_quit();
        return false;
    } else {
        script_error("unknown command '%s'", cmd);
    }
    fflush(stdout);
    return true;
}

/* One frame of a 'press': 2 frames down, 4 up per tap. */
static uint16_t press_step(void) {
    uint16_t pad = press_phase < 2 ? press_pad : 0;
    if (++press_phase == 6) {
        press_phase = 0;
        press_left--;
    }
    return pad;
}

static uint16_t script_next(uint16_t *aux);

/* Advance the script by one frame. Returns the pad state for this frame and
 * ORs any one-frame aux pulses into *aux. */
uint16_t input_script_next(uint16_t *aux) {
    uint16_t pad = script_next(aux);
    if (pad_log && script_file) {
        fprintf(pad_log, "%04x\n", pad);
        fflush(pad_log);
    }
    return pad;
}

static uint16_t script_next(uint16_t *aux) {
    char line[256];
    uint16_t pad = 0;
    egroup_apply();
    frame_was_rendered = video_frames_rendered != last_poll_render_count;
    last_poll_render_count = video_frames_rendered;

    if (in_root_action || teleport_pending)
        return 0;
    if (capture_waiting) {
        HostCaptureStatus st = host_capture_status();
        if (st == HOST_CAPTURE_PENDING)
            return 0;
        capture_waiting = false;
        platform_savestate_set_path(NULL);
        printf("%s %s %s\n", capture_is_load ? "RESTORE" : "SNAP", capture_name,
               st == HOST_CAPTURE_COMMITTED ? "ok" : "FAILED");
        fflush(stdout);
        if (capture_is_load) {
            /* The loaded game has other windows; forget the captured text */
            said_len = 0;
            said_slot = -1;
            memset(tt_lines, 0, sizeof(tt_lines));
            memset(tt_pos, 0, sizeof(tt_pos));
        }
    }
    if (until_active && until_step(&pad))
        return pad;
    if (press_left > 0)
        return press_step();
    while (hold_frames == 0) {
        if (!script_file || !fgets(line, sizeof(line), script_file)) {
            if (script_file) {
                fclose(script_file);
                script_file = NULL;
            }
            platform_request_quit();
            return 0;
        }
        script_line_no++;
        if (strncmp(line, "mark ", 5) == 0) {
            /* Chapter mark: n = frames recorded so far (the next frame's
             * index in the recording), frame = core.frame_counter */
            said_flush();
            printf("MARK n=%u frame=%u %s", (unsigned)record_frames(), (unsigned)core.frame_counter,
                   line + 5);
            if (!strchr(line + 5, '\n'))
                printf("\n");
            fflush(stdout);
            continue;
        }
        if (strncmp(line, "note ", 5) == 0) {
            /* Echo a driver note verbatim ('#' included) into the output log */
            said_flush();
            printf("> %s", line + 5);
            if (!strchr(line + 5, '\n'))
                printf("\n");
            fflush(stdout);
            continue;
        }
        char *hash = strchr(line, '#');
        if (hash)
            *hash = '\0';
        char cmd[64] = "", arg[128] = "";
        if (sscanf(line, "%63s %127s", cmd, arg) < 1)
            continue;

        if (isdigit((unsigned char)cmd[0])) {
            hold_frames = atoi(cmd);
            hold_pad = parse_buttons(arg[0] ? arg : "-");
        } else if (strcmp(cmd, "wait") == 0) {
            hold_frames = atoi(arg);
            hold_pad = 0;
        } else if (strcmp(cmd, "press") == 0) {
            int count = 1;
            sscanf(line, "%*s %*s %d", &count);
            press_pad = parse_buttons(arg);
            press_left = count > 0 ? count : 1;
            press_phase = 0;
            return press_step();
        } else if (strcmp(cmd, "until") == 0) {
            if (start_until(line) && until_step(&pad))
                return pad;
        } else if (!run_command(cmd, arg, line, aux)) {
            return 0;
        }
    }
    hold_frames--;
    return hold_pad;
}

/* Called by the main loop at the root boundary, after host_root_boundary():
 * perform a pending teleport while no mode step is mid-execution. */
void input_script_root_boundary(void) {
    if (!teleport_pending)
        return;
    teleport_pending = false;
    if (!player_idle()) {
        printf("ERR teleport needs the player idle on the overworld (not idle: %s)\n",
               not_idle_reason());
        fflush(stdout);
        return;
    }
    in_root_action = true;
    /* As the PSI Teleport arrival (overworld_teleport.c): force a full map
     * reload, then map + party + music, and spawn the NPCs. */
    ml.current_map_music_track = (uint16_t)-1;
    ow.loaded_map_palette = -1;
    ow.loaded_map_tile_combo = -1;
    initialize_map(teleport_x, teleport_y, teleport_dir);
    ow.player_has_moved_since_map_load = 0;
    flush_entity_creation_queue();
    /* The party reload leaves its entities disabled; the incoming screen
     * transition re-enables them (door.c), so do the same. */
    enable_all_entities();
    /* load_map_at_position's CLEAR_ALL_ENEMIES removed every non-party entity,
     * including the Buzz Buzz follower and the pending timed-delivery entities.
     * Respawn them as the PSI Teleport arrival does (door.c TT_FINALIZE). */
    ow.stairs_direction = (uint16_t)-1;
    spawn_buzz_buzz();
    in_root_action = false;
    printf("TELEPORT (%u,%u) dir=%s\n", teleport_x, teleport_y, dir_names[teleport_dir & 7]);
    fflush(stdout);
}
