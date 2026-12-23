#ifndef SDL2_AUDIO_H
#define SDL2_AUDIO_H

#include <stdbool.h>

/* Stop/restart the audio device (the settings menu pauses the game). */
void platform_audio_selector_mix(bool enabled);
void platform_audio_reset_after_selector(void);
void platform_audio_set_paused(bool paused);
void platform_audio_buffer_changed(void);

/* Feed every SDL event: tracks whether the game window has keyboard focus
 * (for the Mute in background setting). */
union SDL_Event;
void platform_audio_note_event(const union SDL_Event *event);

#endif
