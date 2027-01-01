#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include "chosen_sound.h"
#include "maker_library.h"
#include "mosaic_parts.h"
#include "pip_log.h"
#include "second_picture.h"
#include "volume.h"

typedef int (*start_sound_fn)(void *decoder, const void *settings);

int NEXUS_AudioDecoder_Start(void *decoder, const void *settings);
int NEXUS_AudioDecoder_GetStatus(void *decoder, void *status);
void NEXUS_AudioDecoder_GetDefaultStartSettings(void *settings);
void NEXUS_PidChannel_Close(void *pid_channel);
void NEXUS_SyncChannel_GetSettings(void *sync_channel, void *settings);
int NEXUS_SyncChannel_SetSettings(void *sync_channel, const void *settings);
int ys_changeto_brcm_audiocodec(int codec);
int ys_gpio78_mute_control(int mute);
int ys_set_audio_all_change(void);
int ys_set_audio_output(void);
int ys_set_mpeg_info(void *mpeg_info);

#define OPAQUE_BYTES MOSAIC_OPAQUE_BYTES
#define START_PID_CHANNEL 0x0
#define START_CODEC 0x4
#define START_STC_CHANNEL 0x8
#define MAKERS_START_WORDS 9
#define SYNC_SOUND_INPUT 0x4
#define SOUND_DECODERS 2
#define MPEG_INFO_ROOM 8192
#define MPEG_INFO_WORDS 370
#define STATUS_WORDS 1024
#define STATUS_FRAMES 4

enum start_rule {
  START_AS_ASKED,
  START_NOTHING,
  START_OURS,
};

static pthread_mutex_t rule_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t start_ended = PTHREAD_COND_INITIALIZER;
static int starts_of_ours;
static enum start_rule rule;
static int own_call;
static pthread_t own_caller;
static _Alignas(8) uint8_t own_start[OPAQUE_BYTES];

static int is_ours;
static void *channel;
static int chosen_picture;
static uint32_t wired_codec;
static uint32_t sync_sound[SOUND_DECODERS];
static int sync_kept;
static _Alignas(8) uint8_t makers_info[MPEG_INFO_ROOM];
static int info_kept;

static void forget_the_move(void);
static void forget_the_wiring(void);
static int start_ours(int picture);
static int own_start_settings(int picture, uint8_t *settings);
static int makers_start_settings(uint8_t *settings);
static void stop_sound(void);
static void put_sync_sound(int in_sync);
static int wire_for(uint32_t codec, int picture, int makers);
static void keep_makers_info(void);
static int start_decoders(const uint8_t *settings);
static int start_by_us(void *decoder, const uint8_t *settings);
static int decoder_wanted(int index);
static void *sound_decoder(int index);
static void set_rule(enum start_rule wanted, const uint8_t *settings);

int chosen_sound_to_picture(int picture) {
  is_ours = 1;
  chosen_picture = picture;
  set_rule(START_NOTHING, NULL);
  stop_sound();
  const int rc = start_ours(picture);
  pip_say("SOUND TILE=%d PID=%u RC=%d CODEC=%u", picture,
    mosaic_part(picture)->spec.audio_pid, rc, wired_codec);
  return rc;
}

int chosen_sound_to_maker(void) {
  if (!is_ours) return 0;
  _Alignas(8) uint8_t settings[OPAQUE_BYTES] = {0};
  const int unknown = makers_start_settings(settings);
  set_rule(START_NOTHING, NULL);
  stop_sound();
  put_sync_sound(1);
  const uint32_t codec = mosaic_read_word(settings, START_CODEC);
  const int wired = unknown ? 0 : wire_for(codec, MAKERS_PICTURE, 1);
  const int rc = unknown ? CHOSEN_SOUND_NONE : start_decoders(settings);
  forget_the_move();
  pip_say("SOUND TILE=%d RC=%d CODEC=%u WIRED=%d", MAKERS_PICTURE, rc, codec, wired);
  return rc;
}

void chosen_sound_rest(void) {
  if (!is_ours) return;
  set_rule(START_NOTHING, NULL);
  stop_sound();
}

void chosen_sound_give_back(void) {
  if (is_ours) {
    set_rule(START_NOTHING, NULL);
    stop_sound();
    put_sync_sound(1);
  }
  forget_the_move();
}

void chosen_sound_let_maker_stop(void) {
  if (is_ours) set_rule(START_NOTHING, NULL);
}

void chosen_sound_maker_stopped(int comes_again) {
  if (!is_ours) return;
  stop_sound();
  forget_the_wiring();
  if (!comes_again) forget_the_move();
}

void chosen_sound_take_over(void) {
  is_ours = 1;
  set_rule(START_NOTHING, NULL);
  stop_sound();
  forget_the_wiring();
}

void chosen_sound_plays_through(int (*maker_stop)(void), int *stopped) {
  const uint32_t pcm = maker_word(MAKER_PCM_ACTIVE);
  const uint32_t passthrough = maker_word(MAKER_PASSTHROUGH_ACTIVE);
  maker_put_word(MAKER_PCM_ACTIVE, 0);
  maker_put_word(MAKER_PASSTHROUGH_ACTIVE, 0);
  *stopped = maker_stop();
  maker_put_word(MAKER_PCM_ACTIVE, pcm);
  maker_put_word(MAKER_PASSTHROUGH_ACTIVE, passthrough);
  sync_kept = 0;
  info_kept = 0;
}

int chosen_sound_plays(int picture) {
  return is_ours && channel && chosen_picture == picture;
}

int chosen_sound_rests(void) {
  return is_ours && !channel;
}

int chosen_sound_lost(void) {
  if (!is_ours || !channel) return 0;
  for (int i = 0; i < SOUND_DECODERS; i++) {
    if (decoder_wanted(i) && !mosaic_sound_decoder_runs(sound_decoder(i))) return 1;
  }
  return 0;
}

int chosen_sound_is_ours(void) {
  return is_ours;
}

uint32_t chosen_sound_frames(void) {
  uint32_t status[STATUS_WORDS] = {0};
  void *decoder = sound_decoder(decoder_wanted(0) ? 0 : 1);
  if (!decoder || NEXUS_AudioDecoder_GetStatus(decoder, status)) return 0;
  return status[STATUS_FRAMES];
}

int NEXUS_AudioDecoder_Start(void *decoder, const void *settings) {
  static start_sound_fn real_start;
  start_sound_fn start = __atomic_load_n(&real_start, __ATOMIC_ACQUIRE);
  if (!start) {
    *(void **)&start = dlsym(RTLD_NEXT, "NEXUS_AudioDecoder_Start");
    if (!start) return -1;
    __atomic_store_n(&real_start, start, __ATOMIC_RELEASE);
  }
  _Alignas(8) uint8_t ours[OPAQUE_BYTES];
  pthread_mutex_lock(&rule_lock);
  const int by_us = own_call && pthread_equal(own_caller, pthread_self());
  const enum start_rule now = by_us ? START_AS_ASKED : rule;
  if (now == START_OURS) memcpy(ours, own_start, sizeof ours);
  starts_of_ours += now == START_OURS;
  pthread_mutex_unlock(&rule_lock);
  if (now == START_NOTHING) return 0;
  if (now == START_AS_ASKED) return start(decoder, settings);
  const int rc = start(decoder, ours);
  pthread_mutex_lock(&rule_lock);
  starts_of_ours--;
  pthread_cond_broadcast(&start_ended);
  pthread_mutex_unlock(&rule_lock);
  return rc;
}

static void forget_the_move(void) {
  set_rule(START_AS_ASKED, NULL);
  is_ours = 0;
  forget_the_wiring();
}

static void forget_the_wiring(void) {
  wired_codec = 0;
  sync_kept = 0;
  info_kept = 0;
}

static int start_ours(int picture) {
  _Alignas(8) uint8_t settings[OPAQUE_BYTES] = {0};
  if (own_start_settings(picture, settings)) return CHOSEN_SOUND_NONE;
  put_sync_sound(0);
  wire_for(mosaic_read_word(settings, START_CODEC), picture, 0);
  const int rc = start_decoders(settings);
  if (!rc) set_rule(START_OURS, settings);
  return rc;
}

static int own_start_settings(int picture, uint8_t *settings) {
  const struct tile *chosen = mosaic_part(picture);
  if (!chosen->spec.audio_pid || !chosen->spec.audio_codec || !chosen->stc_channel) return 1;
  channel = mosaic_open_pid_channel(chosen->spec.band, chosen->spec.audio_pid);
  if (!channel) return 1;
  NEXUS_AudioDecoder_GetDefaultStartSettings(settings);
  mosaic_put_word(settings, START_PID_CHANNEL, (uint32_t)(uintptr_t)channel);
  mosaic_put_word(settings, START_CODEC,
    (uint32_t)ys_changeto_brcm_audiocodec((int)chosen->spec.audio_codec));
  mosaic_put_word(settings, START_STC_CHANNEL, (uint32_t)(uintptr_t)chosen->stc_channel);
  return 0;
}

static int makers_start_settings(uint8_t *settings) {
  for (int i = 0; i < MAKERS_START_WORDS; i++) {
    mosaic_put_word(settings, i * (int)sizeof(uint32_t), maker_word_at(MAKER_AUDIO_START, i));
  }
  return !mosaic_read_word(settings, START_PID_CHANNEL);
}

static void stop_sound(void) {
  if (!wired_codec) wired_codec = maker_word_at(MAKER_AUDIO_START, START_CODEC / 4);
  mosaic_stop_sound_decoders();
  if (channel) NEXUS_PidChannel_Close(channel);
  channel = NULL;
}

static void put_sync_sound(int in_sync) {
  void *sync_channel = maker_handle(MAKER_SYNC_CHANNEL);
  if (!sync_channel || (in_sync && !sync_kept)) return;
  _Alignas(8) uint8_t settings[OPAQUE_BYTES] = {0};
  NEXUS_SyncChannel_GetSettings(sync_channel, settings);
  if (!sync_kept) memcpy(sync_sound, settings + SYNC_SOUND_INPUT, sizeof sync_sound);
  sync_kept = 1;
  if (in_sync) memcpy(settings + SYNC_SOUND_INPUT, sync_sound, sizeof sync_sound);
  else memset(settings + SYNC_SOUND_INPUT, 0, sizeof sync_sound);
  pip_say("SYNC_SOUND IN=%d RC=%d", in_sync,
    NEXUS_SyncChannel_SetSettings(sync_channel, settings));
}

static int wire_for(uint32_t codec, int picture, int makers) {
  if (codec == wired_codec) return 0;
  pip_step("WIRE_SOUND FROM=%u TO=%u MAKERS=%d", wired_codec, codec, makers);
  keep_makers_info();
  if (makers) {
    ys_set_mpeg_info(makers_info);
    ys_set_audio_all_change();
    ys_set_audio_output();
  } else {
    mosaic_wire_sound_for(picture);
  }
  wired_codec = codec;
  put_sync_sound(makers);
  return 1;
}

static void keep_makers_info(void) {
  if (info_kept) return;
  for (int i = 0; i < MPEG_INFO_WORDS; i++) {
    mosaic_put_word(makers_info, i * (int)sizeof(uint32_t), maker_word_at(MAKER_MPEG_INFO, i));
  }
  info_kept = 1;
}

static int start_decoders(const uint8_t *settings) {
  pip_step("START_AUDIO");
  int rc = 0;
  for (int i = 0; !rc && i < SOUND_DECODERS; i++) {
    void *decoder = decoder_wanted(i) ? sound_decoder(i) : NULL;
    if (decoder) rc = start_by_us(decoder, settings);
  }
  if (rc) return rc;
  ys_gpio78_mute_control(0);
  volume_apply();
  return 0;
}

static int start_by_us(void *decoder, const uint8_t *settings) {
  pthread_mutex_lock(&rule_lock);
  own_call = 1;
  own_caller = pthread_self();
  pthread_mutex_unlock(&rule_lock);
  const int rc = NEXUS_AudioDecoder_Start(decoder, settings);
  pthread_mutex_lock(&rule_lock);
  own_call = 0;
  pthread_mutex_unlock(&rule_lock);
  return rc == CHOSEN_SOUND_NONE ? -CHOSEN_SOUND_NONE : rc;
}

static int decoder_wanted(int index) {
  const uint32_t passthrough = maker_word(MAKER_PASSTHROUGH_ACTIVE);
  return index ? passthrough != 0 : maker_word(MAKER_PCM_ACTIVE) || !passthrough;
}

static void *sound_decoder(int index) {
  return maker_handle(index ? MAKER_PASSTHROUGH_DECODER : MAKER_AUDIO_DECODER);
}

static void set_rule(enum start_rule wanted, const uint8_t *settings) {
  pthread_mutex_lock(&rule_lock);
  while (starts_of_ours) pthread_cond_wait(&start_ended, &rule_lock);
  rule = wanted;
  if (settings) memcpy(own_start, settings, sizeof own_start);
  pthread_mutex_unlock(&rule_lock);
}
