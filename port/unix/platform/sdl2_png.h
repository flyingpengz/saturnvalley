#ifndef SDL2_PNG_H
#define SDL2_PNG_H

#include <stdbool.h>
#include <stdint.h>

/* Write w x h pixels (0xRRGGBB, the top byte is ignored) to a PNG file. */
bool png_write(const char *path, const uint32_t *pixels, int w, int h);

/* The pixels (0xAARRGGBB) of a PNG up to max_size on each side, for the caller
 * to free, or NULL. Reads RGB, RGBA and palettes, not interlaced ones. The
 * first color of a palette is clear, as in the game's own pictures. */
uint32_t *png_read(const char *path, int max_size, int *w, int *h);

#endif
