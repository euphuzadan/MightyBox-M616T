#ifndef FREETVBOX_VOICE_CLIP_H
#define FREETVBOX_VOICE_CLIP_H

#include <stddef.h>
#include <stdint.h>
#include "voice_protocol.h"
#include "voice_sbc.h"

#define VOICE_CLIP_FRAME_LIMIT (VOICE_CLIP_SAMPLES_LIMIT / VOICE_SBC_FRAME_SAMPLES)
#define VOICE_CLIP_GAP_MS 300
#define VOICE_CLIP_NO_LEVEL (-1)
#define VOICE_CLIP_QUIET_MS 100
#define VOICE_CLIP_QUIET_SAMPLES (VOICE_CLIP_QUIET_MS * VOICE_SAMPLE_RATE / 1000)

enum voice_clip_add {
  VOICE_CLIP_ADDED,
  VOICE_CLIP_IGNORED,
  VOICE_CLIP_FULL,
  VOICE_CLIP_SPEECH_ENDED,
};

struct voice_clip {
  struct voice_sbc_decoder decoder;
  int16_t pcm[VOICE_CLIP_SAMPLES_LIMIT];
  int frames;
  int bad_frames;
  int speech_frames;
  int quiet_frames;
};

void voice_clip_start(struct voice_clip *clip);
enum voice_clip_add voice_clip_add_report(struct voice_clip *clip, const uint8_t *report,
  size_t length, int *level);
int voice_clip_finish(const struct voice_clip *clip, int *first_sample);
int voice_clip_copy(const struct voice_clip *clip, int first, int count, int16_t *pcm);
int voice_clip_level(const int16_t *pcm, int count);

#endif
