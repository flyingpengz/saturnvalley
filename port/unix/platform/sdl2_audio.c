#include "platform/platform.h"
#include "game_main.h"
#include "game/audio.h"
#include "sdl2_settings.h"
#include "sdl2_audio.h"

#ifdef EB_ENABLE_AUDIO

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#define AUDIO_SAMPLE_RATE 32040  /* SAMPLES_PER_FRAME * 60; audio.c AUDIO_FRAME_SAMPLES */
#define AUDIO_BUFFER_SAMPLES 1024
#define SAMPLES_PER_FRAME 534  /* one frame of DSP samples (audio.c) */

static SDL_AudioDeviceID audio_device;
static SDL_mutex *audio_mutex;
static SDL_atomic_t selector_mix;
static SDL_atomic_t in_background;
static bool audio_paused;

void platform_audio_note_event(const SDL_Event *event) {
    if (event->type != SDL_WINDOWEVENT)
        return;
    if (event->window.event == SDL_WINDOWEVENT_FOCUS_LOST)
        SDL_AtomicSet(&in_background, 1);
    else if (event->window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
        SDL_AtomicSet(&in_background, 0);
}

void platform_audio_selector_mix(bool enabled) {
    SDL_AtomicSet(&selector_mix, enabled);
}

/* Overflow buffer for fractional frames between SDL callbacks.
   audio_generate_samples always produces exactly SAMPLES_PER_FRAME samples
   to keep the SPC700/DSP running at the correct rate. When SDL requests
   a non-multiple of SAMPLES_PER_FRAME, leftover samples are buffered here. */
static int16_t overflow_buf[SAMPLES_PER_FRAME * 2];  /* stereo */
static int overflow_count = 0;

static void audio_callback(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
    if (host_rewinding() || (game_is_fast_forward() && !settings_get(SETTING_FAST_FORWARD_MUSIC))) {
        memset(stream, 0, len);
        return;
    }
    int16_t *out = (int16_t *)stream;
    int total_samples = len / (int)(2 * sizeof(int16_t));  /* stereo */
    int filled = 0;

    /* Drain overflow from previous callback */
    if (overflow_count > 0) {
        int to_copy = overflow_count;
        if (to_copy > total_samples) to_copy = total_samples;
        memcpy(out, overflow_buf, to_copy * 2 * sizeof(int16_t));
        filled += to_copy;
        if (to_copy < overflow_count) {
            memmove(overflow_buf, &overflow_buf[to_copy * 2],
                    (overflow_count - to_copy) * 2 * sizeof(int16_t));
        }
        overflow_count -= to_copy;
    }

    /* Generate full frames until we have enough */
    while (filled < total_samples) {
        int16_t frame_buf[SAMPLES_PER_FRAME * 2];
        SDL_LockMutex(audio_mutex);
        audio_generate_samples(frame_buf, SAMPLES_PER_FRAME);
        SDL_UnlockMutex(audio_mutex);

        int remaining = total_samples - filled;
        if (remaining >= SAMPLES_PER_FRAME) {
            memcpy(&out[filled * 2], frame_buf,
                   SAMPLES_PER_FRAME * 2 * sizeof(int16_t));
            filled += SAMPLES_PER_FRAME;
        } else {
            /* Partial frame: copy what fits, save rest as overflow */
            memcpy(&out[filled * 2], frame_buf,
                   remaining * 2 * sizeof(int16_t));
            overflow_count = SAMPLES_PER_FRAME - remaining;
            memcpy(overflow_buf, &frame_buf[remaining * 2],
                   overflow_count * 2 * sizeof(int16_t));
            filled += remaining;
        }
    }

    /* Master volume (setting). The SNES mixes quietly next to PC games, so
     * 100% is the console level doubled (+6 dB), with a soft knee near full
     * scale so loud moments round off instead of clipping. */
    int volume = settings_get(SETTING_MASTER_VOLUME);
    // The SPC delivers music and SFX together. Keep the selector theme
    // in the background and restore normal gain before the intro.
    int32_t gain = volume * 2 * 65536 / 100;
    if (SDL_AtomicGet(&selector_mix))
        gain = gain * 28 / 100;
    if (SDL_AtomicGet(&in_background) && settings_get(SETTING_MUTE_IN_BACKGROUND))
        gain = 0;
    if (gain != 65536) {
        const int32_t knee = 24000, room = 32767 - knee;
        for (int i = 0; i < total_samples * 2; i++) {
            int32_t v = (int32_t)(((int64_t)out[i] * gain) >> 16);
            int32_t mag = v < 0 ? -v : v;
            if (mag > knee) {
                int32_t over = mag - knee;
                mag = knee + (int32_t)((int64_t)over * room / (over + room));
            }
            out[i] = (int16_t)(v < 0 ? -mag : mag);
        }
    }
}

static bool open_device(void) {
    SDL_AudioSpec want;
    SDL_memset(&want, 0, sizeof(want));
    want.freq = AUDIO_SAMPLE_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = AUDIO_BUFFER_SAMPLES;
#ifdef SV_ANDROID_MENU
    if (settings_get(SETTING_AUDIO_BUFFER))
        want.samples *= 4;
#endif
    want.callback = audio_callback;

    audio_device = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (audio_device == 0) {
        fprintf(stderr, "audio: failed to open audio device: %s\n", SDL_GetError());
        return false;
    }

    SDL_PauseAudioDevice(audio_device, audio_paused);  /* start playback */
    return true;
}

bool platform_audio_init(void) {
    audio_mutex = SDL_CreateMutex();
    if (!audio_mutex) {
        fprintf(stderr, "audio: failed to create mutex\n");
        return false;
    }

    audio_init();
    return open_device();
}

/* The buffer size is fixed while a device is open, so open it again. */
void platform_audio_buffer_changed(void) {
    if (!audio_device)
        return;
    SDL_CloseAudioDevice(audio_device);
    audio_device = 0;
    open_device();
}

/* Discard pending selector commands and fractional samples before the intro. */
void platform_audio_reset_after_selector(void) {
    SDL_LockAudioDevice(audio_device);
    overflow_count = 0;
    platform_audio_selector_mix(false);
    audio_shutdown();
    audio_init();
    SDL_UnlockAudioDevice(audio_device);
}

void platform_audio_shutdown(void) {
    if (audio_device) {
        SDL_PauseAudioDevice(audio_device, 1);
        SDL_CloseAudioDevice(audio_device);
        audio_device = 0;
    }
    audio_shutdown();
    if (audio_mutex) {
        SDL_DestroyMutex(audio_mutex);
        audio_mutex = NULL;
    }
}

void platform_audio_set_paused(bool paused) {
    audio_paused = paused;
    if (audio_device)
        SDL_PauseAudioDevice(audio_device, paused ? 1 : 0);
}

void platform_audio_lock(void) {
    if (audio_mutex) SDL_LockMutex(audio_mutex);
}

void platform_audio_unlock(void) {
    if (audio_mutex) SDL_UnlockMutex(audio_mutex);
}

#else /* !EB_ENABLE_AUDIO */

bool platform_audio_init(void) { return true; }
void platform_audio_shutdown(void) {}
void platform_audio_reset_after_selector(void) {}
void platform_audio_selector_mix(bool enabled) { (void)enabled; }
void platform_audio_lock(void) {}
void platform_audio_unlock(void) {}
void platform_audio_set_paused(bool paused) { (void)paused; }
void platform_audio_note_event(const union SDL_Event *event) { (void)event; }
void platform_audio_buffer_changed(void) {}

#endif /* EB_ENABLE_AUDIO */
