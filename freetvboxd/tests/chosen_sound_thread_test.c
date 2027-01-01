#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "chosen_sound.h"
#include "maker_library.h"
#include "mosaic_parts.h"
#include "second_picture.h"

int NEXUS_AudioDecoder_Start(void *decoder, const void *settings);

#define MOVES 1000
#define MAKERS_REST_US 20
#define MAKERS_CHANNEL 7
#define FIRST_CHANNEL 100
#define SLOTS 65536
#define STOPPED 7

static int is_open[SLOTS];
static int next_channel = FIRST_CHANNEL;
static int ends;
static int starts_on_a_closed_channel;
static int starts_of_the_maker;
static int makers_call;
static uint32_t pcm_active = 1;
static struct tile tiles[PIP_PICTURES] = {{.started = 1},
  {.spec = {.audio_pid = 201, .audio_codec = 5, .band = 1}, .stc_channel = tiles}};

static void *start_like_the_maker(void *argument);
static int stop_with_no_sound(void);
static int real_start(void *decoder, const void *settings);

int main(void) {
  __atomic_store_n(&is_open[MAKERS_CHANNEL], 1, __ATOMIC_RELEASE);
  int stopped = 0;
  pthread_t maker;
  pthread_create(&maker, NULL, start_like_the_maker, NULL);
  for (int i = 0; i < MOVES; i++) {
    chosen_sound_to_picture(SECOND_PICTURE);
    if (i % 5 == 0) chosen_sound_plays_through(stop_with_no_sound, &stopped);
    if (i % 3 == 0) chosen_sound_rest();
    if (i % 2) chosen_sound_to_maker();
    else chosen_sound_give_back();
  }
  __atomic_store_n(&ends, 1, __ATOMIC_RELEASE);
  pthread_join(maker, NULL);
  const int right_stop = stopped == STOPPED && __atomic_load_n(&pcm_active, __ATOMIC_ACQUIRE);
  if (starts_on_a_closed_channel || !starts_of_the_maker || !right_stop) {
    printf("FAIL closed=%d starts=%d\n", starts_on_a_closed_channel, starts_of_the_maker);
    return 1;
  }
  puts("chosen_sound_thread_test OK");
  return 0;
}

static void *start_like_the_maker(void *argument) {
  (void)argument;
  const uint32_t settings[256] = {MAKERS_CHANNEL, 7, 3};
  while (!__atomic_load_n(&ends, __ATOMIC_ACQUIRE)) {
    NEXUS_AudioDecoder_Start(tiles, settings);
    usleep(MAKERS_REST_US);
  }
  return NULL;
}

static int real_start(void *decoder, const void *settings) {
  (void)decoder;
  uint32_t words[3];
  memcpy(words, settings, sizeof words);
  if (words[0] == MAKERS_CHANNEL) __atomic_add_fetch(&starts_of_the_maker, 1, __ATOMIC_RELAXED);
  for (int looks = 0; looks < 3; looks++) {
    const int open = __atomic_load_n(&is_open[words[0] % SLOTS], __ATOMIC_ACQUIRE);
    if (!open) __atomic_add_fetch(&starts_on_a_closed_channel, 1, __ATOMIC_RELAXED);
    if (looks == 1 && words[0] != MAKERS_CHANNEL) usleep(1);
  }
  return 0;
}

void *pretend_dlsym(void *library, const char *name) {
  (void)library;
  return strcmp(name, "NEXUS_AudioDecoder_Start") ? NULL : (void *)real_start;
}

struct tile *mosaic_part(int index) {
  return &tiles[index];
}

void *mosaic_open_pid_channel(uint32_t band, unsigned pid) {
  (void)band;
  (void)pid;
  const int channel = next_channel++;
  __atomic_store_n(&is_open[channel % SLOTS], 1, __ATOMIC_RELEASE);
  return (void *)(uintptr_t)channel;
}

void NEXUS_PidChannel_Close(void *channel) {
  __atomic_store_n(&is_open[(uintptr_t)channel % SLOTS], 0, __ATOMIC_RELEASE);
}

void *maker_handle(enum maker_place place) {
  return place == MAKER_AUDIO_DECODER || place == MAKER_SYNC_CHANNEL ? tiles : NULL;
}

uint32_t maker_word(enum maker_place place) {
  return place == MAKER_PCM_ACTIVE ? __atomic_load_n(&pcm_active, __ATOMIC_ACQUIRE) : 0;
}

int maker_put_word(enum maker_place place, uint32_t value) {
  if (place == MAKER_PCM_ACTIVE) __atomic_store_n(&pcm_active, value, __ATOMIC_RELEASE);
  return 0;
}

static int stop_with_no_sound(void) {
  return maker_word(MAKER_PCM_ACTIVE) ? 1 : STOPPED;
}

uint32_t maker_word_at(enum maker_place place, int index) {
  if (place != MAKER_AUDIO_START) return 0;
  return index == 0 ? MAKERS_CHANNEL : 7;
}

int ys_set_audio_output(void) {
  makers_call++;
  const uint32_t settings[256] = {MAKERS_CHANNEL, 7, 3};
  return NEXUS_AudioDecoder_Start(tiles, settings);
}

int ys_changeto_brcm_audiocodec(int codec) { return codec + 1; }
int ys_gpio78_mute_control(int mute) { return mute; }
int ys_set_audio_all_change(void) { return 0; }
int ys_set_mpeg_info(void *information) { return information == NULL; }
int NEXUS_AudioDecoder_GetStatus(void *decoder, void *status) { return !decoder || !status; }
void NEXUS_AudioDecoder_GetDefaultStartSettings(void *settings) { memset(settings, 0, 36); }
void NEXUS_SyncChannel_GetSettings(void *sync, void *settings) { memset(settings, sync == NULL, 12); }
int NEXUS_SyncChannel_SetSettings(void *sync, const void *settings) { return !sync || !settings; }
void mosaic_wire_sound_for(int index) { (void)index; ys_set_audio_output(); }
void mosaic_stop_sound_decoders(void) { }
int mosaic_sound_decoder_runs(void *decoder) { return decoder != NULL; }
void volume_apply(void) { }
