#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sound_mix.h"

#define OUTPUT_CHUNK 240u
#define TOLERANCE 2

static int failures;
static struct sound_ring ring;
static int16_t out[4096 * 2];

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void write_constant(struct sound_ring *target, int16_t value, uint32_t frames) {
  int16_t block[256 * 2];
  for (int i = 0; i < 256 * 2; i++) block[i] = value;
  while (frames > 0) {
    const uint32_t count = frames < 256 ? frames : 256;
    sound_ring_write(target, block, count);
    frames -= count;
  }
}

static void fresh_ring(uint32_t rate) {
  sound_ring_reset(&ring);
  ring.rate = rate;
}

static void test_ring(void) {
  fresh_ring(48000);
  const int16_t frames[6] = {1, 2, 3, 4, 5, 6};
  expect(sound_ring_write(&ring, frames, 3) == 3, "ring takes three frames");
  expect(sound_ring_fill(&ring) == 3, "ring fill counts frames");
  int16_t frame[2];
  sound_ring_peek(&ring, 1, frame);
  expect(frame[0] == 3 && frame[1] == 4, "peek reads the second frame");
  sound_ring_skip(&ring, 2);
  sound_ring_peek(&ring, 0, frame);
  expect(frame[0] == 5 && sound_ring_fill(&ring) == 1, "skip moves the read point");
  fresh_ring(48000);
  write_constant(&ring, 7, SOUND_RING_FRAMES + 100);
  expect(sound_ring_fill(&ring) == SOUND_RING_FRAMES, "full ring drops the extra frames");
  ring.read = ring.written + 5;
  expect(sound_ring_fill(&ring) == 0 && ring.read == ring.written, "bad indexes reset the ring");
  ring.rate = 1;
  expect(sound_ring_rate(&ring) == 0, "rate below range reads as none");
  ring.rate = 1000000;
  expect(sound_ring_rate(&ring) == 0, "rate above range reads as none");
  ring.rate = 44100;
  expect(sound_ring_rate(&ring) == 44100, "real rate passes");
}

static void test_step(void) {
  const uint32_t target = sound_frames_for_ms(48000, SOUND_STREAM_TARGET_MS);
  expect(sound_stream_step(48000, target) == SOUND_PHASE_ONE, "on target steps one frame");
  const uint32_t fast = sound_stream_step(48000, target * 3);
  expect(fast > SOUND_PHASE_ONE && fast <= SOUND_PHASE_ONE * 1005 / 1000 + 1, "full ring speeds up");
  const uint32_t slow = sound_stream_step(48000, 0);
  expect(slow < SOUND_PHASE_ONE && slow >= SOUND_PHASE_ONE * 995 / 1000 - 1, "empty ring slows");
  const uint32_t nes = sound_stream_step(44100, sound_frames_for_ms(44100, SOUND_STREAM_TARGET_MS));
  expect(nes == (uint32_t)(44100ull * SOUND_PHASE_ONE / 48000), "44.1 kHz steps below one");
}

static void test_constant_stream(void) {
  struct sound_mixer mixer = {0};
  fresh_ring(48000);
  sound_mixer_attach(&mixer, &ring);
  sound_mixer_render(&mixer, out, 64);
  expect(out[0] == 0 && out[127] == 0, "silent until primed");
  write_constant(&ring, 1000, 4000);
  sound_mixer_render(&mixer, out, 1000);
  expect(out[0] == 0, "ramp starts from silence");
  const int expected = 1000 * SOUND_STREAM_GAIN_Q8 / 256;
  expect(abs(out[999 * 2] - expected) <= TOLERANCE, "steady value after the ramp");
  expect(abs(out[999 * 2 + 1] - expected) <= TOLERANCE, "right channel matches");
  int rising = 1;
  for (uint32_t i = 1; i < SOUND_FADE_FRAMES; i++) rising &= out[i * 2] >= out[(i - 1) * 2];
  expect(rising, "ramp rises without steps down");
}

static void test_upsampling(void) {
  struct sound_mixer mixer = {0};
  fresh_ring(24000);
  sound_mixer_attach(&mixer, &ring);
  write_constant(&ring, 500, 2500);
  const uint32_t before = sound_ring_fill(&ring);
  sound_mixer_render(&mixer, out, 2000);
  const uint32_t used = before - sound_ring_fill(&ring);
  expect(used >= 995 && used <= 1006, "24 kHz stream uses half a frame per output frame");
}

static void test_recovery_limit(void) {
  struct sound_mixer m = {0};
  fresh_ring(48000);
  sound_mixer_attach(&m, &ring);
  for (int i = 0; i < 4; i++) {
    write_constant(&ring, 8000, sound_frames_for_ms(48000, SOUND_STREAM_TARGET_MS) + 100);
    sound_mixer_render(&m, out, 2000);
    expect(m.stream.underruns == (unsigned)i + 1, "reprime without waiting for extra buffer");
    expect(m.stream.recovery_ms == (i ? 20u : 10u), "adaptive latency is bounded");
  }
  sound_mixer_detach(&m);
  sound_mixer_attach(&m, &ring);
  expect(!m.stream.recovery_ms, "fresh game starts at base latency");
}

static void test_underrun_fades(void) {
  struct sound_mixer mixer = {0};
  fresh_ring(48000);
  sound_mixer_attach(&mixer, &ring);
  write_constant(&ring, 8000, sound_frames_for_ms(48000, SOUND_STREAM_TARGET_MS) + 200);
  sound_mixer_render(&mixer, out, 2000);
  expect(mixer.stream.underruns == 1, "underrun counted");
  expect(mixer.stream.recovery_ms == 10, "first underrun adds ten milliseconds");
  int falling = 1;
  int first_quiet = -1;
  for (int i = 1; i < 2000; i++) {
    if (out[i * 2] > out[(i - 1) * 2] && i > (int)SOUND_FADE_FRAMES) falling = 0;
    if (first_quiet < 0 && i > (int)SOUND_FADE_FRAMES && out[i * 2] == 0) first_quiet = i;
  }
  expect(falling, "after the ramp the level only falls");
  expect(first_quiet > 0 && out[1999 * 2] == 0, "fades to silence");
  int biggest_jump = 0;
  for (int i = 1; i < 2000; i++) {
    const int jump = abs(out[i * 2] - out[(i - 1) * 2]);
    if (jump > biggest_jump) biggest_jump = jump;
  }
  expect(biggest_jump < 8000 / 2 / 20, "no click: every step is small");
}

static void test_pause_and_detach(void) {
  struct sound_mixer mixer = {0};
  fresh_ring(48000);
  sound_mixer_attach(&mixer, &ring);
  write_constant(&ring, 2000, 4000);
  sound_mixer_render(&mixer, out, 500);
  sound_mixer_pause(&mixer, 1);
  expect(sound_ring_fill(&ring) == 0, "pause drops queued game sound");
  sound_mixer_render(&mixer, out, 400);
  expect(out[0] != 0 && out[399 * 2] == 0, "pause fades out");
  expect(!sound_mixer_active(&mixer), "paused stream is idle");
  sound_mixer_pause(&mixer, 0);
  expect(sound_mixer_active(&mixer), "resumed stream is active");
  sound_mixer_detach(&mixer);
  sound_mixer_render(&mixer, out, 400);
  expect(!sound_mixer_active(&mixer) && mixer.stream.ring == NULL, "detach leaves no stream");
}

static void test_ceiling_drop(void) {
  struct sound_mixer mixer = {0};
  fresh_ring(48000);
  sound_mixer_attach(&mixer, &ring);
  write_constant(&ring, 100, 7000);
  sound_mixer_render(&mixer, out, 240);
  const uint32_t target = sound_frames_for_ms(48000, SOUND_STREAM_TARGET_MS);
  expect(mixer.stream.drops == 1, "late backlog dropped once");
  expect(sound_ring_fill(&ring) <= target, "fill back at the target");
}

static void test_voices(void) {
  static const int16_t beep_samples[4] = {100, 200, 300, 400};
  static const int16_t loud_samples[2] = {32700, 32700};
  const struct sound_clip beep = {"beep", beep_samples, 4, 0, NULL};
  const struct sound_clip loud = {"loud", loud_samples, 2, 0, NULL};
  struct sound_mixer mixer = {0};
  sound_mixer_play(&mixer, &beep);
  expect(sound_mixer_active(&mixer), "effect makes the mixer active");
  sound_mixer_render(&mixer, out, 2);
  expect(out[0] == 100 && out[1] == 100 && out[2] == 200, "effect plays on both channels");
  sound_mixer_play(&mixer, &beep);
  sound_mixer_render(&mixer, out, 6);
  expect(out[0] == 100 && out[6] == 400 && out[8] == 0, "same effect restarts, never stacks");
  expect(!sound_mixer_active(&mixer), "finished effect frees the voice");
  sound_mixer_play(&mixer, &loud);
  sound_mixer_play(&mixer, &beep);
  sound_mixer_render(&mixer, out, 1);
  expect(out[0] == INT16_MAX, "sum clamps at full scale");
  const struct sound_clip others[SOUND_VOICES + 1] = {
    {"a", beep_samples, 4, 0, NULL}, {"b", beep_samples, 4, 0, NULL},
    {"c", beep_samples, 4, 0, NULL},
    {"d", beep_samples, 4, 0, NULL}, {"e", beep_samples, 4, 0, NULL},
  };
  struct sound_mixer crowded = {0};
  for (int i = 0; i < SOUND_VOICES + 1; i++) {
    sound_mixer_play(&crowded, &others[i]);
    sound_mixer_render(&crowded, out, 0);
  }
  int newest_found = 0;
  for (int v = 0; v < SOUND_VOICES; v++) newest_found |= crowded.voices[v].clip == &others[4];
  expect(newest_found, "a new effect takes a voice when all are busy");
  sound_mixer_silence_voices(&crowded);
  expect(!sound_mixer_active(&crowded), "silence stops every effect");
}

static void test_pack_voices(void) {
  static int16_t half_rate_samples[100];
  for (int i = 0; i < 100; i++) half_rate_samples[i] = (int16_t)(i * 10);
  const struct sound_clip half_rate = {"v-half", half_rate_samples, 100, 24000, NULL};
  struct sound_mixer mixer = {0};
  sound_mixer_play_cue(&mixer, &half_rate, 0);
  sound_mixer_render(&mixer, out, 4);
  expect(out[0] == 0 && out[2] == 5 && out[4] == 10 && out[6] == 15,
    "a 24 kHz clip plays at half speed with blended samples");
  sound_mixer_render(&mixer, out, 196);
  expect(!sound_mixer_active(&mixer), "a 24 kHz clip ends after twice its length");
  static const int16_t beep_samples[400] = {1};
  const struct sound_clip beeps[SOUND_VOICES + 1] = {
    {"a", beep_samples, 400, 0, NULL}, {"b", beep_samples, 400, 0, NULL},
    {"c", beep_samples, 400, 0, NULL},
    {"d", beep_samples, 400, 0, NULL}, {"e", beep_samples, 400, 0, NULL},
  };
  sound_mixer_play_cue(&mixer, &half_rate, 0);
  sound_mixer_play_cue(&mixer, &half_rate, 1);
  for (int i = 0; i < SOUND_VOICES + 1; i++) sound_mixer_play(&mixer, &beeps[i]);
  expect(mixer.cues[0].clip == &half_rate && mixer.cues[1].clip == &half_rate,
    "busy effects never take the announcer or crowd slot");
  sound_mixer_play_cue(&mixer, &half_rate, SOUND_CUE_SLOTS);
  sound_mixer_forget_clips(&mixer, &half_rate, 1);
  expect(!mixer.cues[0].clip && !mixer.cues[1].clip, "forgetting a pack stops its cues");
  expect(mixer.voices[0].clip != NULL, "forgetting a pack keeps other effects");
  sound_mixer_play_cue(&mixer, &half_rate, 1);
  sound_mixer_silence_voices(&mixer);
  expect(!sound_mixer_active(&mixer), "silence stops cues too");
}

static void test_adpcm_voice(void) {
  static const uint8_t encoded[4 + 50] = {0xe8, 0x03, 0, 0};
  const struct sound_clip pack_clip = {"v-flat", NULL, 100, 24000, encoded};
  struct sound_mixer mixer = {0};
  sound_mixer_play_cue(&mixer, &pack_clip, 0);
  expect(sound_mixer_active(&mixer), "a compressed pack clip plays");
  sound_mixer_render(&mixer, out, 150);
  expect(out[0] == 1000 && out[200] == 1000, "a compressed clip decodes while it mixes");
  sound_mixer_render(&mixer, out, 60);
  expect(!sound_mixer_active(&mixer), "a compressed 24 kHz clip ends after twice its length");
}

static void test_pack_tail(void) {
  static int16_t loud_samples[4000];
  for (int i = 0; i < 4000; i++) loud_samples[i] = 10000;
  const struct sound_clip applause = {"c-applause", loud_samples, 4000, 24000, NULL};
  struct sound_mixer mixer = {0};
  sound_mixer_play_cue(&mixer, &applause, 1);
  sound_mixer_render(&mixer, out, 100);
  expect(out[198] == 10000, "applause plays at full level");
  sound_mixer_forget_clips(&mixer, &applause, 1);
  expect(!mixer.cues[1].clip, "forgetting the pack lets go of the clip at once");
  expect(sound_mixer_active(&mixer), "the fade keeps the mixer active");
  int last = out[198];
  sound_mixer_render(&mixer, out, SOUND_TAIL_FRAMES + 10);
  int biggest_jump = 0;
  for (uint32_t i = 0; i < SOUND_TAIL_FRAMES + 10; i++) {
    const int jump = abs(out[i * 2] - last);
    if (jump > biggest_jump) biggest_jump = jump;
    last = out[i * 2];
  }
  expect(biggest_jump < 100, "leaving a game ramps the applause down with no click");
  expect(out[(SOUND_TAIL_FRAMES + 5) * 2] == 0, "the ramp ends in silence");
  expect(!sound_mixer_active(&mixer), "the mixer goes quiet after the ramp");
}

static void simulate(uint32_t rate, int producer_parts_per_million, const char *name) {
  struct sound_mixer mixer = {0};
  fresh_ring(rate);
  sound_mixer_attach(&mixer, &ring);
  const double produce_per_frame = rate / 60.0 * (1.0 + producer_parts_per_million / 1e6);
  double owed = 0;
  double next_frame_ms = 0;
  uint32_t lowest = SOUND_RING_FRAMES;
  uint32_t highest = 0;
  const uint32_t settle_ms = 5000;
  const uint32_t ceiling = sound_frames_for_ms(rate, SOUND_STREAM_CEILING_MS);
  for (uint32_t now_ms = 0; now_ms < 120000; now_ms += 5) {
    while (next_frame_ms <= now_ms) {
      owed += produce_per_frame;
      const uint32_t count = (uint32_t)owed;
      owed -= count;
      write_constant(&ring, 1000, count);
      next_frame_ms += 1000.0 / 60.0;
    }
    const uint32_t underruns = mixer.stream.underruns;
    const uint32_t drops = mixer.stream.drops;
    sound_mixer_render(&mixer, out, OUTPUT_CHUNK);
    if (now_ms < settle_ms) continue;
    const uint32_t fill = sound_ring_fill(&ring);
    if (fill < lowest) lowest = fill;
    if (fill > highest) highest = fill;
    if (mixer.stream.underruns != underruns || mixer.stream.drops != drops) {
      printf("FAIL %s: glitch at %u ms\n", name, now_ms);
      failures++;
      return;
    }
  }
  expect(lowest > 0 && highest < ceiling, name);
}

static int16_t engine_samples[480];
static const struct sound_clip engine_clip = {"engine", engine_samples, 480, 0, NULL};

static struct sound_mixer *engine_mixer(void) {
  static struct sound_mixer mixer;
  memset(&mixer, 0, sizeof mixer);
  for (int i = 0; i < 480; i++) engine_samples[i] = (int16_t)(10000 * sin(2 * M_PI * i / 480));
  sound_engine_use(&mixer.engine, &engine_clip, &engine_clip, &engine_clip);
  return &mixer;
}

static int render_loudest(struct sound_mixer *mixer, uint32_t frames, int *biggest_jump) {
  int loudest = 0;
  while (frames > 0) {
    const uint32_t count = frames < 4096 ? frames : 4096;
    sound_mixer_render(mixer, out, count);
    for (uint32_t i = 0; i < count; i++) {
      if (abs(out[i * 2]) > loudest) loudest = abs(out[i * 2]);
      const int jump = i ? abs(out[i * 2] - out[(i - 1) * 2]) : 0;
      if (biggest_jump && jump > *biggest_jump) *biggest_jump = jump;
    }
    frames -= count;
  }
  return loudest;
}

static void test_engine(void) {
  struct sound_mixer *mixer = engine_mixer();
  const struct sound_engine_drive cruise = {1.0f, 0.5f, 0.0f};
  sound_engine_drive(&mixer->engine, &cruise);
  expect(sound_mixer_active(mixer), "a driven engine makes the mixer active");
  int biggest_jump = 0;
  render_loudest(mixer, 4800, &biggest_jump);
  const int steady = render_loudest(mixer, 2400, &biggest_jump);
  expect(steady > 500 && steady < 4000, "the engine sits well under full scale");
  expect(biggest_jump < 300, "the engine loop and its fade-in never click");
  const struct sound_engine_drive braking = {0.7f, 0.1f, 1.0f};
  sound_engine_drive(&mixer->engine, &braking);
  expect(render_loudest(mixer, 4800, NULL) > steady, "the brake adds the squeal on top");
  const struct sound_engine_drive off = {0};
  sound_engine_drive(&mixer->engine, &off);
  biggest_jump = 0;
  render_loudest(mixer, 9600, &biggest_jump);
  expect(biggest_jump < 300, "the engine fades out without a click");
  expect(render_loudest(mixer, 480, NULL) == 0 && !sound_mixer_active(mixer),
    "a stopped engine falls silent and frees the device");
  mixer = engine_mixer();
  sound_engine_drive(&mixer->engine, &cruise);
  render_loudest(mixer, SOUND_ENGINE_TIMEOUT_FRAMES + 9600, NULL);
  expect(!sound_mixer_active(mixer), "the engine stops on its own when updates stop");
  mixer = engine_mixer();
  sound_engine_drive(&mixer->engine, &cruise);
  render_loudest(mixer, 2400, NULL);
  sound_mixer_silence_voices(mixer);
  expect(!sound_mixer_active(mixer) && render_loudest(mixer, 256, NULL) == 0,
    "a sound hold silences the engine at once");
  sound_engine_drive(&mixer->engine, &cruise);
  expect(sound_mixer_active(mixer), "the engine keeps its loops after a hold");
  struct sound_mixer bare = {0};
  sound_engine_drive(&bare.engine, &cruise);
  expect(!sound_mixer_active(&bare), "an engine with no loops stays quiet");
}

int main(void) {
  test_ring();
  test_step();
  test_constant_stream();
  test_upsampling();
  test_recovery_limit();
  test_underrun_fades();
  test_pause_and_detach();
  test_ceiling_drop();
  test_voices();
  test_pack_voices();
  test_pack_tail();
  test_adpcm_voice();
  test_engine();
  simulate(48000, 0, "48 kHz stream stays steady");
  simulate(48000, 2000, "fast producer stays steady");
  simulate(48000, -2000, "slow producer stays steady");
  simulate(44100, 500, "44.1 kHz stream stays steady");
  if (failures) {
    printf("sound_mix_test: %d failures\n", failures);
    return 1;
  }
  printf("sound_mix_test: ok\n");
  return 0;
}
