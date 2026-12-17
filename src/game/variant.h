#ifndef GAME_VARIANT_H
#define GAME_VARIANT_H

/* The native ruleset is independent of the optional EarthBound presets. */
typedef enum { GAME_EARTHBOUND, GAME_REDUX } GameVariant;
#ifdef __cplusplus
extern "C" {
#endif
extern GameVariant game_variant;
#ifdef __cplusplus
}
#endif

#endif
