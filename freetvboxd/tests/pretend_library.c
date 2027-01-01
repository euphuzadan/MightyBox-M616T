#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "maker_library.h"
#include "mosaic.h"
#include "nexus_sizes.h"
#include "player.h"
#include "pretend_library.h"

int NEXUS_VideoDecoder_SetSettings(void *decoder, const void *settings);
int NEXUS_VideoWindow_AddInput(void *window, void *input);
int NEXUS_AudioDecoder_Start(void *decoder, const void *settings);
int NEXUS_VideoDecoder_Start(void *decoder, const void *settings);
void NEXUS_AudioDecoder_Stop(void *decoder);
int ymm_decoder_videoDecoderOpen(int index);
int ys_set_audio_output(void);

#define SETTINGS_BYTES 216
#define THINGS 64
#define FIRST_HANDLE 0x41000
#define HANDLE_STEP 0x100
#define TRACE_BYTES 65536
#define MAX_WIDTH 200
#define ALLOWS_MVC 187
#define FOUR_K 3840
#define HD_WIDTH 1920
#define NO_MEMORY 4
#define WIDE_REFUSED 8
#define ALREADY_STARTED 2
#define INFO_WORDS 370
#define INFO_VIDEO_PID 8
#define INFO_AUDIO_PID 60
#define INFO_AUDIO_CODEC 124
#define PICTURE_COMES_MS 1500
#define PICTURE_MS 40
#define SHAKE_IS_OVER_MS 60000
#define SOUND_COMES_MS 150
#define SOUND_FRAME_MS 32
#define STATUS_PTS 19
#define STATUS_DECODED 29
#define STATUS_DISPLAYED 30
#define STATUS_FRAMES 4
#define SYNC_WORDS 3
#define SOUND_DECODERS 2
#define INFO_VIDEO_CODEC 24
#define WINDOW_VISIBLE 0x28
#define WINDOW_ZORDER 0x2c

enum thing_kind {
  NOTHING,
  DECODER,
  WINDOW,
  PID_CHANNEL,
  CLOCK,
  FIXED,
};

struct thing {
  enum thing_kind kind;
  const char *name;
  int running;
  int connections;
  int number;
  int holds_4k;
  int stopped_picture;
  int64_t started_ms;
  uint32_t input;
  uint32_t band;
  uint32_t channel;
  uint32_t clock;
  uint32_t codec;
  uint8_t settings[SETTINGS_BYTES];
};

static struct thing things[THINGS];
static uint32_t places[MAKER_PLACE_COUNT];
static uint32_t makers_sound[9];
static uint32_t makers_info[INFO_WORDS];
static uint32_t sync_inputs[SYNC_WORDS];
static uint32_t wired_codec;
static int maker_plays;
static unsigned rules = LIBRARY_EVERY_RULE;
static int refuse_after[LIBRARY_CALLS];
static int shown_system = LIBRARY_1080P50;
static int no_sound;
static int sound_was_refused;
static int hides_second;
static int main_comes_ms = 300;
static int gate_is_open;
static int outputs_are_muted;
static int64_t shake_from_ms = 1900;
static int64_t shake_to_ms = 2700;
static int64_t makers_start_ms = -SHAKE_IS_OVER_MS;
static struct library_sight seen;
static int cover_is_drawn;
static char trace[TRACE_BYTES];

static int refuses(enum library_call call);
static int has_rule(enum library_rule rule);
static uint32_t add(enum thing_kind kind, const char *name, int number);
static struct thing *thing_of(void *handle);
static void *handle_of(uint32_t handle);
static void drop(void *handle, enum thing_kind kind);
static void drop_channel(uint32_t handle);
static int width_of(const struct thing *decoder);
static int is_wide(const struct thing *decoder);
static int other_connected(const struct thing *decoder, int holds_4k);
static void note_see_through(void);
static void switch_off_when_alone(struct thing *decoder);
static uint32_t frames_of(const struct thing *decoder);
static uint32_t frames_until(const struct thing *decoder, int64_t at_ms);
static int is_shaken(const struct thing *decoder);
static void put_status(const struct thing *decoder, uint32_t *words);
static const struct thing *decoder_in(uint32_t window);
static int pid_in(uint32_t window);
static void look_at_window(uint32_t window, int at, struct library_sight *sight);
static int sound_decoders(void *found[SOUND_DECODERS]);
static int second_runs(void);
static void wire(void);
static void fault(const char *what);
static void note(const char *format, ...) __attribute__((format(printf, 1, 2)));
static int real_set_settings(void *decoder, const void *settings);
static int real_video_start(void *decoder, const void *settings);
static int real_sound_start(void *decoder, const void *settings);

void library_begin(void) {
  memset(things, 0, sizeof things);
  memset(places, 0, sizeof places);
  memset(refuse_after, 0, sizeof refuse_after);
  memset(&seen, 0, sizeof seen);
  places[MAKER_WINDOW] = add(WINDOW, "large", 0);
  places[MAKER_DISPLAY] = add(FIXED, "display", 0);
  places[MAKER_AUDIO_DECODER] = add(FIXED, "sound", 0);
  places[MAKER_SYNC_CHANNEL] = add(FIXED, "sync", 0);
  places[MAKER_CLOCK] = add(FIXED, "clock of the maker", 0);
  places[MAKER_PCM_ACTIVE] = 1;
  ymm_decoder_videoDecoderOpen(0);
  library_forget_trace();
}

void library_cover_is_drawn(int on) {
  __atomic_store_n(&cover_is_drawn, on, __ATOMIC_RELEASE);
}

void library_rules(unsigned wanted) {
  rules = wanted;
}

void library_refuse(enum library_call call, int after) {
  refuse_after[call] = after;
}

void library_shows(int tv_system) {
  shown_system = tv_system;
}

void library_silence(int on) {
  no_sound = on;
}

void library_stop_picture(int second) {
  for (int i = 1; i < THINGS; i++) {
    if (things[i].kind != DECODER) continue;
    if (second == !strcmp(things[i].name, "second")) things[i].stopped_picture = 1;
  }
}

void library_hide_second(int on) {
  hides_second = on;
}

void library_shake_second(int from_ms, int to_ms) {
  shake_from_ms = from_ms;
  shake_to_ms = to_ms;
}

void library_main_comes_after(int milliseconds) {
  main_comes_ms = milliseconds;
}

int library_small_picture_stands(void) {
  for (int i = 1; i < THINGS; i++) {
    if (things[i].kind != WINDOW || strcmp(things[i].name, "corner")) continue;
    const struct thing *decoder = decoder_in(FIRST_HANDLE + (uint32_t)i * HANDLE_STEP);
    return decoder && is_shaken(decoder) && pretend_now_ms() < makers_start_ms + shake_to_ms;
  }
  return 0;
}

void library_two_sound_decoders(void) {
  places[MAKER_PASSTHROUGH_DECODER] = add(FIXED, "passthrough", 0);
  places[MAKER_PASSTHROUGH_ACTIVE] = 1;
}

static int sound_decoders(void *found[SOUND_DECODERS]) {
  int count = 0;
  if (places[MAKER_PCM_ACTIVE]) found[count++] = handle_of(places[MAKER_AUDIO_DECODER]);
  if (places[MAKER_PASSTHROUGH_ACTIVE]) {
    found[count++] = handle_of(places[MAKER_PASSTHROUGH_DECODER]);
  }
  return count;
}

void library_new_tv(void) {
  if (maker_plays) wire();
}

void library_look(struct library_sight *sight) {
  *sight = seen;
  for (int i = 1; i < THINGS; i++) {
    const struct thing *thing = &things[i];
    sight->decoders += thing->kind == DECODER;
    sight->windows += thing->kind == WINDOW;
    sight->channels += thing->kind == PID_CHANNEL;
    sight->clocks += thing->kind == CLOCK;
    if (thing->kind != DECODER) continue;
    const int goes_on = thing->running && thing->connections > 0;
    if (!strcmp(thing->name, "tile")) sight->tiles++;
    if (!strcmp(thing->name, "second")) sight->second = 1, sight->second_goes_on = goes_on;
    if (!strcmp(thing->name, "main")) sight->main_goes_on = goes_on;
    if (!strcmp(thing->name, "main")) sight->main_width = width_of(thing);
  }
  sight->large_pid = pid_in(places[MAKER_WINDOW]);
  look_at_window(places[MAKER_WINDOW], 0, sight);
  for (int i = 1; i < THINGS; i++) {
    if (things[i].kind != WINDOW || strcmp(things[i].name, "corner")) continue;
    const uint32_t corner = FIRST_HANDLE + (uint32_t)i * HANDLE_STEP;
    sight->corner_pid = pid_in(corner);
    look_at_window(corner, 1, sight);
    uint32_t zorder;
    memcpy(sight->corner_rect, things[i].settings, sizeof sight->corner_rect);
    memcpy(&zorder, things[i].settings + WINDOW_ZORDER, sizeof zorder);
    sight->corner_on_top = things[i].settings[WINDOW_VISIBLE] == 1 && zorder == 1;
  }
  sight->pids[0] = sight->large_pid;
  sight->pids[1] = sight->corner_pid;
  for (int i = 1, tile = 0; sight->tiles && i < THINGS && tile < 2; i++) {
    if (things[i].kind != DECODER || !things[i].running) continue;
    sight->pids[tile++] = thing_of(handle_of(things[i].channel))->number;
  }
  void *sounds[SOUND_DECODERS];
  const int count = sound_decoders(sounds);
  sight->sound_wired = 1;
  sight->muted = !gate_is_open || outputs_are_muted;
  sight->sync_is_whole = sync_inputs[0] && sync_inputs[1] && sync_inputs[2];
  for (int i = 0; i < count; i++) {
    const struct thing *sound = thing_of(sounds[i]);
    const int pid = sound->running ? thing_of(handle_of(sound->channel))->number : 0;
    if (i && pid != sight->sound_pid) sight->sound_pid = -1;
    else sight->sound_pid = pid;
    sight->sound_wired &= sound->running && sound->codec == wired_codec;
  }
}

static void look_at_window(uint32_t window, int at, struct library_sight *sight) {
  const struct thing *decoder = decoder_in(window);
  if (!decoder || !decoder->running) return;
  sight->bands[at] = (int)thing_of(handle_of(decoder->channel))->band;
  sight->codecs[at] = decoder->codec;
}

const char *library_trace(void) {
  return trace;
}

void library_forget_trace(void) {
  trace[0] = 0;
}

void library_play_start(uint32_t band, const void *information) {
  const char *bytes = information;
  uint16_t pids[2];
  memcpy(&pids[0], bytes + INFO_VIDEO_PID, sizeof pids[0]);
  memcpy(&pids[1], bytes + INFO_AUDIO_PID, sizeof pids[1]);
  note("play_start %u", pids[0]);
  if (!places[MAKER_VIDEO_DECODER]) fault("live TV starts with no decoder");
  if (maker_plays) fault("live TV starts twice");
  if (second_runs()) fault("the maker starts the main decoder beside decoder 1");
  seen.makers_starts++;
  makers_start_ms = pretend_now_ms();
  outputs_are_muted = 0;
  maker_plays = 1;
  memcpy(makers_info, bytes, sizeof makers_info);
  makers_sound[0] = add(FIXED, "sound channel of the maker", pids[1]);
  memcpy(&makers_sound[1], bytes + INFO_AUDIO_CODEC, sizeof makers_sound[1]);
  makers_sound[1] += 1;
  makers_sound[2] = places[MAKER_CLOCK];
  thing_of(handle_of(places[MAKER_VIDEO_DECODER]))->channel = 0;
  const uint32_t inputs[SYNC_WORDS] = {5, 6, 7};
  memcpy(sync_inputs, inputs, sizeof inputs);
  if (pids[0]) {
    uint32_t start[4] = {add(FIXED, "channel of the maker", pids[0]), 0, 0, 0};
    memcpy(&start[2], bytes + INFO_VIDEO_CODEC, sizeof start[2]);
    thing_of(handle_of(start[0]))->band = band;
    NEXUS_VideoDecoder_Start(handle_of(places[MAKER_VIDEO_DECODER]), start);
  }
  wire();
}

void library_play_stop(void) {
  if (!maker_plays) return;
  note("play_stop");
  outputs_are_muted = 1;
  gate_is_open = 0;
  struct thing *decoder = thing_of(handle_of(places[MAKER_VIDEO_DECODER]));
  decoder->running = 0;
  void *sounds[SOUND_DECODERS];
  const int count = sound_decoders(sounds);
  for (int i = 0; maker_plays && i < count; i++) NEXUS_AudioDecoder_Stop(sounds[i]);
  if (maker_plays) memset(sync_inputs, 0, sizeof sync_inputs);
  if (maker_plays) drop_channel(decoder->channel);
  if (maker_plays) drop_channel(makers_sound[0]);
  decoder->channel = 0;
  memset(makers_sound, 0, sizeof makers_sound);
  maker_plays = 0;
}

int ys_gpio78_mute_control(int mute) {
  gate_is_open = !mute;
  return 0;
}

void volume_apply(void) {
  outputs_are_muted = 0;
}

int ymm_decoder_videoDecoderOpen(int index) {
  (void)index;
  if (places[MAKER_VIDEO_DECODER]) fault("the main decoder opens twice");
  places[MAKER_VIDEO_DECODER] = add(DECODER, "main", 0);
  seen.main_openings++;
  void *decoder = handle_of(places[MAKER_VIDEO_DECODER]);
  uint8_t settings[SETTINGS_BYTES];
  memcpy(settings, thing_of(decoder)->settings, sizeof settings);
  const uint32_t size[2] = {FOUR_K, 2160};
  memcpy(settings + MAX_WIDTH, size, sizeof size);
  NEXUS_VideoDecoder_SetSettings(decoder, settings);
  if (refuses(LIBRARY_HD_OPEN)) real_set_settings(decoder, settings);
  return NEXUS_VideoWindow_AddInput(handle_of(places[MAKER_WINDOW]), decoder);
}

int ymm_decoder_videoDecoderClose(int index) {
  (void)index;
  if (maker_plays) fault("the main decoder closes while live TV runs");
  struct thing *large = thing_of(handle_of(places[MAKER_WINDOW]));
  if (large->input && large->input != places[MAKER_VIDEO_DECODER]) fault("the large window has another picture");
  large->input = 0;
  drop(handle_of(places[MAKER_VIDEO_DECODER]), DECODER);
  places[MAKER_VIDEO_DECODER] = 0;
  return 0;
}

int yhw_vout_getTVSystem(int *hd_system, int *sd_system) {
  *hd_system = shown_system;
  *sd_system = 0;
  return 0;
}

void *maker_handle(enum maker_place place) {
  return handle_of(places[place]);
}

uint32_t maker_word(enum maker_place place) {
  return places[place];
}

uint32_t maker_word_at(enum maker_place place, int index) {
  if (place == MAKER_AUDIO_START) return makers_sound[index];
  return place == MAKER_MPEG_INFO ? makers_info[index] : 0;
}

int maker_put_word(enum maker_place place, uint32_t value) {
  places[place] = value;
  return 0;
}

int maker_can(enum maker_feature feature) {
  (void)feature;
  return 1;
}

int maker_decoder_places(uint32_t found[2]) {
  found[0] = found[1] = 0;
  return 0;
}

const char *maker_place_name(enum maker_place place) {
  (void)place;
  return "place";
}

const struct maker_library_facts *maker_library_read(void) {
  static const struct maker_library_facts facts = {.places.mpeg = {.video_count = 4,
    .video_pid = INFO_VIDEO_PID, .video_codec = 24, .audio_count = 56,
    .audio_pid = INFO_AUDIO_PID, .audio_codec = INFO_AUDIO_CODEC, .pcr_pid = 1444}};
  return &facts;
}

int nexus_size_fits(enum nexus_size size, void *handle) {
  (void)size;
  (void)handle;
  return 1;
}

size_t nexus_size_bytes(enum nexus_size size, void *handle) {
  (void)handle;
  return size == NEXUS_SIZE_VIDEO_DECODER ? SETTINGS_BYTES : size == NEXUS_SIZE_SOUND_OUTPUT ? 44
    : 12;
}

int ys_get_decoder_start(void) {
  return maker_plays;
}

int ys_changeto_brcm_audiocodec(int codec) {
  return codec + 1;
}

int ys_changeto_brcm_videocodec(int codec) {
  return codec;
}

int ys_set_mpeg_info(void *information) {
  memcpy(makers_info, information, sizeof makers_info);
  return 0;
}

int ys_set_audio_output(void) {
  wire();
  return 0;
}

static void wire(void) {
  memcpy(&wired_codec, (char *)makers_info + INFO_AUDIO_CODEC, sizeof wired_codec);
  wired_codec += 1;
  note("wire %u", wired_codec);
  if (!maker_plays) return;
  void *sounds[SOUND_DECODERS];
  const int count = sound_decoders(sounds);
  for (int i = 0; i < count; i++) {
    if (thing_of(sounds[i])->running) NEXUS_AudioDecoder_Stop(sounds[i]);
    NEXUS_AudioDecoder_Start(sounds[i], makers_sound);
  }
}

void NEXUS_VideoDecoder_GetDefaultOpenMosaicSettings(void *settings) {
  memset(settings, 0, 40);
}

void *NEXUS_VideoDecoder_OpenMosaic(unsigned parent, unsigned index, const void *settings) {
  (void)parent;
  if (places[MAKER_VIDEO_DECODER]) fault("a tile opens beside the main decoder");
  if (refuses(LIBRARY_OPEN_MOSAIC)) return NULL;
  void *decoder = handle_of(add(DECODER, "tile", 0));
  memcpy(thing_of(decoder)->settings + MAX_WIDTH, (const char *)settings + 0x20, 8);
  note("open_mosaic %u", index);
  return decoder;
}

void *NEXUS_VideoDecoder_Open(unsigned index, const void *settings) {
  (void)settings;
  if (refuses(LIBRARY_OPEN_SECOND)) return NULL;
  if (index != 1) fault("another decoder opens than decoder 1");
  note("open_second %u", index);
  seen.second_openings++;
  return handle_of(add(DECODER, "second", 0));
}

void NEXUS_VideoDecoder_Close(void *decoder) {
  if (thing_of(decoder)->running) fault("a decoder closes while it runs");
  for (int i = 1; i < THINGS; i++) {
    const uint32_t handle = (uint32_t)(uintptr_t)decoder;
    if (things[i].kind == WINDOW && things[i].input == handle) fault("a window loses its decoder");
  }
  drop(decoder, DECODER);
}

void NEXUS_VideoDecoder_GetSettings(void *decoder, void *settings) {
  memcpy(settings, thing_of(decoder)->settings, SETTINGS_BYTES);
}

static int real_set_settings(void *decoder, const void *settings) {
  memcpy(thing_of(decoder)->settings, settings, SETTINGS_BYTES);
  note("set_settings %s %d", thing_of(decoder)->name, width_of(thing_of(decoder)));
  return 0;
}

int NEXUS_VideoWindow_AddInput(void *window, void *input) {
  struct thing *decoder = thing_of(input);
  note("add_input %s to %s", decoder->name, thing_of(window)->name);
  int rc = thing_of(window)->input || refuses(LIBRARY_ADD_INPUT) ? WIDE_REFUSED : 0;
  const int wide = is_wide(decoder) || other_connected(decoder, 0) == 2;
  if (!rc && has_rule(LIBRARY_4K_RULE) && other_connected(decoder, 0) && wide) rc = WIDE_REFUSED;
  if (!rc && has_rule(LIBRARY_MEMORY_RULE) && other_connected(decoder, 1)) rc = NO_MEMORY;
  if (rc) {
    seen.refusals++;
    return rc;
  }
  if (!decoder->connections++) decoder->holds_4k |= is_wide(decoder);
  thing_of(window)->input = (uint32_t)(uintptr_t)input;
  return 0;
}

int NEXUS_VideoWindow_RemoveInput(void *window, void *input) {
  struct thing *decoder = thing_of(input);
  note("remove_input %s from %s", decoder->name, thing_of(window)->name);
  if (thing_of(window)->input != (uint32_t)(uintptr_t)input) return 2;
  thing_of(window)->input = 0;
  if (!strcmp(thing_of(window)->name, "corner")) note_see_through();
  decoder->connections--;
  switch_off_when_alone(decoder);
  return 0;
}

static void note_see_through(void) {
  const struct thing *large = decoder_in(places[MAKER_WINDOW]);
  if (!large || strcmp(large->name, "second") || !large->running) return;
  struct player_view view;
  player_read(&view);
  seen.see_through += view.pip.window_picture;
  seen.bare_corner += !__atomic_load_n(&cover_is_drawn, __ATOMIC_ACQUIRE);
}

static void switch_off_when_alone(struct thing *decoder) {
  const int stays = decoder->connections > 0 || strcmp(decoder->name, "second");
  if (stays || !decoder->running || !has_rule(LIBRARY_WINDOW_RULE)) return;
  decoder->running = 0;
  seen.second_switched_off++;
}

static int real_video_start(void *decoder, const void *settings) {
  if (!settings) return 0;
  struct thing *started = thing_of(decoder);
  const int is_second = !strcmp(started->name, "second");
  if (refuses(is_second ? LIBRARY_START_SECOND : LIBRARY_START_MAIN)) return NO_MEMORY;
  if (started->running) fault("a decoder starts twice");
  memcpy(&started->channel, settings, sizeof started->channel);
  memcpy(&started->codec, (const uint32_t *)settings + 2, sizeof started->codec);
  memcpy(&started->clock, (const uint32_t *)settings + 3, sizeof started->clock);
  started->running = 1;
  started->stopped_picture = 0;
  started->started_ms = pretend_now_ms();
  note("start %s %d", started->name, thing_of(handle_of(started->channel))->number);
  return 0;
}

void NEXUS_VideoDecoder_Stop(void *decoder) {
  thing_of(decoder)->running = 0;
  note("stop %s", thing_of(decoder)->name);
}

int NEXUS_VideoDecoder_GetStatus(void *decoder, void *status) {
  if (decoder == maker_handle(MAKER_VIDEO_DECODER)) library_main_status(status);
  put_status(thing_of(decoder), status);
  return 0;
}

static void put_status(const struct thing *decoder, uint32_t *words) {
  if (!strcmp(decoder->name, "main") && !decoder->running) return;
  const uint32_t frames = frames_of(decoder);
  words[0] = (uint32_t)decoder->running;
  words[1] = HD_WIDTH;
  words[2] = 1080;
  words[STATUS_DECODED] = frames;
  words[STATUS_DISPLAYED] = frames;
  words[STATUS_PTS] = frames ? library_live_pts() : 0;
  if (is_shaken(decoder) && pretend_now_ms() < makers_start_ms + shake_to_ms) {
    words[STATUS_PTS] = 78;
  }
  if (decoder->stopped_picture) words[STATUS_PTS] = 77;
}

static uint32_t frames_of(const struct thing *decoder) {
  if (!decoder->running || decoder->connections < 1) return 0;
  if (hides_second && !strcmp(decoder->name, "second")) return 0;
  const int64_t now_ms = pretend_now_ms();
  if (!is_shaken(decoder)) return frames_until(decoder, now_ms);
  const int64_t again_ms = now_ms - makers_start_ms - shake_to_ms;
  if (again_ms >= 0) return (uint32_t)(again_ms / PICTURE_MS) + 1;
  return frames_until(decoder, makers_start_ms + shake_from_ms);
}

static int is_shaken(const struct thing *decoder) {
  const int64_t from_ms = makers_start_ms + shake_from_ms;
  const int is_second = !strcmp(decoder->name, "second");
  const int had_begun = frames_until(decoder, from_ms) > 0;
  return is_second && had_begun && pretend_now_ms() >= from_ms;
}

static uint32_t frames_until(const struct thing *decoder, int64_t at_ms) {
  const int comes_ms = strcmp(decoder->name, "main") ? PICTURE_COMES_MS : main_comes_ms;
  const int64_t shown_ms = at_ms - decoder->started_ms - comes_ms;
  return shown_ms < 0 ? 0 : (uint32_t)(shown_ms / PICTURE_MS) + 1;
}

static int second_runs(void) {
  for (int i = 1; i < THINGS; i++) {
    if (things[i].kind == DECODER && !strcmp(things[i].name, "second")) return things[i].running;
  }
  return 0;
}

static int real_sound_start(void *decoder, const void *settings) {
  struct thing *sound = thing_of(decoder);
  sound_was_refused = refuses(LIBRARY_START_SOUND);
  if (sound_was_refused) return NO_MEMORY;
  if (sound->running && has_rule(LIBRARY_SOUND_RULE)) {
    seen.refusals++;
    return ALREADY_STARTED;
  }
  uint32_t words[3];
  memcpy(words, settings, sizeof words);
  sound->channel = words[0];
  sound->codec = words[1];
  sound->clock = words[2];
  sound->started_ms = pretend_now_ms();
  sound->running = 1;
  note("sound %d", thing_of(handle_of(words[0]))->number);
  thing_of(handle_of(words[2]));
  return 0;
}

void NEXUS_AudioDecoder_Stop(void *decoder) {
  if (!thing_of(decoder)->running && !sound_was_refused) fault("a sound decoder stops that does not run");
  thing_of(decoder)->running = 0;
  note("sound off");
}

int NEXUS_AudioDecoder_GetStatus(void *decoder, void *status) {
  const struct thing *sound = thing_of(decoder);
  const int64_t played_ms = pretend_now_ms() - sound->started_ms - SOUND_COMES_MS;
  const int plays = sound->running && !no_sound && played_ms >= 0;
  ((uint32_t *)status)[0] = (uint32_t)sound->running;
  if (!maker_plays && !sound->running) {
    ((uint32_t *)status)[STATUS_FRAMES] = (uint32_t)(pretend_now_ms() / SOUND_FRAME_MS);
    return 0;
  }
  ((uint32_t *)status)[STATUS_FRAMES] = plays ? (uint32_t)(played_ms / SOUND_FRAME_MS) + 1 : 0;
  return 0;
}

void *NEXUS_PidChannel_Open(unsigned band, unsigned pid, const void *settings) {
  (void)settings;
  void *channel = handle_of(add(PID_CHANNEL, "channel", (int)pid));
  thing_of(channel)->band = band;
  return channel;
}

void NEXUS_PidChannel_Close(void *channel) {
  const uint32_t handle = (uint32_t)(uintptr_t)channel;
  for (int i = 1; i < THINGS; i++) {
    if (things[i].running && things[i].channel == handle) fault("a channel closes while it plays");
  }
  drop(channel, PID_CHANNEL);
}

void *NEXUS_StcChannel_Open(unsigned index, const void *settings) {
  (void)settings;
  for (int i = 1; i < THINGS; i++) {
    if (things[i].kind == CLOCK && things[i].number == (int)index) fault("a clock opens twice");
  }
  return handle_of(add(CLOCK, "clock", (int)index));
}

void NEXUS_StcChannel_Close(void *clock) {
  const struct thing *sound = thing_of(handle_of(places[MAKER_AUDIO_DECODER]));
  const uint32_t handle = (uint32_t)(uintptr_t)clock;
  if (sound->running && sound->clock == handle) fault("a clock closes while the sound uses it");
  for (int i = 1; i < THINGS; i++) {
    const int uses = things[i].kind == DECODER && things[i].running && things[i].clock == handle;
    if (uses) fault("a clock closes while a decoder uses it");
  }
  drop(clock, CLOCK);
}

void *NEXUS_VideoWindow_Open(void *display, unsigned index) {
  if (index != 1) fault("another window opens than window 1");
  thing_of(display);
  if (refuses(LIBRARY_OPEN_WINDOW)) return NULL;
  return handle_of(add(WINDOW, "corner", 0));
}

void *NEXUS_VideoWindow_OpenMosaic(void *parent, unsigned index) {
  thing_of(parent);
  return handle_of(add(WINDOW, "tile window", (int)index));
}

void NEXUS_VideoWindow_Close(void *window) {
  if (thing_of(window)->input) fault("a window closes with a picture");
  drop(window, WINDOW);
}

int NEXUS_VideoWindow_SetSettings(void *window, const void *settings) {
  const uint16_t *rect = settings;
  memcpy(thing_of(window)->settings, settings, WINDOW_ZORDER + sizeof(uint32_t));
  note("place %s %u,%u %ux%u", thing_of(window)->name, rect[0], rect[1], rect[2], rect[3]);
  return 0;
}

void NEXUS_SyncChannel_GetSettings(void *sync, void *settings) {
  thing_of(sync);
  memcpy(settings, sync_inputs, sizeof sync_inputs);
}

int NEXUS_SyncChannel_SetSettings(void *sync, const void *settings) {
  thing_of(sync);
  const uint32_t *inputs = settings;
  if (inputs[0] != sync_inputs[0]) fault("the picture leaves the sync channel");
  const struct thing *sound = thing_of(handle_of(places[MAKER_AUDIO_DECODER]));
  if (sound->running) fault("the sync channel changes while the sound plays");
  memcpy(sync_inputs, settings, sizeof sync_inputs);
  return 0;
}

void NEXUS_VideoFormat_GetInfo(uint32_t format, void *info) {
  (void)format;
  const uint32_t size[2] = {1920, 1080};
  memcpy((char *)info + 8, size, sizeof size);
}

void *NEXUS_VideoDecoder_GetConnector(void *decoder) {
  thing_of(decoder);
  return decoder;
}

void NEXUS_VideoInput_Shutdown(void *input) {
  thing_of(input);
}

void *library_function(const char *name) {
  if (!strcmp(name, "NEXUS_VideoDecoder_SetSettings")) return (void *)real_set_settings;
  if (!strcmp(name, "NEXUS_VideoDecoder_Start")) return (void *)real_video_start;
  if (!strcmp(name, "NEXUS_AudioDecoder_Start")) return (void *)real_sound_start;
  return NULL;
}

static int refuses(enum library_call call) {
  if (!refuse_after[call]) return 0;
  return !--refuse_after[call];
}

static int has_rule(enum library_rule rule) {
  return (rules & rule) != 0;
}

static uint32_t add(enum thing_kind kind, const char *name, int number) {
  int at = 1;
  while (at < THINGS && things[at].kind) at++;
  if (at == THINGS) abort();
  things[at] = (struct thing){.kind = kind, .name = name, .number = number};
  const uint32_t size[2] = {HD_WIDTH, 1080};
  memcpy(things[at].settings + MAX_WIDTH, size, sizeof size);
  things[at].settings[ALLOWS_MVC] = !strcmp(name, "main");
  return FIRST_HANDLE + (uint32_t)at * HANDLE_STEP;
}

static struct thing *thing_of(void *handle) {
  const uint32_t at = ((uint32_t)(uintptr_t)handle - FIRST_HANDLE) / HANDLE_STEP;
  if (handle && at && at < THINGS && things[at].kind) return &things[at];
  fault("a call uses a closed handle");
  static struct thing nothing;
  nothing = (struct thing){.name = "nothing"};
  return &nothing;
}

static void *handle_of(uint32_t handle) {
  return (void *)(uintptr_t)handle;
}

static void drop(void *handle, enum thing_kind kind) {
  struct thing *thing = thing_of(handle);
  if (thing->kind != kind) fault("a call closes the wrong thing");
  note("close %s", thing->name);
  memset(thing, 0, sizeof *thing);
}

static void drop_channel(uint32_t handle) {
  if (handle) drop(handle_of(handle), FIXED);
}

static int width_of(const struct thing *decoder) {
  int32_t width;
  memcpy(&width, decoder->settings + MAX_WIDTH, sizeof width);
  return width;
}

static int is_wide(const struct thing *decoder) {
  return width_of(decoder) > HD_WIDTH || decoder->settings[ALLOWS_MVC];
}

static int other_connected(const struct thing *decoder, int holds_4k) {
  int found = 0;
  for (int i = 1; i < THINGS; i++) {
    const struct thing *other = &things[i];
    if (other->kind != DECODER || other == decoder || !other->connections) continue;
    if (holds_4k && !other->holds_4k) continue;
    if (is_wide(other)) return 2;
    found = 1;
  }
  return found;
}

static const struct thing *decoder_in(uint32_t window) {
  const struct thing *shown = thing_of(handle_of(window));
  return shown->input ? thing_of(handle_of(shown->input)) : NULL;
}

static int pid_in(uint32_t window) {
  const struct thing *decoder = decoder_in(window);
  return decoder && decoder->running ? thing_of(handle_of(decoder->channel))->number : 0;
}

static void fault(const char *what) {
  if (!seen.fault) seen.fault = what;
}

static void note(const char *format, ...) {
  const size_t used = strlen(trace);
  va_list args;
  va_start(args, format);
  const int wrote = vsnprintf(trace + used, sizeof trace - used, format, args);
  va_end(args);
  if (wrote > 0 && used + (size_t)wrote + 2 < sizeof trace) strcat(trace, "\n");
}
