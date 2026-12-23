#ifndef SDL2_PNG_H
#define SDL2_PNG_H

#include <stdbool.h>
#include <stdint.h>

/* Write w x h pixels (0xRRGGBB, the top byte is ignored) to a PNG file. */
bool png_write(const char *path, const uint32_t *pixels, int w, int h);

#endif
