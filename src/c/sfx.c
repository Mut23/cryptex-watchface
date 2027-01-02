#include "sfx.h"
#include <pebble.h>
#include <stdlib.h>

// The Speaker API only exists on PebbleOS 4.9+ watches that actually have a speaker
// (emery / flint in SDK 4.44). PBL_SPEAKER is defined by the platform's build flags.
//
// The sound is deliberately just a clean mechanical tick-tock. An earlier version also looped a
// band-passed white-noise "belt rolling" bed under the escapement; that bed never fell silent
// and was heard as constant background hiss, so it was removed. Only one track plays at a time.
#if defined(PBL_SPEAKER) && defined(SPEAKER_MAX_TRACKS)

typedef struct {
  uint8_t *data;
  uint32_t size;
} PcmClip;

static PcmClip s_gear_clip;    // 16 kHz loop: pure escapement tick-tock (4 beats / 500 ms)
static PcmClip s_flip_clip;    // 16 kHz one-shot: metal detent click

static SpeakerSample s_gear_sample, s_flip_sample;
static SpeakerNote s_gear_notes[3], s_flip_notes[1];
static SpeakerTrack s_tracks[1];

static bool load_clip(uint32_t res_id, PcmClip *clip) {
  if (clip->data && clip->size > 0) return true;
  ResHandle rh = resource_get_handle(res_id);
  size_t sz = resource_size(rh);
  if (sz == 0) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Audio resource %lu is empty", (unsigned long)res_id);
    return false;
  }
  clip->data = malloc(sz);
  if (!clip->data) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Failed to alloc %zu bytes for audio", sz);
    return false;
  }
  resource_load(rh, clip->data, sz);
  clip->size = (uint32_t)sz;
  return true;
}

static void free_clip(PcmClip *clip) {
  free(clip->data);
  clip->data = NULL;
  clip->size = 0;
}

// A three-part envelope (ease in / steady / ease out) so a looping clip starts and
// stops with the animation rather than cutting off abruptly.
static uint32_t loop_envelope(SpeakerNote notes[3], uint16_t dur_ms,
                              uint8_t vel_start, uint8_t vel_mid, uint8_t vel_end,
                              uint8_t end_midi_note) {
  if (dur_ms > 10000) dur_ms = 10000;
  if (dur_ms < 120) {
    notes[0] = (SpeakerNote){
      .midi_note = 60, .waveform = SpeakerWaveformSine,
      .duration_ms = dur_ms, .velocity = vel_mid, .reserved = 0,
    };
    return 1;
  }
  uint16_t d_start = (uint16_t)((dur_ms * 20U) / 100U);
  uint16_t d_mid = (uint16_t)((dur_ms * 60U) / 100U);
  uint16_t d_end = (uint16_t)(dur_ms - d_start - d_mid);
  notes[0] = (SpeakerNote){
    .midi_note = 60, .waveform = SpeakerWaveformSine,
    .duration_ms = d_start, .velocity = vel_start, .reserved = 0,
  };
  notes[1] = (SpeakerNote){
    .midi_note = 60, .waveform = SpeakerWaveformSine,
    .duration_ms = d_mid, .velocity = vel_mid, .reserved = 0,
  };
  notes[2] = (SpeakerNote){
    .midi_note = end_midi_note, .waveform = SpeakerWaveformSine,
    .duration_ms = d_end, .velocity = vel_end, .reserved = 0,
  };
  return 3;
}

void sfx_init(void) {
  load_clip(RESOURCE_ID_SFX_GEAR, &s_gear_clip);
  load_clip(RESOURCE_ID_SFX_FLIP, &s_flip_clip);
}

void sfx_stop(void) {
  speaker_stop();
}

void sfx_deinit(void) {
  speaker_stop();
  free_clip(&s_gear_clip);
  free_clip(&s_flip_clip);
}

void sfx_play_spin(uint16_t spin_ms, uint8_t volume) {
  if (spin_ms == 0 || volume == 0 || speaker_is_muted()) return;
  if (!s_gear_clip.data || !s_gear_clip.size) return;
  if (volume > 100) volume = 100;

  speaker_stop();
  s_gear_sample = (SpeakerSample){
    .data = s_gear_clip.data, .num_bytes = s_gear_clip.size,
    .format = SpeakerPcmFormat_16kHz_8bit, .base_midi_note = 60, .loop = true,
  };
  // Single track, so velocities use their full values: the old 88% scaling existed only to
  // leave headroom for a second (noise-bed) loop mixed on top of the escapement.
  uint32_t n = loop_envelope(s_gear_notes, spin_ms, 58, 74, 42, 60);
  s_tracks[0] = (SpeakerTrack){
    .notes = s_gear_notes, .num_notes = n, .sample = &s_gear_sample,
  };
  speaker_play_tracks(s_tracks, 1, volume);
}

void sfx_play_lock(uint8_t volume) {
  if (volume == 0 || speaker_is_muted()) return;
  if (!s_flip_clip.data || !s_flip_clip.size) return;
  if (volume > 100) volume = 100;

  speaker_stop();
  s_flip_sample = (SpeakerSample){
    .data = s_flip_clip.data, .num_bytes = s_flip_clip.size,
    .format = SpeakerPcmFormat_16kHz_8bit, .base_midi_note = 60, .loop = false,
  };
  // The clip's metallic impact lands 200 ms in; one 260 ms note plays it whole.
  s_flip_notes[0] = (SpeakerNote){
    .midi_note = 60, .waveform = SpeakerWaveformSine,
    .duration_ms = 260, .velocity = 82, .reserved = 0,
  };
  s_tracks[0] = (SpeakerTrack){
    .notes = s_flip_notes, .num_notes = 1, .sample = &s_flip_sample,
  };
  speaker_play_tracks(s_tracks, 1, volume);
}

#else   // watches without the Speaker API

void sfx_init(void) {}
void sfx_stop(void) {}
void sfx_deinit(void) {}
void sfx_play_spin(uint16_t spin_ms, uint8_t volume) { (void)spin_ms; (void)volume; }
void sfx_play_lock(uint8_t volume) { (void)volume; }

#endif
