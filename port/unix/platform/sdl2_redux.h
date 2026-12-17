#ifndef SDL2_REDUX_H
#define SDL2_REDUX_H

#include <stdbool.h>

/* Validate staged tables and native dispatch coverage. Does not authorize boot. */
bool redux_check_tables(const char *path, bool verbose);

#endif
