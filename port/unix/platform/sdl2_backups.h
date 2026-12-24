#ifndef SDL2_BACKUPS_H
#define SDL2_BACKUPS_H

/* Dated copies of the in-game save (port/unix/platform/sdl2_backups.c).
 *
 * Before the save file changes, the old one goes into "backups" beside it as
 * NAME-YYYY-MM-DD-HHMMSS.srm, with the date it was saved. The newest five stay,
 * and the last one of each of the ten latest days. */

#include <stdbool.h>
#include <stddef.h>

enum { BACKUPS_MAX = 64 };

typedef struct {
    char file[64];   /* name inside the backups folder */
    char when[24];   /* "2026-12-23 14:27" */
    char label[48];  /* the files in it: "Ness Lv 12, Ness Lv 30" */
} SaveBackup;

/* Custom save paths and headless runs have no dated copies. */
bool backups_enabled(void);
/* Keep a copy of the save as it is now. True if there is nothing to keep or a
 * copy exists. */
bool backups_keep_current(void);
/* Newest first. Returns how many there are, up to max. */
int backups_list(SaveBackup *out, int max);
/* Keep the current save, then put this one in its place. Nothing can save
 * after that, so the game has to restart. */
bool backups_restore(const char *file);
/* Moving a save to another device: the save file as it is, with all three files
 * in it. The name says the game and the day. */
void save_export_name(char *out, size_t size);
bool save_export(const char *path);
/* Whether a file is a save the game will load, the files in it, and whether
 * Redux saved it */
bool save_import_check(const char *path, char *label, size_t size, bool *redux);
/* Like backups_restore */
bool save_import(const char *path);

/* The platform's own window to pick a file with (UTF-8 paths). It answers, now
 * or later but on the game's thread, with menu_save_exported() or
 * menu_save_picked() in sdl2_menu.h, or not at all if the player closed it. */
void save_pick_export(const char *suggested_name);
void save_pick_import(void);

/* The folder with the save and its backups */
void backups_open_folder(void);
/* Show a folder in the desktop's file manager, or a file in its own program.
 * Takes a full path. */
void open_folder(const char *folder);

/* Windows releases up to 0.6.1 kept the EarthBound save beside the game. Copy
 * it to profile.save if there is none yet: from the working directory, the
 * game's own folder, or another copy of the game next to that folder. The old
 * files stay where they are. */
void backups_carry_over(const char *game_dir);

/* sdl2_save.c */
bool save_replace_file(const char *path, const void *data, size_t size);
bool save_uses_profile(void);
void save_lock(void);

#endif
