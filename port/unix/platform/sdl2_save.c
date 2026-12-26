/*
 * Unix/SDL2 save data implementation — file-backed persistent storage.
 *
 * Save data is stored in a single file (default "earthbound.srm").
 * The file path can be overridden via --save on the command line.
 *
 * Writes are crash-safe: platform_save_write() reads the current file,
 * applies the requested change to an in-memory copy, writes the full
 * result to a temp file next to it, flushes it to stable storage, and
 * only then renames it over the live file. A crash or power loss at any
 * point leaves either the old file or the new one intact, never a
 * half-written one -- the same approach sdl2_savestate.c already uses
 * for its ping-pong slots.
 */
#include "platform/platform.h"
#include "sdl2_backups.h"
#include "sdl2_profile.h"
#include <SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>        /* _commit, _fileno */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>   /* MoveFileExW */
#else
#include <unistd.h>    /* fsync, fileno, close */
#include <fcntl.h>     /* open, O_RDONLY */
#endif

static const char *save_file_path = "earthbound.srm";

void platform_save_set_path(const char *path) {
    save_file_path = path;
}

bool platform_save_init(void) {
    /* Nothing to initialize for file-backed saves */
    return true;
}

static bool locked; /* nothing more is written in this run */

void save_lock(void) {
    locked = true;
}

/* Another program can hold the file for a moment: a virus scanner or a cloud
 * drive, mostly on Windows. A save that is there but can't be read must not
 * pass for a missing one, because the game writes a new, empty save then. So
 * wait for it, and if that does not help leave the file alone in this run. */
static FILE *open_save(void) {
    for (int tries = 0; ; tries++) {
        FILE *f = fopen(save_file_path, "rb");
        if (f || errno == ENOENT || locked)
            return f;
        if (tries == 40)
            break;
        SDL_Delay(50);
    }
    locked = true;
    fprintf(stderr, "Could not read %s: %s\n", save_file_path, strerror(errno));
    if (!platform_headless)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SaturnValley",
                                 "Your save file is there, but it could not be read. Another program may be using it.\n\n"
                                 "Your save has not changed. Close the game and start it again. "
                                 "Until then, nothing you save is kept.", NULL);
    return NULL;
}

size_t platform_save_read(void *dst, size_t offset, size_t size) {
    FILE *f = open_save();
    if (!f) return 0;

    if (fseek(f, (long)offset, SEEK_SET) != 0) {
        fclose(f);
        return 0;
    }

    size_t read = fread(dst, 1, size, f);
    fclose(f);
    return read;
}

#ifndef _WIN32
/* Best-effort: fsync the directory holding `path` so the rename
 * itself is durable, not just the file contents. A failure here doesn't
 * undo the write -- the rename already landed on disk by this point,
 * this only protects the directory entry against a second, immediately
 * following crash. */
static void fsync_containing_dir(const char *path) {
    char dir[1024];
    strncpy(dir, path, sizeof(dir) - 1);
    dir[sizeof(dir) - 1] = '\0';

    char *slash = strrchr(dir, '/');
    const char *dir_path = ".";
    if (slash) {
        *slash = '\0';
        if (dir[0] != '\0') dir_path = dir;
    }

    int fd = open(dir_path, O_RDONLY);
    if (fd >= 0) {
        fsync(fd);
        close(fd);
    }
}
#endif

/* Write a whole file through "<path>.tmp" beside it. The rename is in one
 * directory, so it is atomic. */
bool save_replace_file(const char *path, const void *data, size_t size) {
    char tmp_path[1200];
    int n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
    if (n < 0 || (size_t)n >= sizeof(tmp_path))
        return false;

    FILE *wf = fopen(tmp_path, "wb");
    if (!wf)
        return false;
    size_t written = fwrite(data, 1, size, wf);

    bool ok = (written == size) && (fflush(wf) == 0);
#ifdef _WIN32
    if (ok && _commit(_fileno(wf)) != 0) /* durability: the new file must hit stable storage */
        ok = false;
#else
    if (ok && fsync(fileno(wf)) != 0) /* durability: the new file must hit stable storage */
        ok = false;
#endif
    if (fclose(wf) != 0)
        ok = false;
    if (!ok) {
        remove(tmp_path);
        return false;
    }

#ifdef _WIN32
    /* The C runtime's rename() will not replace an existing file on
     * Windows. MoveFileExW replaces it in one step, so there is no moment
     * with neither the old save nor the new one on disk. */
    wchar_t wtmp[1024], wdst[1024];
    bool moved = false;
    if (MultiByteToWideChar(CP_UTF8, 0, tmp_path, -1, wtmp, 1024) > 0 &&
        MultiByteToWideChar(CP_UTF8, 0, path, -1, wdst, 1024) > 0) {
        /* A virus scanner can hold either file for a moment */
        for (int tries = 0; !moved && tries < 20; tries++) {
            if (tries)
                SDL_Delay(50);
            moved = MoveFileExW(wtmp, wdst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        }
    }
    if (!moved) {
        remove(tmp_path);
        return false;
    }
#else
    if (rename(tmp_path, path) != 0) {
        remove(tmp_path);
        return false;
    }
#endif

#ifndef _WIN32
    fsync_containing_dir(path);
#endif
    return true;
}

/* The player's own save gets dated copies (sdl2_backups.h). With a custom path
 * or a headless run, the file as it was when the game started is kept in
 * "<save>.bak" before the first save. */
static bool backed_up;

static void backup_once(void) {
    if (backed_up)
        return;
    backed_up = true;
    FILE *in = fopen(save_file_path, "rb");
    if (!in)
        return;
    char bak[1024];
    int n = snprintf(bak, sizeof(bak), "%s.bak", save_file_path);
    FILE *out = n > 0 && (size_t)n < sizeof(bak) ? fopen(bak, "wb") : NULL;
    if (out) {
        unsigned char chunk[4096];
        size_t got;
        bool ok = true;
        while ((got = fread(chunk, 1, sizeof(chunk), in)) > 0)
            ok &= fwrite(chunk, 1, got, out) == got;
        if (fclose(out) != 0 || !ok)
            remove(bak);
    }
    fclose(in);
}

static void backup_before_write(void) {
    /* One save writes several blocks. Copy the file before the first of them,
     * not halfway through. */
    static Uint32 last_write;
    static bool written;
    Uint32 now = SDL_GetTicks();
    bool same_save = written && now - last_write < 1000;
    last_write = now;
    written = true;
    if (!backups_enabled())
        backup_once();
    else if (!same_save && !backups_keep_current())
        fprintf(stderr, "Could not back up %s\n", save_file_path);
}

bool save_uses_profile(void) {
    return strcmp(save_file_path, profile.save) == 0;
}

bool platform_save_write(const void *src, size_t offset, size_t size) {
    if (locked)
        return false;
    backup_before_write();
    /* Read whatever's on disk now so a write that only touches one
     * SaveBlock copy (or the 2-byte version word) doesn't lose the rest
     * of the file -- callers always write a sub-range, never the whole
     * image in one call. */
    size_t existing = 0;
    FILE *rf = open_save();
    if (locked)
        return false;
    if (rf) {
        long len = fseek(rf, 0, SEEK_END) == 0 ? ftell(rf) : -1;
        if (len < 0 || fseek(rf, 0, SEEK_SET) != 0) {
            fclose(rf);
            return false;
        }
        existing = (size_t)len;
    }

    size_t buf_size = existing > offset + size ? existing : offset + size;
    unsigned char *buf = calloc(1, buf_size);
    if (!buf) {
        if (rf) fclose(rf);
        return false;
    }
    if (rf) {
        size_t got = fread(buf, 1, existing, rf);
        fclose(rf);
        if (got != existing) {
            free(buf);
            return false;
        }
    }
    memcpy(buf + offset, src, size);
    bool ok = save_replace_file(save_file_path, buf, buf_size);
    free(buf);
    return ok;
}
