#ifndef SDL2_AUDIO_H
#define SDL2_AUDIO_H

#include <stdbool.h>

/* Stop/restart the audio device (the settings menu pauses the game). */
void platform_audio_selector_mix(bool enabled);
void platform_audio_reset_after_selector(void);
void platform_audio_set_paused(bool paused);

#endif
