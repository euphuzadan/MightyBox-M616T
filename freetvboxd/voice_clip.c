#include <string.h>
#include "voice_clip.h"

#define FRAME_MS (VOICE_SBC_FRAME_SAMPLES * 1000 / VOICE_SAMPLE_RATE)
#define RELEASE_NOISE_MS 200
#define RELEASE_NOISE_FRAMES (RELEASE_NOISE_MS / FRAME_MS)
#define SPEECH_WINDOW_FRAMES 6
#define SPEECH_RMS 400
#define SPEECH_PADDING_MS 250
#define SPEECH_PADDING_FRAMES (SPEECH_PADDING_MS / FRAME_MS)
#define SPEECH_SHORTEST_MS 150
#define LEVEL_FULL_RMS 6000
#define SPEECH_BEFORE_PAUSE_MS 400
#define PAUSE_ENDS_SPEECH_MS 1000

_Static_assert(VOICE_CLIP_QUIET_SAMPLES <= RELEASE_NOISE_FRAMES * VOICE_SBC_FRAME_SAMPLES,
  "the quiet fits in place of the release noise");

static int frame_speaks(const struct voice_clip *clip, int frame);
static void follow_speech(struct voice_clip *clip);
static int speech_ended(const struct voice_clip *clip);
static int64_t mean_square(const int16_t *pcm, int count);
static int integer_root(int64_t value);

void voice_clip_start(struct voice_clip *clip) {
  voice_sbc_start(&clip->decoder);
  clip->frames = 0;
  clip->bad_frames = 0;
  clip->speech_frames = 0;
  clip->quiet_frames = 0;
}

enum voice_clip_add voice_clip_add_report(struct voice_clip *clip, const uint8_t *report,
  size_t length, int *level) {
  *level = VOICE_CLIP_NO_LEVEL;
  if (clip->frames >= VOICE_CLIP_FRAME_LIMIT) return VOICE_CLIP_FULL;
  int16_t *pcm = clip->pcm + clip->frames * VOICE_SBC_FRAME_SAMPLES;
  const int decoded = voice_sbc_report(&clip->decoder, report, length, pcm);
  if (decoded == VOICE_SBC_BAD_FRAME) clip->bad_frames++;
  if (decoded <= 0) return VOICE_CLIP_IGNORED;
  clip->frames++;
  *level = voice_clip_level(pcm, VOICE_SBC_FRAME_SAMPLES);
  follow_speech(clip);
  if (clip->frames >= VOICE_CLIP_FRAME_LIMIT) return VOICE_CLIP_FULL;
  return speech_ended(clip) ? VOICE_CLIP_SPEECH_ENDED : VOICE_CLIP_ADDED;
}

int voice_clip_finish(const struct voice_clip *clip, int *first_sample) {
  *first_sample = 0;
  const int usable = clip->frames - RELEASE_NOISE_FRAMES;
  int first = -1;
  int last = -1;
  for (int frame = 0; frame + SPEECH_WINDOW_FRAMES <= usable; frame++) {
    if (!frame_speaks(clip, frame)) continue;
    if (first < 0) first = frame;
    last = frame + SPEECH_WINDOW_FRAMES;
  }
  if (first < 0 || (last - first) * FRAME_MS < SPEECH_SHORTEST_MS) return 0;
  first = first > SPEECH_PADDING_FRAMES ? first - SPEECH_PADDING_FRAMES : 0;
  last = last + SPEECH_PADDING_FRAMES < usable ? last + SPEECH_PADDING_FRAMES : usable;
  *first_sample = first * VOICE_SBC_FRAME_SAMPLES;
  return (last - first) * VOICE_SBC_FRAME_SAMPLES;
}

int voice_clip_copy(const struct voice_clip *clip, int first, int count, int16_t *pcm) {
  memcpy(pcm, clip->pcm + first, (size_t)count * sizeof *pcm);
  memset(pcm + count, 0, VOICE_CLIP_QUIET_SAMPLES * sizeof *pcm);
  return count + VOICE_CLIP_QUIET_SAMPLES;
}

int voice_clip_level(const int16_t *pcm, int count) {
  const int rms = integer_root(mean_square(pcm, count));
  return rms >= LEVEL_FULL_RMS ? 100 : rms * 100 / LEVEL_FULL_RMS;
}

static void follow_speech(struct voice_clip *clip) {
  if (clip->frames < SPEECH_WINDOW_FRAMES) return;
  if (frame_speaks(clip, clip->frames - SPEECH_WINDOW_FRAMES)) {
    clip->speech_frames++;
    clip->quiet_frames = 0;
    return;
  }
  clip->quiet_frames++;
}

static int speech_ended(const struct voice_clip *clip) {
  return clip->speech_frames * FRAME_MS >= SPEECH_BEFORE_PAUSE_MS &&
    clip->quiet_frames * FRAME_MS >= PAUSE_ENDS_SPEECH_MS;
}

static int frame_speaks(const struct voice_clip *clip, int frame) {
  const int16_t *start = clip->pcm + frame * VOICE_SBC_FRAME_SAMPLES;
  const int64_t power = mean_square(start, SPEECH_WINDOW_FRAMES * VOICE_SBC_FRAME_SAMPLES);
  return power >= (int64_t)SPEECH_RMS * SPEECH_RMS;
}

static int64_t mean_square(const int16_t *pcm, int count) {
  if (count <= 0) return 0;
  int64_t total = 0;
  for (int i = 0; i < count; i++) total += (int64_t)pcm[i] * pcm[i];
  return total / count;
}

static int integer_root(int64_t value) {
  int64_t root = 0;
  int64_t bit = (int64_t)1 << 32;
  while (bit > value) bit >>= 2;
  while (bit) {
    if (value >= root + bit) {
      value -= root + bit;
      root = (root >> 1) + bit;
    } else {
      root >>= 1;
    }
    bit >>= 2;
  }
  return (int)root;
}
