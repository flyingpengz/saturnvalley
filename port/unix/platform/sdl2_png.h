#ifndef SDL2_PNG_H
#define SDL2_PNG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Write w x h pixels (0xRRGGBB, the top byte is ignored) to a PNG file. */
bool png_write(const char *path, const uint32_t *pixels, int w, int h);

/* The pixels (0xAARRGGBB) of a PNG up to max_size on each side, for the caller
 * to free, or NULL. Reads RGB, RGBA and palettes, not interlaced ones. The
 * first color of a palette is clear, as in the game's own pictures. */
uint32_t *png_read(const char *path, int max_size, int *w, int *h);
/* The same for a file that is in memory already */
uint32_t *png_decode(const uint8_t *file, size_t size, int max_size, int *w, int *h);

/* Unpack deflated data. True if it fills all of the room. */
bool inflate_all(const uint8_t *in, size_t size, uint8_t *out, size_t room);

#endif
