#pragma once

#include <stdbool.h>
#include <stdint.h>

// enum for each sound
typedef enum {
    SOUND_COUNT_3,
    SOUND_COUNT_2,
    SOUND_COUNT_1,
    SOUND_COUNT_GO,
    SOUND_WIN,
    SOUND_TEAMBLUE,
    SOUND_TEAMRED,
    SOUND_DRAW,
    SOUND_READY,
    SOUND_HIT_TARGET,
    SOUND_TIME,
    SOUND_CLOCK_TICK,
} sound_t;

// prepare the sounds
void audio_init();

// start playing a sound, asynchronously
// audio plays with DMA no CPU so it doesn't disturb other interrupts
void audio_play(sound_t sound);

// play several sounds back to back with no gap (one DMA transfer), e.g. "red team" + "wins"
void audio_play_sequence(const sound_t *sounds, uint8_t count);

// stop audio
void audio_stop();

// returns true if audio is still playing
bool audio_is_playing();
