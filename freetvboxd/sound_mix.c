#include <stdio.h>
#include <string.h>
#include "sound_mix.h"

#define BLOCK_FRAMES 256u
#define CHANNELS 2

static void render_block(struct sound_mixer *mixer, int16_t *out, uint32_t frames);
static void mix_stream(struct sound_stream *stream, int32_t *sum, uint32_t frames);
static void note_refused_rate(struct sound_stream *stream);
static uint32_t mix_resampled(struct sound_stream *stream, int32_t *sum, uint32_t frames);
static void mix_fade_tail(struct sound_stream *stream, int32_t *sum, uint32_t from, uint32_t to);
static void start_fade(struct sound_stream *stream);
static int32_t ramped(const struct sound_stream *stream, int32_t value);
static void mix_voices(struct sound_mixer *mixer, int32_t *sum, uint32_t frames);
static void mix_intro(struct sound_intro_voice *intro, int32_t *sum, uint32_t frames);
static void mix_voice(struct sound_voice *voice, int32_t *sum, uint32_t frames);
static void mix_native(struct sound_voice *voice, int32_t *sum, uint32_t frames);
static void mix_stepped(struct sound_voice *voice, int32_t *sum, uint32_t frames);
static void start_voice(struct sound_voice *voice, const struct sound_clip *clip);
static int playable(const struct sound_clip *clip);
static int16_t sample_after(struct sound_voice *voice, uint32_t index);
static void step_voice(struct sound_voice *voice);
static int clip_within(const struct sound_clip *clip, const struct sound_clip *first, int count);
static void fade_into_tail(struct sound_tail *tail, struct sound_voice *voice);
static void mix_tail(struct sound_tail *tail, int32_t *sum, uint32_t frames);
static struct sound_voice *voice_for(struct sound_mixer *mixer, const struct sound_clip *clip);
static int16_t clamp_sample(int32_t value);

void sound_mixer_attach(struct sound_mixer *mixer, struct sound_ring *ring) {
  struct sound_stream *stream = &mixer->stream;
  start_fade(stream);
  stream->ring = ring;
  stream->paused = 0;
  stream->refused_rate = 0;
  stream->recovery_ms = 0;
  if (ring) sound_ring_flush(ring);
}

void sound_mixer_detach(struct sound_mixer *mixer) {
  start_fade(&mixer->stream);
  mixer->stream.ring = NULL;
}

void sound_mixer_pause(struct sound_mixer *mixer, int paused) {
  struct sound_stream *stream = &mixer->stream;
  if (stream->paused == (paused != 0)) return;
  start_fade(stream);
  stream->paused = paused != 0;
  if (stream->ring) sound_ring_flush(stream->ring);
}

void sound_mixer_play(struct sound_mixer *mixer, const struct sound_clip *clip) {
  if (!playable(clip)) return;
  start_voice(voice_for(mixer, clip), clip);
}

void sound_mixer_play_cue(struct sound_mixer *mixer, const struct sound_clip *clip, int slot) {
  if (!playable(clip) || slot < 0 || slot >= SOUND_CUE_SLOTS) return;
  start_voice(&mixer->cues[slot], clip);
}

void sound_mixer_play_intro(struct sound_mixer *mixer, const struct sound_clip *clip) {
  if (!playable(clip)) return;
  mixer->intro.clip = *clip;
  start_voice(&mixer->intro.voice, &mixer->intro.clip);
  mixer->intro.gain = SOUND_INTRO_FULL_GAIN;
  mixer->intro.gain_step = 0;
}

void sound_mixer_end_intro(struct sound_mixer *mixer, uint32_t fade_frames) {
  const int32_t step = SOUND_INTRO_FULL_GAIN / (int32_t)fade_frames;
  if (step > mixer->intro.gain_step) mixer->intro.gain_step = step;
}

void sound_mixer_drop_intro(struct sound_mixer *mixer) {
  memset(&mixer->intro, 0, sizeof mixer->intro);
}

int sound_mixer_intro_playing(const struct sound_mixer *mixer) {
  return mixer->intro.voice.clip != NULL;
}

void sound_mixer_forget_clips(struct sound_mixer *mixer, const struct sound_clip *first,
  int count) {
  for (int v = 0; v < SOUND_VOICES; v++) {
    if (clip_within(mixer->voices[v].clip, first, count)) {
      fade_into_tail(&mixer->tail, &mixer->voices[v]);
    }
  }
  for (int slot = 0; slot < SOUND_CUE_SLOTS; slot++) {
    if (clip_within(mixer->cues[slot].clip, first, count)) {
      fade_into_tail(&mixer->tail, &mixer->cues[slot]);
    }
  }
}

void sound_mixer_silence_voices(struct sound_mixer *mixer) {
  memset(mixer->voices, 0, sizeof mixer->voices);
  memset(mixer->cues, 0, sizeof mixer->cues);
  memset(&mixer->tail, 0, sizeof mixer->tail);
  sound_engine_silence(&mixer->engine);
}

uint32_t sound_mixer_effects_left_ms(const struct sound_mixer *mixer) {
  uint32_t longest = 0;
  for (int v = 0; v < SOUND_VOICES; v++) {
    const struct sound_voice *voice = &mixer->voices[v];
    if (!voice->clip) continue;
    const struct sound_clip left = {NULL, NULL, voice->clip->length - voice->position,
      voice->clip->rate, NULL};
    const uint32_t ms = sound_clip_ms(&left);
    if (ms > longest) longest = ms;
  }
  return longest;
}

uint32_t sound_clip_ms(const struct sound_clip *clip) {
  const uint32_t rate = clip->rate ? clip->rate : SOUND_OUTPUT_RATE;
  return (uint32_t)((uint64_t)clip->length * 1000 / rate);
}

int sound_mixer_active(const struct sound_mixer *mixer) {
  for (int i = 0; i < SOUND_VOICES; i++) {
    if (mixer->voices[i].clip) return 1;
  }
  for (int slot = 0; slot < SOUND_CUE_SLOTS; slot++) {
    if (mixer->cues[slot].clip) return 1;
  }
  if (sound_mixer_intro_playing(mixer)) return 1;
  if (mixer->tail.position < mixer->tail.length) return 1;
  if (sound_music_active(&mixer->music)) return 1;
  if (sound_engine_active(&mixer->engine)) return 1;
  const struct sound_stream *stream = &mixer->stream;
  return (stream->ring && !stream->paused) || stream->fade_left > 0;
}

void sound_mixer_render(struct sound_mixer *mixer, int16_t *out, uint32_t frames) {
  while (frames > 0) {
    const uint32_t block = frames < BLOCK_FRAMES ? frames : BLOCK_FRAMES;
    render_block(mixer, out, block);
    out += block * CHANNELS;
    frames -= block;
  }
}

static uint32_t stream_step(uint32_t rate, uint32_t fill, uint32_t target_ms) {
  const int64_t base = ((int64_t)rate * SOUND_PHASE_ONE) / SOUND_OUTPUT_RATE;
  const int64_t target = sound_frames_for_ms(rate, target_ms);
  if (target <= 0) return (uint32_t)base;
  int64_t error = ((int64_t)fill - target) * 1000 / target;
  if (error > 1000) error = 1000;
  if (error < -1000) error = -1000;
  return (uint32_t)(base + base * error * SOUND_RATE_NUDGE_PER_MILLE / 1000000);
}

uint32_t sound_stream_step(uint32_t rate, uint32_t fill) {
  return stream_step(rate, fill, SOUND_STREAM_TARGET_MS);
}

uint32_t sound_frames_for_ms(uint32_t rate, uint32_t ms) {
  return (uint32_t)((uint64_t)rate * ms / 1000);
}

static void render_block(struct sound_mixer *mixer, int16_t *out, uint32_t frames) {
  int32_t sum[BLOCK_FRAMES * CHANNELS];
  memset(sum, 0, sizeof sum[0] * frames * CHANNELS);
  mix_stream(&mixer->stream, sum, frames);
  sound_music_mix(&mixer->music, sum, frames);
  sound_engine_mix(&mixer->engine, sum, frames);
  mix_voices(mixer, sum, frames);
  for (uint32_t i = 0; i < frames * CHANNELS; i++) out[i] = clamp_sample(sum[i]);
}

static void mix_stream(struct sound_stream *stream, int32_t *sum, uint32_t frames) {
  struct sound_ring *ring = stream->ring;
  const uint32_t rate = ring && !stream->paused ? sound_ring_rate(ring) : 0;
  if (!rate) {
    note_refused_rate(stream);
    mix_fade_tail(stream, sum, 0, frames);
    return;
  }
  const uint32_t fill = sound_ring_fill(ring);
  const uint32_t target = sound_frames_for_ms(rate, SOUND_STREAM_TARGET_MS + stream->recovery_ms);
  /* Re-prime promptly, then build the extra cushion through rate correction. */
  if (!stream->primed && fill < sound_frames_for_ms(rate, SOUND_STREAM_TARGET_MS)) {
    mix_fade_tail(stream, sum, 0, frames);
    return;
  }
  if (!stream->primed) {
    stream->primed = 1;
    stream->phase = 0;
    stream->ramp_done = 0;
  }
  if (fill > sound_frames_for_ms(rate, SOUND_STREAM_CEILING_MS)) {
    sound_ring_skip(ring, fill - target);
    stream->ramp_done = 0;
    stream->drops++;
  }
  const uint32_t mixed = mix_resampled(stream, sum, frames);
  if (mixed == frames) return;
  stream->underruns++;
  /* Only increase latency after starvation. Reset on the next attachment. */
  if (stream->recovery_ms < 20) stream->recovery_ms += 10;
  start_fade(stream);
  mix_fade_tail(stream, sum, mixed, frames);
}

static void note_refused_rate(struct sound_stream *stream) {
  const uint32_t rate = stream->ring && !stream->paused ? stream->ring->rate : 0;
  if (!rate || rate == stream->refused_rate || sound_ring_rate(stream->ring)) return;
  stream->refused_rate = rate;
  printf("FREETVBOXD SOUND GAME_RATE_REFUSED RATE=%u LOWEST=%u HIGHEST=%u\n", rate,
    SOUND_RING_RATE_LOWEST, SOUND_RING_RATE_HIGHEST);
}

static uint32_t mix_resampled(struct sound_stream *stream, int32_t *sum, uint32_t frames) {
  struct sound_ring *ring = stream->ring;
  uint32_t fill = sound_ring_fill(ring);
  const uint32_t step = stream_step(sound_ring_rate(ring), fill, SOUND_STREAM_TARGET_MS + stream->recovery_ms);
  for (uint32_t i = 0; i < frames; i++) {
    if (fill < 2) return i;
    int16_t now[2];
    int16_t next[2];
    sound_ring_peek(ring, 0, now);
    sound_ring_peek(ring, 1, next);
    for (int channel = 0; channel < CHANNELS; channel++) {
      const int64_t difference = (int64_t)next[channel] - now[channel];
      const int32_t blended = now[channel] + (int32_t)((difference * stream->phase) >> 16);
      const int32_t value = ramped(stream, blended * SOUND_STREAM_GAIN_Q8 / 256);
      stream->last[channel] = clamp_sample(value);
      sum[i * CHANNELS + channel] += value;
    }
    if (stream->ramp_done < SOUND_FADE_FRAMES) stream->ramp_done++;
    stream->phase += step;
    const uint32_t advance = stream->phase >> 16;
    stream->phase &= SOUND_PHASE_ONE - 1;
    const uint32_t skipped = advance < fill ? advance : fill;
    sound_ring_skip(ring, skipped);
    fill -= skipped;
  }
  return frames;
}

static void mix_fade_tail(struct sound_stream *stream, int32_t *sum, uint32_t from, uint32_t to) {
  for (uint32_t i = from; i < to && stream->fade_left > 0; i++) {
    for (int channel = 0; channel < CHANNELS; channel++) {
      sum[i * CHANNELS + channel] +=
        (int32_t)stream->last[channel] * (int32_t)stream->fade_left / (int32_t)SOUND_FADE_FRAMES;
    }
    stream->fade_left--;
  }
}

static void start_fade(struct sound_stream *stream) {
  stream->fade_left = stream->primed || stream->fade_left ? SOUND_FADE_FRAMES : 0;
  stream->primed = 0;
}

static int32_t ramped(const struct sound_stream *stream, int32_t value) {
  if (stream->ramp_done >= SOUND_FADE_FRAMES) return value;
  return value * (int32_t)stream->ramp_done / (int32_t)SOUND_FADE_FRAMES;
}

static void mix_voices(struct sound_mixer *mixer, int32_t *sum, uint32_t frames) {
  for (int slot = 0; slot < SOUND_CUE_SLOTS; slot++) mix_voice(&mixer->cues[slot], sum, frames);
  for (int v = 0; v < SOUND_VOICES; v++) mix_voice(&mixer->voices[v], sum, frames);
  mix_intro(&mixer->intro, sum, frames);
  mix_tail(&mixer->tail, sum, frames);
}

static void mix_intro(struct sound_intro_voice *intro, int32_t *sum, uint32_t frames) {
  int32_t whole[BLOCK_FRAMES * CHANNELS];
  if (!intro->gain_step) {
    mix_voice(&intro->voice, sum, frames);
    return;
  }
  memset(whole, 0, sizeof whole);
  mix_voice(&intro->voice, whole, frames);
  for (uint32_t i = 0; i < frames && intro->gain > 0; i++) {
    for (int channel = 0; channel < CHANNELS; channel++) {
      const int64_t value = whole[i * CHANNELS + channel];
      sum[i * CHANNELS + channel] += (int32_t)(value * intro->gain / SOUND_INTRO_FULL_GAIN);
    }
    intro->gain -= intro->gain_step;
  }
  if (intro->gain <= 0) intro->voice.clip = NULL;
}

static void mix_voice(struct sound_voice *voice, int32_t *sum, uint32_t frames) {
  if (!voice->clip) return;
  const uint32_t rate = voice->clip->rate;
  const int native = !rate || rate == SOUND_OUTPUT_RATE;
  if (native && !voice->clip->adpcm) mix_native(voice, sum, frames);
  else mix_stepped(voice, sum, frames);
  if (voice->position >= voice->clip->length) voice->clip = NULL;
}

static void mix_native(struct sound_voice *voice, int32_t *sum, uint32_t frames) {
  const uint32_t left = voice->clip->length - voice->position;
  const uint32_t count = left < frames ? left : frames;
  const int16_t *samples = voice->clip->samples + voice->position;
  for (uint32_t i = 0; i < count; i++) {
    sum[i * CHANNELS] += samples[i];
    sum[i * CHANNELS + 1] += samples[i];
  }
  voice->position += count;
}

static void mix_stepped(struct sound_voice *voice, int32_t *sum, uint32_t frames) {
  const struct sound_clip *clip = voice->clip;
  const uint32_t step = (uint32_t)((uint64_t)clip->rate * SOUND_PHASE_ONE / SOUND_OUTPUT_RATE);
  for (uint32_t i = 0; i < frames && voice->position < clip->length; i++) {
    const int32_t now = voice->now;
    const int32_t later = voice->later;
    const int32_t value = now + (int32_t)(((int64_t)(later - now) * voice->phase) >> 16);
    sum[i * CHANNELS] += value;
    sum[i * CHANNELS + 1] += value;
    voice->phase += step;
    for (uint32_t moves = voice->phase >> 16; moves > 0; moves--) step_voice(voice);
    voice->phase &= SOUND_PHASE_ONE - 1;
  }
}

static void start_voice(struct sound_voice *voice, const struct sound_clip *clip) {
  *voice = (struct sound_voice){.clip = clip};
  voice->now = clip->adpcm ? sound_adpcm_start(&voice->adpcm, clip->adpcm) : clip->samples[0];
  voice->later = sample_after(voice, 1);
}

static int playable(const struct sound_clip *clip) {
  return clip && (clip->samples || clip->adpcm) && clip->length;
}

static int16_t sample_after(struct sound_voice *voice, uint32_t index) {
  const struct sound_clip *clip = voice->clip;
  if (index >= clip->length) return 0;
  if (!clip->adpcm) return clip->samples[index];
  return sound_adpcm_sample(&voice->adpcm, clip->adpcm, index);
}

static void step_voice(struct sound_voice *voice) {
  voice->position++;
  voice->now = voice->later;
  voice->later = sample_after(voice, voice->position + 1);
}

static int clip_within(const struct sound_clip *clip, const struct sound_clip *first, int count) {
  return clip && first && clip >= first && clip < first + count;
}

static void fade_into_tail(struct sound_tail *tail, struct sound_voice *voice) {
  int32_t ahead[SOUND_TAIL_FRAMES * CHANNELS];
  memset(ahead, 0, sizeof ahead);
  mix_voice(voice, ahead, SOUND_TAIL_FRAMES);
  voice->clip = NULL;
  const uint32_t kept = tail->length - tail->position;
  memmove(tail->samples, tail->samples + tail->position, kept * sizeof tail->samples[0]);
  memset(tail->samples + kept, 0, (SOUND_TAIL_FRAMES - kept) * sizeof tail->samples[0]);
  for (uint32_t i = 0; i < SOUND_TAIL_FRAMES; i++) {
    const int64_t left = SOUND_TAIL_FRAMES - i;
    tail->samples[i] += (int32_t)(ahead[i * CHANNELS] * left / SOUND_TAIL_FRAMES);
  }
  tail->position = 0;
  tail->length = SOUND_TAIL_FRAMES;
}

static void mix_tail(struct sound_tail *tail, int32_t *sum, uint32_t frames) {
  for (uint32_t i = 0; i < frames && tail->position < tail->length; i++) {
    const int32_t value = tail->samples[tail->position++];
    sum[i * CHANNELS] += value;
    sum[i * CHANNELS + 1] += value;
  }
}

static struct sound_voice *voice_for(struct sound_mixer *mixer, const struct sound_clip *clip) {
  struct sound_voice *oldest = &mixer->voices[0];
  for (int v = 0; v < SOUND_VOICES; v++) {
    if (mixer->voices[v].clip == clip) return &mixer->voices[v];
  }
  for (int v = 0; v < SOUND_VOICES; v++) {
    struct sound_voice *voice = &mixer->voices[v];
    if (!voice->clip) return voice;
    if (voice->position > oldest->position) oldest = voice;
  }
  return oldest;
}

static int16_t clamp_sample(int32_t value) {
  if (value > INT16_MAX) return INT16_MAX;
  if (value < INT16_MIN) return INT16_MIN;
  return (int16_t)value;
}
