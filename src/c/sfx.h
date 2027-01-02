#pragma once
#include <stdbool.h>
#include <stdint.h>

// Mechanical sound effects for the spinning digit rings, following the Logograph design:
// two 8-bit PCM clips (a pure escapement tick-tock loop and a locking click) played one at a
// time through the PebbleOS 4.9+ Speaker API. The rolling noise bed was removed so only the
// clean tick-tock is heard. Everything is compiled out on watches without a speaker.

// Loads the PCM resources into memory. Call once at startup.
void sfx_init(void);

// Stops playback and releases the clips.
void sfx_deinit(void);
void sfx_stop(void);

// Plays the escapement tick-tock for as long as the rings are turning (spin_ms).
// volume is 0..100; 0 or a muted watch is silent.
void sfx_play_spin(uint16_t spin_ms, uint8_t volume);

// One crisp detent click when the last ring locks into place.
void sfx_play_lock(uint8_t volume);
