#ifndef FREETVBOX_SOUND_MIX_H
#define FREETVBOX_SOUND_MIX_H

#include <stdint.h>
#include "sound_ring.h"
#include "sound_music.h"
#include "sound_engine.h"
#include "sound_adpcm.h"

#define SOUND_OUTPUT_RATE 48000u
#define SOUND_VOICES 4
#define SOUND_CUE_SLOTS 2
#define SOUND_TAIL_FRAMES 720u
#define SOUND_FADE_FRAMES 96u
#define SOUND_INTRO_FADE_FRAMES 2880u
#define SOUND_INTRO_FULL_GAIN (1 << 24)
#define SOUND_STREAM_TARGET_MS 30u
#define SOUND_STREAM_CEILING_MS 120u
#define SOUND_STREAM_GAIN_Q8 128
#define SOUND_PHASE_ONE 65536u
#define SOUND_RATE_NUDGE_PER_MILLE 5

struct sound_clip {
  const char *name;
  const int16_t *samples;
  uint32_t length;
  uint32_t rate;
  const uint8_t *adpcm;
};

struct sound_voice {
  const struct sound_clip *clip;
  uint32_t position;
  uint32_t phase;
  struct sound_adpcm adpcm;
  int16_t now;
  int16_t later;
};

struct sound_intro_voice {
  struct sound_clip clip;
  struct sound_voice voice;
  int32_t gain;
  int32_t gain_step;
};

struct sound_tail {
  int32_t samples[SOUND_TAIL_FRAMES];
  uint32_t position;
  uint32_t length;
};

struct sound_stream {
  struct sound_ring *ring;
  int paused;
  int primed;
  uint32_t phase;
  uint32_t fade_left;
  uint32_t ramp_done;
  int16_t last[2];
  uint32_t underruns;
  uint32_t drops;
  uint32_t recovery_ms;
  uint32_t refused_rate;
};

struct sound_mixer {
  struct sound_stream stream;
  struct sound_voice voices[SOUND_VOICES];
  struct sound_voice cues[SOUND_CUE_SLOTS];
  struct sound_intro_voice intro;
  struct sound_tail tail;
  struct sound_music music;
  struct sound_engine engine;
};

void sound_mixer_attach(struct sound_mixer *mixer, struct sound_ring *ring);
void sound_mixer_detach(struct sound_mixer *mixer);
void sound_mixer_pause(struct sound_mixer *mixer, int paused);
void sound_mixer_play(struct sound_mixer *mixer, const struct sound_clip *clip);
void sound_mixer_play_cue(struct sound_mixer *mixer, const struct sound_clip *clip, int slot);
void sound_mixer_play_intro(struct sound_mixer *mixer, const struct sound_clip *clip);
void sound_mixer_end_intro(struct sound_mixer *mixer, uint32_t fade_frames);
void sound_mixer_drop_intro(struct sound_mixer *mixer);
int sound_mixer_intro_playing(const struct sound_mixer *mixer);
void sound_mixer_forget_clips(struct sound_mixer *mixer, const struct sound_clip *first,
  int count);
void sound_mixer_silence_voices(struct sound_mixer *mixer);
uint32_t sound_mixer_effects_left_ms(const struct sound_mixer *mixer);
uint32_t sound_clip_ms(const struct sound_clip *clip);
int sound_mixer_active(const struct sound_mixer *mixer);
void sound_mixer_render(struct sound_mixer *mixer, int16_t *out, uint32_t frames);
uint32_t sound_stream_step(uint32_t rate, uint32_t fill);
uint32_t sound_frames_for_ms(uint32_t rate, uint32_t ms);

#endif
