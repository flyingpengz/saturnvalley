#ifndef SDL2_ACHIEVEMENTS_MEMORY_H
#define SDL2_ACHIEVEMENTS_MEMORY_H

#include <stdbool.h>
#include <stdint.h>

/* One byte of the SNES work RAM, counted from $7E0000. False: the port has no
 * such value. */
bool achievements_memory_byte(uint32_t address, uint8_t *out);
/* How many of `size` bytes could be read, from the first */
uint32_t achievements_memory_read(uint32_t address, uint8_t *buffer, uint32_t size);

#endif
