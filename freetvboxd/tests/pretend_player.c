#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freetvboxd.h"
#include "large_file.h"
#include "library.h"
#include "media_helper.h"
#include "media_progress.h"
#include "media_session.h"
#include "mosaic.h"
#include "own_stream_session.h"
#include "own_streams.h"
#include "playback_tempo.h"
#include "pip_rules.h"
#include "player.h"
#include "pretend_player.h"
#include "timeshift.h"
#include "ts_tracks.h"
#include "tvh.h"
#include "volume.h"
#ifdef PRETEND_LIBRARY
#include "maker_library.h"
#include "pip_way.h"
#include "pretend_library.h"
#endif

#define TARGET_TEXT 256
#define SLOT_STOPPED (-99)
#define REFUSED (-1)
#define NO_DATA_YET (-88)
#define END_OF_FILE (-84)
#define READ_REFUSED (-100)
#define MODE_OPENING 0
#define TRICK_RESUME 4
#define TRICK_PAUSE 5
#define TRICK_FORWARD 6
#define TRICK_BACKWARD 7
#define TRICK_SEEK 9
#define START_CALL_MS 40
#define STOP_CALL_MS 20
#define SLOW_STOP_MS 1000
#define DECODER_CALL_MS 100
#define LOOKUP_MS 20
#define CLAIM_MS 200
#define LIVE_PICTURE_MS 300
#define SEEK_PICTURE_MS 400
#define FIRST_PICTURE_MS 100
#define OPENINGS 4
#define BUFFER_MS 1500
#define OPENS_AGAIN_MS 4000
#define KEPT_READY_MS 1000
#define KEY_GAP_MS 1000
#define FILM_KEY_GAP_MS 2000
#define STREAM_BYTES 48500
#define STREAM_FILE_LENGTH 48
#define STREAM_TOTAL 47972
#define STREAM_LAST_PICTURE 48040
#ifdef __arm__
#define STREAM_LOCK 48244
#else
#define STREAM_LOCK 48248
#endif
#define TOTAL_COMES_EARLY_MS 60
#define SHORT_GROWTH_MS 20000
#define SHORT_STEP_MS 1000
#define LONG_STEP_MS 10000
#define BYTES_PER_MS 188
#define LIBRARY_READ_BYTES 42112
#define BYTE_PATTERN 2654435761U
#define OLD_PTS 123456789U
#define CHANGE_MODE_WORD 2
#define HOLDS_THE_PICTURE 3
#define READ_AHEAD_MS 8000
#define STANDS_AT_THE_END_MS 800
#define PCR_TICKS_PER_MS 90
#define PCR_AT_START 8589000000ULL
#define PCR_LIMIT (1ULL << 33)
#define PICTURES_END_EARLY_MS 40
#define NEW_CLOCK_AFTER_MS 3000
#define NEW_CLOCK_PTS (0U - 2000000000U)
#define TICKS_PER_MS 45
#define LIVE_PTS 2900000000U
#define FILE_PTS 90000U
#define PICTURE_MS 40
#define SETTOP_BYTES 4096
#define SETTOP_CLOCK 0xfc
#define SETTOP_VIDEO 0x100
#define SETTOP_AUDIO 0x104
#define CLOCK_HANDLE 0x3000U
#define VIDEO_HANDLE 0x1000U
#define AUDIO_HANDLE 0x2000U
#define NORMAL_RATE 1000
#define INFO_VIDEO_PID 8
#define INFO_AUDIO_PID 60
#define STATUS_WORDS 1024
#define WORD_STARTED 0
#define WORD_WIDTH 1
#define WORD_HEIGHT 2
#define WORD_FRAME_RATE 8
#define WORD_PTS 19
#define WORD_DISPLAYED 30
#define WORD_FIFO_USED 23
#define WORD_FIFO_SIZE 24
#define WORD_SOUND_FRAMES 4
#define FIFO_BYTES 1572864U
#define SOUND_FRAME_MS 32
#define TUNERS 4
#define BAND_WORD 11
#define FILES 64
#define TRACKS 2
#define SEGMENT 1

int NEXUS_VideoDecoder_Start(void *decoder, const void *settings);
int NEXUS_StcChannel_SetRate(void *channel, unsigned increment, unsigned prescale);
int NEXUS_AudioDecoder_SetTrickState(void *decoder, const struct playback_sound *state);
int ymm_stream_read(void *stream, int size, void *bytes, int *got);
int ymm_stream_waitPlayFinished(void *stream);

char gSettopParams[SETTOP_BYTES] __attribute__((aligned(8)));

enum stream_kind {
  STREAM_FILE,
  STREAM_KEPT_FILE,
  STREAM_KEPT,
  STREAM_MEDIA,
  STREAM_STATION,
};

struct stream {
  int running;
  enum stream_kind kind;
  enum pretend_medium medium;
  int item;
  unsigned run;
  int silent;
  int paused;
  int kept_pause;
  int stopping;
  int speed;
  int64_t opens_at_ms;
  int64_t picture_at_ms;
  int64_t place_ms;
  int64_t address_ms;
  int64_t first_ms;
  int64_t back_at_ms;
  int64_t library_at;
  int64_t decoded_to;
  int over;
};

struct live_decoder {
  int running;
  int item;
  int radio;
  int64_t picture_at_ms;
};

struct media_file {
  enum pretend_medium medium;
  int item;
  unsigned run;
  unsigned start_ms;
  int audio;
  int subtitle;
  int cut;
  int closed;
};

static unsigned traits;
static int64_t began_ms;
static int64_t looked_at_ms;
static struct stream stream;
static char library_stream[STREAM_BYTES] __attribute__((aligned(16)));
static struct pretend_growth growth;
static int64_t file_look_ms;
static struct pretend_opening recording_opening;
static int64_t says_opening_until_ms;
static int64_t opening_after_seek_ms;
static int library_reads;
static int trick_runs;
static int64_t video_late_ms;
static int reads_ahead;
static int openings_that_end;
static uint32_t change_mode;
static int opens;
static struct live_decoder live;
static struct media_file files[FILES];
static unsigned file_count;
static int tiles_open;
#ifndef PRETEND_LIBRARY
static struct mosaic_tile_spec tiles[PIP_PICTURES];
static int sounding_tile;
#endif
static int silenced;
static int frozen;
static int64_t frozen_at_ms;
static int audio_index;
static int first_audio_pid = 1;
#ifdef PRETEND_LIBRARY
static int prefers_description;
#endif
static uint32_t last_pts;
static int start_pts_known;
static uint32_t start_pts;
static unsigned clock_percent;
static struct playback_sound decoder_sound;
static int tuners[TUNERS];
static int opened_again;
static int kept_running;
static int kept_silent;
static int64_t kept_began_ms;
static int64_t new_clock_at_ms;
static struct {
  unsigned run;
  int item;
  enum own_stream_link link;
} station;
static int64_t tile_stopped_ms[PIP_PICTURES];
#ifndef PRETEND_LIBRARY
static int64_t tile_began_ms[PIP_PICTURES];
#endif
static int64_t tile_starts_after_ms = 1500;
static enum pretend_counter tile_counter;
static int bare_tile_changes;
static int dead_live_starts;
static int live_is_dead;
static int decoder_reopenings;
static enum pretend_cure hung_until;
static uint32_t hung_pts;
static int sound_stops;
static int64_t sound_stopped_ms;
static int video_data_percent = 90;
static struct pretend_steps steps_taken;
static void cure(enum pretend_cure by);
static const char *fault;

#ifdef PRETEND_LIBRARY
static const char *video_types[PRETEND_ITEMS];
static const char *audio_types[PRETEND_ITEMS];
static int unknown_sums;
static void begin_the_way(void);
static void look_at_the_library(struct pretend_truth *truth);
#endif
static int has(enum pretend_trait trait);
static void note_fault(const char *what);
static void catch_up(void);
static void end_at_once_when_asked(int64_t now_ms);
static void move_stream(int64_t from_ms, int64_t until_ms);
static int64_t end_of_stream(void);
static int64_t written_ms(void);
static int64_t file_ms(enum pretend_medium medium);
static void open_library_stream(void);
static void end_at_the_length(int64_t end_ms);
static int waits_for_more(void);
static int opened_by_other_library(void);
static int radio_recording(void);
static int64_t opened_length(void);
static void play_other_library(void);
static int read_more(void);
static void read_far_ahead(int64_t now_ms);
static void read_to(int64_t offset);
static void library_goes_to(int64_t place_ms);
static int trick(int mode, int argument);
static int real_offset(void *source, int64_t *offset);
static int real_wait(void *source);
static void end_the_stream(void);
static int64_t copy_file(int64_t offset, void *bytes, int64_t size);
static unsigned char byte_at(int64_t offset);
static void put_library(int offset, const void *value, size_t size);
static void take_library(int offset, void *value, size_t size);
static int opening(void);
static int picture_shows(void);
static int sources_running(void);
static int64_t opening_ms(const struct stream *opened);
static int read_address(const char *url, struct stream *next);
static int read_media_address(const char *url, struct stream *next);
static int read_station_address(const char *url, struct stream *next);
static void begin_decoding(void);
static void normal_speed(void);
static int seek(int to_ms);
static uint32_t pts_of(int64_t place_ms);
static uint32_t shown_pts(void);
static uint32_t live_pts(int64_t place_ms);
static struct media_file *file_of(unsigned id);
static void put_handle(int offset, uint32_t value);
static void *handle_at(int offset);
static void two_tracks(struct ts_tracks *tracks);
static int real_video_start(void *decoder, const void *settings);
static int real_clock_rate(void *channel, unsigned increment, unsigned prescale);
static int real_sound_state(void *decoder, const struct playback_sound *state);
static int real_set_output(void *output, const void *settings);
static int real_read(void *source, int size, void *bytes, int *got);

void pretend_player_begin(unsigned chosen_traits) {
  traits = chosen_traits;
  began_ms = pretend_now_ms();
  looked_at_ms = began_ms;
  if (!growth.start_ms) {
    growth.start_ms = has(PRETEND_SHORT_GROWTH) ? SHORT_GROWTH_MS : PRETEND_GROWING_START_MS;
    growth.step_ms = has(PRETEND_GROWS_IN_STEPS) ? LONG_STEP_MS : SHORT_STEP_MS;
  }
#ifdef PRETEND_LIBRARY
  library_begin();
  begin_the_way();
#endif
  put_handle(SETTOP_CLOCK, CLOCK_HANDLE);
  put_handle(SETTOP_VIDEO, VIDEO_HANDLE);
  put_handle(SETTOP_AUDIO, AUDIO_HANDLE);
  clock_percent = 100;
  decoder_sound = (struct playback_sound){.rate = NORMAL_RATE, .in_step = 1};
}

void pretend_player_look(struct pretend_truth *truth) {
  catch_up();
  const int streaming = stream.running;
  const int shows = picture_shows() && !stream.stopping && !(streaming && stream.over);
  memset(truth, 0, sizeof *truth);
  truth->sources = sources_running();
  truth->medium = streaming ? stream.medium : live.radio ? PRETEND_RADIO : PRETEND_LIVE;
  truth->item = streaming ? stream.item : live.item;
  truth->open = shows;
  truth->moving = shows && !(streaming ? stream.paused : frozen);
  truth->sounds = truth->moving && !silenced && (!streaming || stream.speed == 1);
  truth->silenced = silenced;
  truth->frozen = frozen;
  truth->held = change_mode == HOLDS_THE_PICTURE;
  truth->place_ms = streaming ? stream.place_ms : frozen ? frozen_at_ms : pretend_now_ms();
  truth->speed = streaming ? stream.speed : 1;
  truth->tempo = (int)clock_percent;
  truth->audio = audio_index;
  truth->subtitle = -1;
  if (streaming && stream.kind == STREAM_MEDIA) {
    truth->audio = file_of(stream.run)->audio;
    truth->subtitle = file_of(stream.run)->subtitle;
  }
#ifdef PRETEND_LIBRARY
  look_at_the_library(truth);
#else
  truth->tiles = tiles_open;
  for (int i = 0; i < PIP_PICTURES; i++) truth->tile_items[i] = tiles[i].video_pid / 100 - 1;
  truth->tile_sounding = sounding_tile;
#endif
  for (int i = 0; i < TUNERS; i++) truth->tuners_held += tuners[i] != 0;
  truth->opens = opens;
  truth->over = streaming && stream.over;
  if (!truth->fault) truth->fault = fault;
}

#ifdef PRETEND_LIBRARY
static void begin_the_way(void) {
  char note[TARGET_TEXT];
  char maps[TARGET_TEXT];
  snprintf(note, sizeof note, "%s-%d", BESIDE_NOTE, (int)getpid());
  snprintf(maps, sizeof maps, "%s-%d", BESIDE_MAPS, (int)getpid());
  unlink(note);
  FILE *file = fopen(maps, "w");
  if (!file) abort();
  fputs("b6-b7 r-xp 0 08:01 1 /lib/libnexus.so\nb8-b9 r-xp 0 08:01 2 /lib/libzebra.so\n", file);
  fclose(file);
  rename(maps, BESIDE_MAPS);
  pip_way_load(note, "test", 0);
}

int pretend_file_sum(const char *path, char out[65], long *bytes) {
  const int nexus = strstr(path, "libnexus.so") != NULL;
  *bytes = 1;
  snprintf(out, 65, "%s", unknown_sums ? "0" : nexus
    ? "aca70da84486d671e38196590ec86ee9f2732688b6eade223337743fc08cd17c"
    : "00c1f3fa0373d656d44dc1cd1c467067002f2d2dc892a34d8be1532cc046bcd3");
  return 0;
}

int pretend_fsync(int file) {
  (void)file;
  return 0;
}

void pretend_prefer_description(int on) {
  prefers_description = on;
}

int ts_tracks_preferred(const struct ts_tracks *tracks, int prefer_description) {
  for (int i = 0; prefer_description && i < tracks->audio_count; i++) {
    if (tracks->audio[i].description) return i;
  }
  return 0;
}

int settings_prefer_audio_description(void) {
  return prefers_description;
}

void pretend_unknown_sums(void) {
  unknown_sums = 1;
}

int pretend_band_of(int item) {
  for (int i = 0; i < TUNERS; i++) {
    if (tuners[i] == item + 1) return i;
  }
  return -1;
}

uint32_t pretend_video_codec(int item) {
  return pip_vendor_video_codec(video_types[item] ? video_types[item] : "H264");
}

int pretend_way_runs(void) {
  char note[TARGET_TEXT];
  int runs = -1;
  snprintf(note, sizeof note, "%s-%d", BESIDE_NOTE, (int)getpid());
  FILE *file = fopen(note, "r");
  if (!file) return 0;
  if (fscanf(file, "%*s %*d %d", &runs) != 1) runs = -1;
  fclose(file);
  return runs;
}

static void look_at_the_library(struct pretend_truth *truth) {
  struct library_sight sight;
  library_look(&sight);
  truth->tiles = sight.second || sight.tiles;
  truth->tile_sounding = -1;
  for (int i = 0; i < PIP_PICTURES; i++) {
    truth->tile_items[i] = sight.pids[i] / 100 - 1;
    if (sight.sound_pid / 100 == sight.pids[i] / 100) truth->tile_sounding = i;
  }
  truth->fault = sight.fault;
}

void pretend_codecs(int item, const char *video, const char *audio) {
  video_types[item] = video;
  audio_types[item] = audio;
}
#endif

int64_t pretend_oldest_ms(void) {
  return kept_began_ms - PRETEND_KEPT_MS;
}

int64_t pretend_end_ms(enum pretend_medium medium) {
  if (medium == PRETEND_LIVE) return pretend_now_ms();
  return file_ms(medium);
}

void pretend_stop_tile(int tile) {
  tile_stopped_ms[tile] = pretend_now_ms();
}

void pretend_tile_counter(enum pretend_counter counter) {
  tile_counter = counter;
}

void pretend_tile_starts_after(int64_t milliseconds) {
  tile_starts_after_ms = milliseconds;
}

int pretend_bare_tile_changes(void) {
  return bare_tile_changes;
}

#ifndef PRETEND_LIBRARY
static void note_bare_window(void) {
  struct player_view view;
  player_read(&view);
  bare_tile_changes += view.pip.window_picture;
}
#endif

void pretend_stop_live_picture(int starts) {
  dead_live_starts = starts;
}

int pretend_decoder_reopenings(void) {
  return decoder_reopenings;
}

void pretend_hang_picture(enum pretend_cure until) {
  hung_pts = shown_pts();
  hung_until = until;
}

void pretend_let_picture_go(void) {
  hung_until = 0;
}

void pretend_sound_stops(int stops) {
  sound_stops = stops;
  sound_stopped_ms = pretend_now_ms();
}

void pretend_video_data(int percent) {
  video_data_percent = percent;
}

struct pretend_steps pretend_steps_taken(void) {
  return steps_taken;
}

#ifndef PRETEND_LIBRARY
int mosaic_flush_main_decoder(void) {
  steps_taken.flushes++;
  cure(PRETEND_CURED_BY_FLUSH);
  return 0;
}

int mosaic_start_main_decoder_again(void) {
  steps_taken.starts++;
  cure(PRETEND_CURED_BY_START);
  return 0;
}
#endif

static void cure(enum pretend_cure by) {
  if (hung_until <= by) hung_until = 0;
}

#ifndef PRETEND_LIBRARY
int mosaic_reopen_main_decoder(void) {
  decoder_reopenings++;
  return 0;
}
#endif

void pretend_grow(struct pretend_growth next) {
  growth = next;
}

void pretend_start_video_late(int64_t late_ms) {
  video_late_ms = late_ms;
}

void pretend_read_ahead(void) {
  reads_ahead = 1;
}

void pretend_end_openings(int count) {
  openings_that_end = count;
}

void pretend_unknown_library(int unknown) {
  if (!strncmp(PLAYER_OTHER_LIBRARY_SWITCH, "/tmp/freetvbox-", 15)) abort();
  unlink(PLAYER_OTHER_LIBRARY_SWITCH);
  if (unknown) close(open(PLAYER_OTHER_LIBRARY_SWITCH, O_CREAT | O_WRONLY, 0600));
}

#ifndef PRETEND_LIBRARY
int NEXUS_VideoDecoder_SetSettings(void *decoder, const void *settings) {
  (void)decoder;
  change_mode = ((const uint32_t *)settings)[CHANGE_MODE_WORD];
  return 0;
}
#endif

void pretend_look_slowly(int64_t look_ms) {
  file_look_ms = look_ms;
}

void pretend_open(struct pretend_opening next) {
  recording_opening = next;
}

void pretend_say_opening(int64_t for_ms) {
  says_opening_until_ms = pretend_now_ms() + for_ms;
}

void pretend_say_opening_at_each_seek(int64_t for_ms) {
  opening_after_seek_ms = for_ms;
}

int open_files_written(const char *proc_root, const char *path) {
  (void)proc_root;
  const int64_t gone_ms = pretend_now_ms() - began_ms;
  return strstr(path, "/new-") != NULL && (!growth.closes_after_ms || gone_ms < growth.closes_after_ms);
}

int recorded_clock_before(const char *path, uint64_t limit, uint64_t *size, uint64_t *ticks) {
  *size = (uint64_t)(file_ms(strstr(path, "/new-") ? PRETEND_GROWING : PRETEND_RECORDING) *
    BYTES_PER_MS);
  const uint64_t end = limit < *size ? limit : *size;
  *ticks = (PCR_AT_START + end / BYTES_PER_MS * PCR_TICKS_PER_MS) % PCR_LIMIT;
  if (file_look_ms) pretend_sleep_ms(file_look_ms);
  return 0;
}

void *ymm_stream_handle_get(int slot) {
  (void)slot;
  return stream.running ? library_stream : NULL;
}

int ymm_stream_getLength(void *handle, int64_t *length) {
  (void)handle;
  take_library(STREAM_FILE_LENGTH, length, sizeof *length);
  if (growth.other_library) *length += 1;
  return 0;
}

unsigned pretend_open_file(enum pretend_medium medium, int item) {
  if (file_count == FILES) abort();
  files[file_count] = (struct media_file){.medium = medium, .item = item, .subtitle = -1};
  return ++file_count;
}

void pretend_name(enum pretend_medium medium, int item, char out[PRETEND_ID_TEXT]) {
  static const char *const forms[] = {"tv-%d", "/recordings/old-%d.ts", "/recordings/new-%d.ts",
    "%d", "%d", "radio-%d", "station-%d"};
  snprintf(out, PRETEND_ID_TEXT, forms[medium], item);
}

int ymm_stream_playerStart(int slot, const char *url, int mode) {
  (void)slot;
  (void)mode;
  catch_up();
  if (sources_running()) note_fault("a stream opens while another source runs");
  struct stream next = {.speed = 1};
  pretend_sleep_ms(START_CALL_MS);
  if (read_address(url, &next)) return REFUSED;
  if (has(PRETEND_FAILED_OPEN) && next.item == PRETEND_BAD_ITEM && next.kind != STREAM_KEPT &&
    next.kind != STREAM_KEPT_FILE) return REFUSED;
  next.silent = has(PRETEND_SILENT_SOURCE) && next.item == PRETEND_BAD_ITEM;
  next.running = 1;
  next.first_ms = next.address_ms;
  next.place_ms = next.address_ms;
  next.opens_at_ms = pretend_now_ms() + opening_ms(&next);
  next.picture_at_ms = next.opens_at_ms + FIRST_PICTURE_MS + video_late_ms;
  if (next.kind == STREAM_KEPT && has(PRETEND_GOES_BACK) && !opened_again) {
    next.back_at_ms = next.picture_at_ms + OPENS_AGAIN_MS;
    opened_again = 1;
  }
  looked_at_ms = pretend_now_ms();
  stream = next;
  opens++;
  if (openings_that_end > 0) end_the_stream();
  openings_that_end -= openings_that_end > 0;
  open_library_stream();
  begin_decoding();
  return 0;
}

int ymm_stream_playerStop(int slot) {
  (void)slot;
  catch_up();
  if (!stream.running) return SLOT_STOPPED;
  const int waits_for_data = opening() && stream.kind != STREAM_FILE &&
    stream.kind != STREAM_KEPT_FILE;
  int got = 0;
  if (waits_for_data && ymm_stream_read(&stream, 1, &got, &got) != READ_REFUSED) {
    note_fault("a stop during an opening hangs");
  }
  if (stream.kept_pause) note_fault("a stop after a pause during an opening hangs");
  stream.stopping = 1;
  pretend_sleep_ms(has(PRETEND_SLOW_STOP) ? SLOW_STOP_MS : STOP_CALL_MS);
  last_pts = shown_pts();
  stream.running = 0;
  stream.stopping = 0;
  looked_at_ms = pretend_now_ms();
  return 0;
}

int ymm_stream_playerSetTrickMode(int slot, int mode, int argument) {
  (void)slot;
  trick_runs = 1;
  const int rc = trick(mode, argument);
  trick_runs = 0;
  return rc;
}

static int trick(int mode, int argument) {
  catch_up();
  if (!stream.running || stream.over) return SLOT_STOPPED;
  if (opening() && mode != TRICK_PAUSE) return REFUSED;
  if (mode == TRICK_SEEK) return seek(argument);
  if (mode == TRICK_PAUSE) {
    if (opening()) note_fault("a pause goes to a player that still opens");
    stream.kept_pause = opening() && has(PRETEND_KEEPS_A_PAUSE);
    stream.paused = 1;
    normal_speed();
    return 0;
  }
  const int over_http = stream.kind != STREAM_FILE && stream.kind != STREAM_KEPT_FILE;
  if (mode == TRICK_RESUME && stream.paused && over_http && has(PRETEND_GOES_BACK)) {
    stream.back_at_ms = pretend_now_ms() + BUFFER_MS;
  }
  stream.paused = 0;
  if (mode != TRICK_RESUME && opened_by_other_library()) library_goes_to(stream.place_ms);
  stream.speed = mode == TRICK_FORWARD ? argument : mode == TRICK_BACKWARD ? -argument : 1;
  normal_speed();
  return 0;
}

int ymm_stream_playerGetStatus(int slot, int *mode, int *argument) {
  (void)slot;
  (void)argument;
  catch_up();
  if (!stream.running) return SLOT_STOPPED;
  const int says_opening = pretend_now_ms() < says_opening_until_ms;
  *mode = opening() || stream.over || says_opening ? MODE_OPENING : stream.paused ? TRICK_PAUSE
    : stream.speed > 1 ? TRICK_FORWARD : stream.speed < 0 ? TRICK_BACKWARD : TRICK_RESUME;
  return 0;
}

int ymm_stream_playerGetPlaytime(int slot, uint32_t *milliseconds) {
  (void)slot;
  catch_up();
  if (!stream.running) return SLOT_STOPPED;
  /* Some decoders lose their clock at the old end, even though the file grew.
   * Keep the actual playback position intact for the test's independent checks. */
  if (growth.other_library && stream.medium == PRETEND_GROWING && stream.over &&
      stream.place_ms < written_ms()) {
    *milliseconds = 0;
    return 0;
  }
  const int64_t first_ms = stream.kind == STREAM_FILE ? 0
    : stream.kind == STREAM_KEPT_FILE ? pretend_oldest_ms() : stream.first_ms;
  *milliseconds = picture_shows() ? (uint32_t)(stream.place_ms - first_ms) : 0;
  const int64_t opened_ms = opened_length() / BYTES_PER_MS - growth.holds_below_ms;
  if (opened_by_other_library() && *milliseconds > opened_ms) *milliseconds = (uint32_t)opened_ms;
  return 0;
}

int ymm_stream_playerGetTotalTime(int slot, uint32_t *milliseconds) {
  (void)slot;
  if (!stream.running) return SLOT_STOPPED;
  if (stream.kind != STREAM_FILE && stream.kind != STREAM_KEPT_FILE) return REFUSED;
  const int read = stream.opens_at_ms - pretend_now_ms() <= TOTAL_COMES_EARLY_MS;
  if (opening() && (stream.silent || !read)) return REFUSED;
  if (stream.kind == STREAM_FILE) {
    take_library(STREAM_TOTAL, milliseconds, sizeof *milliseconds);
    return 0;
  }
  const int64_t first_ms = pretend_oldest_ms();
  *milliseconds = (uint32_t)(end_of_stream() - first_ms);
  return 0;
}

int ys_dvb_play_start(uint32_t band, void *information) {
  catch_up();
  if (sources_running()) note_fault("live TV starts while another source runs");
  uint16_t video_pid = 0;
  uint16_t audio_pid = 0;
  memcpy(&video_pid, (char *)information + INFO_VIDEO_PID, sizeof video_pid);
  memcpy(&audio_pid, (char *)information + INFO_AUDIO_PID, sizeof audio_pid);
  pretend_sleep_ms(DECODER_CALL_MS);
  live = (struct live_decoder){1, audio_pid / 100 - 1, !video_pid,
    pretend_now_ms() + LIVE_PICTURE_MS};
  steps_taken.tunes++;
  cure(PRETEND_CURED_BY_TUNE);
  live_is_dead = dead_live_starts > 0;
  dead_live_starts -= live_is_dead;
  audio_index = 0;
#ifdef PRETEND_LIBRARY
  library_play_start(band, information);
  first_audio_pid = audio_pid;
#else
  (void)band;
#endif
  return 0;
}

int ys_dvb_play_stop(void) {
  catch_up();
#ifdef PRETEND_LIBRARY
  library_play_stop();
#endif
  last_pts = shown_pts();
  live.running = 0;
  pretend_sleep_ms(STOP_CALL_MS);
  return 0;
}

int ymm_decoder_setVideoFreeze(int freeze) {
  if (freeze && !frozen) frozen_at_ms = pretend_now_ms();
  frozen = freeze;
  return 0;
}

int ymm_decoder_setSTCTrickModeDisable(int slot) {
  (void)slot;
  normal_speed();
  return 0;
}

int ymm_decoder_getNumOfAudio(int *count) {
  *count = picture_shows() ? TRACKS : 0;
  return 0;
}

int ymm_decoder_getAudioPIDFromIndex(int index, int *pid) {
  *pid = first_audio_pid + index;
  return 0;
}

int ymm_decoder_getAudioPIDIndex(int *index) {
  *index = audio_index;
  return 0;
}

int ymm_decoder_getAudioPID(int *pid) {
  *pid = picture_shows() ? first_audio_pid + audio_index : 0;
  return 0;
}

int ymm_decoder_setAudioPIDIndex(int index) {
  if (!picture_shows() || index < 0 || index >= TRACKS) return REFUSED;
  audio_index = index;
  return 0;
}

int NEXUS_VideoDecoder_SetStartPts(void *decoder, uint32_t pts) {
  (void)decoder;
  start_pts_known = 1;
  start_pts = pts;
  return 0;
}

#ifndef PRETEND_LIBRARY
int NEXUS_AudioDecoder_GetStatus(void *decoder, void *status) {
  (void)decoder;
  const int64_t until_ms = sound_stops ? sound_stopped_ms : pretend_now_ms();
  ((uint32_t *)status)[WORD_SOUND_FRAMES] = (uint32_t)(until_ms / SOUND_FRAME_MS);
  return 0;
}
#endif

void NEXUS_AudioDecoder_GetTrickState(void *decoder, struct playback_sound *state) {
  (void)decoder;
  *state = decoder_sound;
}

static int main_status(uint32_t *words) {
  catch_up();
  const int shows = picture_shows();
  const int64_t since_ms = stream.running ? stream.picture_at_ms : live.picture_at_ms;
  last_pts = shown_pts();
  const int video_started = stream.running && !radio_recording() &&
    (!video_late_ms || pretend_now_ms() >= stream.opens_at_ms + video_late_ms);
  words[WORD_STARTED] = live.running || video_started;
  words[WORD_WIDTH] = 1280;
  words[WORD_HEIGHT] = 720;
  words[WORD_FRAME_RATE] = 3;
  words[WORD_PTS] = radio_recording() ? OLD_PTS : last_pts;
  words[WORD_FIFO_USED] = FIFO_BYTES / 100 * (uint32_t)video_data_percent;
  words[WORD_FIFO_SIZE] = FIFO_BYTES;
  words[WORD_DISPLAYED] = shows ? (uint32_t)((pretend_now_ms() - since_ms) / PICTURE_MS + 1) : 0;
  return 0;
}

#ifdef PRETEND_LIBRARY
void library_main_status(uint32_t *words) {
  main_status(words);
}

uint32_t library_live_pts(void) {
  return live_pts(pretend_now_ms());
}
#else
int mosaic_main_decoder_status(void *status) {
  return main_status(status);
}

int mosaic_open(const struct mosaic_tile_spec specs[PIP_PICTURES],
  const struct mosaic_place places[PIP_PICTURES]) {
  (void)places;
  if (sources_running()) note_fault("picture in picture opens while another source runs");
  pretend_sleep_ms(DECODER_CALL_MS);
  memcpy(tiles, specs, sizeof tiles);
  tiles_open = 1;
  memset(tile_stopped_ms, 0, sizeof tile_stopped_ms);
  for (int i = 0; i < PIP_PICTURES; i++) tile_began_ms[i] = pretend_now_ms();
  sounding_tile = -1;
  return 0;
}

int mosaic_restart_tile(int tile, const struct mosaic_tile_spec *spec) {
  note_bare_window();
  pretend_sleep_ms(DECODER_CALL_MS);
  tile_began_ms[tile] = pretend_now_ms();
  tile_stopped_ms[tile] = 0;
  tiles[tile] = *spec;
  if (sounding_tile == tile) sounding_tile = -1;
  return !tiles_open;
}

int mosaic_move(const struct mosaic_place places[PIP_PICTURES]) {
  (void)places;
  return !tiles_open;
}

int mosaic_sound(int tile) {
  sounding_tile = tile;
  return !tiles_open;
}

void mosaic_tear_down(void) {
  pretend_sleep_ms(STOP_CALL_MS);
  tiles_open = 0;
  sounding_tile = -1;
}

struct pip_size mosaic_tile_size(int tile) {
  return tiles[tile].size;
}

struct pip_look mosaic_tile_look(int tile) {
  if (tile_counter == PRETEND_UNREADABLE) return (struct pip_look){0};
  const int64_t shown_ms = (tile_stopped_ms[tile] ? tile_stopped_ms[tile] : pretend_now_ms()) -
    tile_began_ms[tile] - tile_starts_after_ms;
  const int counts = tile_counter == PRETEND_COUNTS && shown_ms > 0;
  const int64_t place_ms = tile_began_ms[tile] + tile_starts_after_ms;
  return (struct pip_look){1, counts ? (uint32_t)(shown_ms / 10) : 0,
    live_pts(place_ms + (shown_ms > 0 ? shown_ms : 0))};
}

uint32_t mosaic_tile_pts(int tile) {
  return live_pts(tile_stopped_ms[tile] ? tile_stopped_ms[tile] : pretend_now_ms());
}

int ys_set_audio_output(void) {
  return 0;
}
#endif

int library_channel_radio(const char *uuid) {
  (void)uuid;
  return 0;
}

void volume_silence(int silent) {
  silenced = silent;
}

int freetvboxd_live_claim(uint32_t frequency_hz, uint32_t bandwidth_mhz, uint32_t **module) {
  (void)bandwidth_mhz;
  static uint32_t modules[TUNERS][BAND_WORD + 1];
  pretend_sleep_ms(CLAIM_MS);
  const int no_signal = has(PRETEND_FAILED_OPEN) && frequency_hz == PRETEND_BAD_ITEM + 1;
  if (no_signal) return FREETVBOXD_LIVE_NO_LOCK;
  for (int i = 0; i < TUNERS; i++) {
    if (tuners[i]) continue;
    tuners[i] = (int)frequency_hz;
    modules[i][BAND_WORD] = (uint32_t)i;
    *module = modules[i];
    return i + 1;
  }
  return FREETVBOXD_LIVE_BUSY;
}

void freetvboxd_live_release(int tag) {
  if (tag < 1 || tag > TUNERS || !tuners[tag - 1]) {
    note_fault("a tuner is let go twice");
    return;
  }
  tuners[tag - 1] = 0;
}

int freetvboxd_live_claim_from_outside_stream(uint32_t frequency_hz, uint32_t bandwidth_mhz,
  uint32_t **module) {
  (void)bandwidth_mhz;
  (void)frequency_hz;
  (void)module;
  return FREETVBOXD_LIVE_BUSY;
}

int tvh_read_live_service(const char *uuid, struct tvh_live_service *service) {
  pretend_sleep_ms(LOOKUP_MS);
  const int radio = !strncmp(uuid, "radio", 5);
  const int item = atoi(strrchr(uuid, '-') + 1);
  memset(service, 0, sizeof *service);
  service->frequency_hz = (uint32_t)item + 1;
  service->video_pid = radio ? 0 : (uint16_t)((item + 1) * 100);
  service->audio_pid = (uint16_t)((item + 1) * 100 + 1);
  snprintf(service->video_type, sizeof service->video_type, "%s", radio ? "" : "H264");
  snprintf(service->audio_type, sizeof service->audio_type, "MPEG2AUDIO");
  two_tracks(&service->tracks);
#ifdef PRETEND_LIBRARY
  service->pcr_pid = service->video_pid;
  for (int i = 0; i < TRACKS; i++) {
    struct ts_audio_track *track = &service->tracks.audio[i];
    track->pid = (uint16_t)(service->audio_pid + i);
    track->description = i > 0;
    if (radio || !audio_types[item]) continue;
    snprintf(track->codec, sizeof track->codec, "%s", audio_types[item]);
  }
  if (!radio && video_types[item]) {
    snprintf(service->video_type, sizeof service->video_type, "%s", video_types[item]);
    snprintf(service->audio_type, sizeof service->audio_type, "%s", audio_types[item]);
  }
#endif
  return 0;
}

int timeshift_begin(int tuner, const struct timeshift_pids *pids) {
  (void)tuner;
  kept_running = 1;
  kept_silent = has(PRETEND_SILENT_SOURCE) && pids->video / 100 - 1 == PRETEND_BAD_ITEM;
  kept_began_ms = pretend_now_ms();
  new_clock_at_ms = has(PRETEND_NEW_CLOCK) ? kept_began_ms + NEW_CLOCK_AFTER_MS : INT64_MAX;
  return 0;
}

void timeshift_end(void) {
  kept_running = 0;
}

int timeshift_ready(void) {
  return kept_running && !kept_silent && pretend_now_ms() - kept_began_ms >= KEPT_READY_MS;
}

int64_t timeshift_now_ms(void) {
  return pretend_now_ms();
}

int64_t timeshift_oldest_ms(void) {
  return pretend_oldest_ms();
}

int timeshift_find(int64_t at_ms, struct timeshift_spot *spot) {
  if (!timeshift_ready()) return 1;
  const int64_t now_ms = pretend_now_ms();
  const int64_t oldest_ms = pretend_oldest_ms();
  const int64_t wanted_ms = at_ms < oldest_ms ? oldest_ms : at_ms > now_ms ? now_ms : at_ms;
  *spot = (struct timeshift_spot){.segment = SEGMENT, .path = "/kept", .started_ms = oldest_ms,
    .available_ms = now_ms - oldest_ms, .newest = 1, .offset_ms = wanted_ms - oldest_ms};
  return 0;
}

int timeshift_refresh(unsigned segment, struct timeshift_spot *spot) {
  (void)segment;
  if (!kept_running) return 1;
  spot->available_ms = pretend_now_ms() - pretend_oldest_ms();
  return 0;
}

int timeshift_neighbour(unsigned segment, int direction, struct timeshift_spot *spot) {
  (void)segment;
  (void)direction;
  (void)spot;
  return 1;
}

int timeshift_find_picture(uint32_t pts, struct timeshift_picture *picture) {
  int found = 0;
  const int64_t newest_ms = pretend_now_ms() / KEY_GAP_MS * KEY_GAP_MS;
  for (int64_t at_ms = newest_ms; at_ms >= pretend_oldest_ms(); at_ms -= KEY_GAP_MS) {
    const int32_t gap = (int32_t)(pts - live_pts(at_ms));
    if (gap < 0 || gap > 10 * KEY_GAP_MS * TICKS_PER_MS) continue;
    if (found && gap >= (int32_t)(pts - picture->pts)) continue;
    found = 1;
    *picture = (struct timeshift_picture){.segment = SEGMENT, .offset = (unsigned long long)at_ms,
      .pts = live_pts(at_ms), .at_ms = at_ms};
  }
  return !found;
}

int large_file_open(const char *path) {
  (void)path;
  return open("/dev/null", 0);
}

int64_t large_file_read_at(int fd, uint64_t offset, void *bytes, size_t size) {
  (void)fd;
  return copy_file((int64_t)offset, bytes, (int64_t)size);
}

int ts_tracks_read_pmt(const unsigned char *data, size_t size, struct ts_tracks *tracks) {
  (void)data;
  (void)size;
  two_tracks(tracks);
  tracks->only_sound = radio_recording();
  return 0;
}

int ts_tracks_find(const struct ts_tracks *tracks, uint16_t pid) {
  for (int i = 0; i < tracks->audio_count; i++) if (tracks->audio[i].pid == pid) return i;
  return -1;
}

int media_position_known(unsigned position_ms, unsigned length_ms) {
  return position_ms < length_ms;
}

void media_progress_note(int64_t bytes, const char *name, unsigned position_ms,
  unsigned length_ms) {
  (void)bytes;
  (void)name;
  (void)position_ms;
  (void)length_ms;
}

int media_session_read(unsigned id, struct media_session_view *view) {
  const struct media_file *file = file_of(id);
  if (!file || file->closed) return -1;
  memset(view, 0, sizeof *view);
  view->id = id;
  view->run = file->run;
  const int ours = stream.running && stream.kind == STREAM_MEDIA && stream.run == id;
  view->started = ours && !stream.silent;
  view->start_ms = file->start_ms;
  view->audio = file->audio;
  view->subtitle = file->subtitle;
  view->facts.kind = file->medium == PRETEND_FILM ? MEDIA_VIDEO : MEDIA_MUSIC;
  view->facts.length_ms = PRETEND_LENGTH_MS;
  view->facts.audio_count = TRACKS;
  view->facts.subtitle_count = file->medium == PRETEND_FILM ? 3 : 0;
  return 0;
}

void media_session_forget_last_key(unsigned id) {
  (void)id;
}

void media_session_choose(unsigned id, int audio, int subtitle) {
  struct media_file *file = file_of(id);
  file->audio = audio;
  file->subtitle = subtitle;
}

unsigned media_session_next_run(unsigned id) {
  struct media_file *file = file_of(id);
  if (!file || file->closed) return 0;
  file->cut = 0;
  return ++file->run;
}

void media_session_cut(unsigned id) {
  file_of(id)->cut = 1;
}

void media_session_close(unsigned id) {
  file_of(id)->closed = 1;
}

int own_streams_find(const char *id, struct own_stream *out) {
  memset(out, 0, sizeof *out);
  snprintf(out->id, sizeof out->id, "%s", id);
  snprintf(out->address, sizeof out->address, "%s", strrchr(id, '-') + 1);
  out->radio = 1;
  return 1;
}

void own_streams_note_plays(const char *id, enum own_stream_kind kind, int64_t now) {
  (void)id;
  (void)kind;
  (void)now;
}

void own_streams_note_silent(const char *id, const char *refusal, const char *codec, int64_t now) {
  (void)id;
  (void)refusal;
  (void)codec;
  (void)now;
}

unsigned own_stream_session_open(const char *address, int sound_only) {
  (void)sound_only;
  station.item = atoi(address);
  station.link = OWN_STREAM_LINK_CONNECTING;
  return ++station.run;
}

void own_stream_session_read(unsigned run, struct own_stream_session_view *view) {
  catch_up();
  memset(view, 0, sizeof *view);
  const int ours = stream.running && stream.kind == STREAM_STATION && stream.run == run;
  if (station.link == OWN_STREAM_LINK_CONNECTING && ours && picture_shows()) {
    station.link = OWN_STREAM_LINK_PLAYING;
  }
  view->link = station.link;
}

void own_stream_session_fail(void) {
  station.link = OWN_STREAM_LINK_ENDED;
}

void own_stream_session_close(void) {
  station.link = OWN_STREAM_LINK_CLOSED;
}

void *pretend_dlsym(void *library, const char *name) {
  (void)library;
#ifdef PRETEND_LIBRARY
  void *found = library_function(name);
  if (found) return found;
#endif
  static const struct {
    const char *name;
    void *function;
  } real[] = {
    {"NEXUS_VideoDecoder_Start", (void *)real_video_start},
    {"NEXUS_AudioOutput_SetSettings", (void *)real_set_output},
    {"NEXUS_StcChannel_SetRate", (void *)real_clock_rate},
    {"NEXUS_AudioDecoder_SetTrickState", (void *)real_sound_state},
    {"ymm_stream_read", (void *)real_read},
    {"ymm_stream_getOffset", (void *)real_offset},
    {"ymm_stream_waitPlayFinished", (void *)real_wait},
  };
  for (size_t i = 0; i < sizeof real / sizeof real[0]; i++) {
    if (!strcmp(real[i].name, name)) return real[i].function;
  }
  return NULL;
}

static int has(enum pretend_trait trait) {
  return (traits & trait) != 0;
}

static void note_fault(const char *what) {
  if (!fault) fault = what;
}

static void catch_up(void) {
  if (library_reads) return;
  const int64_t now_ms = pretend_now_ms();
  const int64_t from_ms = looked_at_ms > stream.picture_at_ms ? looked_at_ms : stream.picture_at_ms;
  looked_at_ms = now_ms;
  end_at_once_when_asked(now_ms);
  read_far_ahead(now_ms);
  if (!stream.running || stream.silent || stream.paused || now_ms <= from_ms) return;
  move_stream(from_ms, now_ms);
}

static void end_at_once_when_asked(int64_t now_ms) {
  const int ends = recording_opening.ends_at_once && stream.running && stream.kind == STREAM_FILE;
  if (ends && !stream.over && now_ms >= stream.opens_at_ms) end_the_stream();
}

static void read_far_ahead(int64_t now_ms) {
  const int plays = stream.running && stream.kind == STREAM_FILE && !stream.over &&
    !stream.paused && stream.speed == 1 && now_ms >= stream.opens_at_ms;
  const int near_the_end = stream.place_ms + READ_AHEAD_MS >= opened_length() / BYTES_PER_MS;
  const int picture_waits = now_ms < stream.picture_at_ms &&
    now_ms - stream.opens_at_ms >= STANDS_AT_THE_END_MS;
  if (!reads_ahead || !plays || !near_the_end || !picture_waits) return;
  if (!opened_by_other_library()) {
    if (!waits_for_more() && !trick_runs) end_the_stream();
    return;
  }
  read_to(opened_length() - LIBRARY_READ_BYTES);
  while (read_more() > 0) continue;
}

static void read_to(int64_t offset) {
  if (stream.library_at < offset) stream.library_at = stream.decoded_to = offset;
}

static void move_stream(int64_t from_ms, int64_t until_ms) {
  if (stream.back_at_ms && until_ms >= stream.back_at_ms) {
    stream.place_ms = stream.address_ms;
    from_ms = stream.back_at_ms;
    stream.back_at_ms = 0;
  }
  const int64_t gone_ms = until_ms - from_ms;
  stream.place_ms += stream.speed == 1 ? gone_ms * clock_percent / 100 : gone_ms * stream.speed;
  if (opened_by_other_library()) play_other_library();
  const int64_t end_ms = end_of_stream();
  const int64_t first_ms = stream.kind == STREAM_KEPT_FILE ? pretend_oldest_ms() : 0;
  if (!opened_by_other_library() && stream.place_ms > end_ms) end_at_the_length(end_ms);
  if (stream.place_ms < first_ms) stream.place_ms = first_ms;
}

static int64_t end_of_stream(void) {
  if (stream.kind != STREAM_FILE) return pretend_end_ms(stream.medium);
  int64_t length = 0;
  take_library(STREAM_FILE_LENGTH, &length, sizeof length);
  return length / BYTES_PER_MS;
}

static int64_t file_ms(enum pretend_medium medium) {
  return medium == PRETEND_GROWING ? written_ms() : PRETEND_LENGTH_MS;
}

static int64_t written_ms(void) {
  int64_t gone_ms = pretend_now_ms() - began_ms;
  if (growth.stops_after_ms && gone_ms > growth.stops_after_ms) gone_ms = growth.stops_after_ms;
  return growth.start_ms + gone_ms / growth.step_ms * growth.step_ms;
}

static void open_library_stream(void) {
  if (stream.kind != STREAM_FILE) return;
  const int64_t length = file_ms(stream.medium) * BYTES_PER_MS;
  const int64_t last_picture = length - PICTURES_END_EARLY_MS * BYTES_PER_MS;
  const uint32_t total_ms = (uint32_t)(length / BYTES_PER_MS);
  const pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
  put_library(STREAM_FILE_LENGTH, &length, sizeof length);
  put_library(STREAM_TOTAL, &total_ms, sizeof total_ms);
  put_library(STREAM_LAST_PICTURE, &last_picture, sizeof last_picture);
  put_library(STREAM_LOCK, &lock, sizeof lock);
}

static void end_at_the_length(int64_t end_ms) {
  stream.place_ms = end_ms;
  if (stream.kind != STREAM_FILE) return;
  const int opened = opens;
  const int ends = stream.speed != 1 || !waits_for_more();
  if (!ends || opened != opens) return;
  end_the_stream();
  stream.speed = 1;
}

static int waits_for_more(void) {
  int got = 1;
  library_reads = 1;
  const int waits = ymm_stream_read(library_stream, 1, &got, &got) == 0 && !got;
  library_reads = 0;
  return waits;
}

static int opened_by_other_library(void) {
  return stream.running && stream.kind == STREAM_FILE && growth.other_library;
}

static int radio_recording(void) {
  return stream.running && stream.kind == STREAM_FILE && growth.radio;
}

static int64_t opened_length(void) {
  int64_t length = 0;
  take_library(STREAM_FILE_LENGTH, &length, sizeof length);
  return length;
}

static void play_other_library(void) {
  if (stream.speed != 1) {
    const int64_t opened_ms = opened_length() / BYTES_PER_MS;
    const int at_the_end = stream.place_ms >= opened_ms;
    library_goes_to(stream.place_ms);
    if (!at_the_end) return;
    stream.speed = 1;
    end_the_stream();
    return;
  }
  const int64_t wanted = stream.place_ms * BYTES_PER_MS;
  const int64_t last_read = opened_length() - LIBRARY_READ_BYTES;
  const int64_t plain = wanted < last_read ? wanted : last_read;
  read_to(plain);
  while (stream.decoded_to < wanted && read_more() > 0) continue;
  if (stream.decoded_to < wanted) stream.place_ms = stream.decoded_to / BYTES_PER_MS;
}

static int read_more(void) {
  static unsigned char bytes[LIBRARY_READ_BYTES];
  int got = 0;
  library_reads = 1;
  const int rc = ymm_stream_read(library_stream, sizeof bytes, bytes, &got);
  library_reads = 0;
  if (rc && !trick_runs) end_the_stream();
  if (rc) return 0;
  for (int i = 0; i < got; i++) {
    if (bytes[i] == byte_at(stream.decoded_to + i)) continue;
    note_fault("the bytes do not follow each other");
    break;
  }
  stream.decoded_to += got;
  return got;
}

static void library_goes_to(int64_t place_ms) {
  const int64_t opened = opened_length();
  const int64_t wanted = place_ms * BYTES_PER_MS;
  stream.library_at = stream.decoded_to = wanted < opened ? wanted : opened;
  if (stream.library_at < 0) stream.library_at = stream.decoded_to = 0;
  stream.place_ms = stream.library_at / BYTES_PER_MS;
}

static void put_library(int offset, const void *value, size_t size) {
  memcpy(library_stream + offset, value, size);
}

static void take_library(int offset, void *value, size_t size) {
  memcpy(value, library_stream + offset, size);
}

static int opening(void) {
  return stream.running && (stream.silent || pretend_now_ms() < stream.opens_at_ms);
}

static int picture_shows(void) {
  if (stream.running) return !stream.silent && pretend_now_ms() >= stream.picture_at_ms;
  const int silent = !live.radio && has(PRETEND_SILENT_SOURCE) && live.item == PRETEND_BAD_ITEM;
  return live.running && !silent && pretend_now_ms() >= live.picture_at_ms;
}

static int sources_running(void) {
  return stream.running + live.running + tiles_open;
}

static int64_t opening_ms(const struct stream *opened) {
  static const int one_opening_ms[] = {[PRETEND_LIVE] = 600, [PRETEND_RECORDING] = 150,
    [PRETEND_GROWING] = 200, [PRETEND_FILM] = 500, [PRETEND_SONG] = 100, [PRETEND_STATION] = 400};
  if (opened->kind == STREAM_FILE && recording_opening.takes_ms) return recording_opening.takes_ms;
  const enum pretend_medium medium =
    opened->kind == STREAM_KEPT_FILE ? PRETEND_RECORDING : opened->medium;
  return one_opening_ms[medium] * (has(PRETEND_FOUR_OPENINGS) ? OPENINGS : 1);
}

static int read_address(const char *url, struct stream *next) {
  if (strstr(url, "/media/stream")) return read_media_address(url, next);
  if (strstr(url, "/streams/live")) return read_station_address(url, next);
  const char *offset = strstr(url, "offset=");
  const char *from = strstr(url, "from_ms=");
  next->medium = PRETEND_LIVE;
  next->item = live.item;
  if (offset || from) {
    next->kind = STREAM_KEPT;
    next->address_ms = offset ? atoll(offset + 7) : atoll(from + 8) / KEY_GAP_MS * KEY_GAP_MS;
    return !timeshift_ready();
  }
  next->address_ms = pretend_oldest_ms();
  next->kind = STREAM_KEPT_FILE;
  if (strstr(url, "/kept")) return 0;
  next->address_ms = 0;
  next->kind = STREAM_FILE;
  next->medium = strstr(url, "new-") ? PRETEND_GROWING : PRETEND_RECORDING;
  next->item = atoi(strrchr(url, '-') + 1);
  return 0;
}

static int read_media_address(const char *url, struct stream *next) {
  struct media_file *file = file_of((unsigned)atoi(strstr(url, "session=") + 8));
  const unsigned run = (unsigned)atoi(strstr(url, "run=") + 4);
  if (!file || file->closed || file->cut || run != file->run) return 1;
  const unsigned from_ms = (unsigned)atoi(strstr(url, "from_ms=") + 8);
  const unsigned key_gap_ms = file->medium == PRETEND_FILM ? FILM_KEY_GAP_MS : 1;
  file->start_ms = from_ms / key_gap_ms * key_gap_ms;
  next->kind = STREAM_MEDIA;
  next->medium = file->medium;
  next->item = file->item;
  next->run = (unsigned)(file - files) + 1;
  next->address_ms = file->start_ms;
  return 0;
}

static int read_station_address(const char *url, struct stream *next) {
  next->kind = STREAM_STATION;
  next->medium = PRETEND_STATION;
  next->item = station.item;
  next->run = (unsigned)atoi(strstr(url, "run=") + 4);
  return next->run != station.run;
}

static void begin_decoding(void) {
  audio_index = 0;
  first_audio_pid = 1;
#ifdef PRETEND_LIBRARY
  const int is_live = stream.medium == PRETEND_LIVE || stream.medium == PRETEND_RADIO;
  if (is_live) first_audio_pid = (stream.item + 1) * 100 + 1;
#endif
  start_pts_known = 0;
  NEXUS_VideoDecoder_Start(handle_at(SETTOP_VIDEO), NULL);
  if (start_pts_known && stream.kind == STREAM_KEPT) {
    stream.place_ms += (int32_t)(start_pts - live_pts(stream.address_ms)) / TICKS_PER_MS;
  }
  normal_speed();
}

static void normal_speed(void) {
  const struct playback_sound normal = {.rate = NORMAL_RATE, .in_step = 1};
  NEXUS_StcChannel_SetRate(handle_at(SETTOP_CLOCK), 1, 0);
  NEXUS_AudioDecoder_SetTrickState(handle_at(SETTOP_AUDIO), &normal);
}

static int seek(int to_ms) {
  const int64_t first_ms = stream.kind == STREAM_KEPT_FILE ? pretend_oldest_ms() : 0;
  uint32_t total_ms = 0;
  take_library(STREAM_TOTAL, &total_ms, sizeof total_ms);
  if (stream.kind == STREAM_FILE && to_ms > (int64_t)total_ms) to_ms = (int)total_ms - 1000;
  stream.place_ms = first_ms + to_ms;
  if (opened_by_other_library()) library_goes_to(stream.place_ms);
  const int64_t first_at_ms = stream.opens_at_ms + FIRST_PICTURE_MS + video_late_ms;
  stream.picture_at_ms = pretend_now_ms() + SEEK_PICTURE_MS;
  if (stream.picture_at_ms < first_at_ms) stream.picture_at_ms = first_at_ms;
  if (opening_after_seek_ms) pretend_say_opening(opening_after_seek_ms);
  stream.paused = 0;
  stream.speed = 1;
  normal_speed();
  return 0;
}

static uint32_t shown_pts(void) {
  if (hung_until) return hung_pts;
  if (stream.running) return picture_shows() ? pts_of(stream.place_ms)
    : stream.kind == STREAM_FILE ? 0 : last_pts;
  if (!live.running || live.radio || live_is_dead) return 0;
  if (!picture_shows()) return last_pts;
  return live_pts(frozen ? frozen_at_ms : pretend_now_ms());
}

static uint32_t pts_of(int64_t place_ms) {
  if (stream.medium == PRETEND_SONG || stream.medium == PRETEND_STATION) return 0;
  if (stream.medium == PRETEND_LIVE) return live_pts(place_ms);
  if (stream.medium != PRETEND_FILM) return FILE_PTS + (uint32_t)(place_ms * TICKS_PER_MS);
  return (uint32_t)((place_ms + MEDIA_HELPER_LEAD_MS) * TICKS_PER_MS);
}

static uint32_t live_pts(int64_t place_ms) {
  return LIVE_PTS + (uint32_t)(place_ms * TICKS_PER_MS) +
    (place_ms >= new_clock_at_ms ? NEW_CLOCK_PTS : 0);
}

static struct media_file *file_of(unsigned id) {
  return id && id <= file_count ? &files[id - 1] : NULL;
}

static void put_handle(int offset, uint32_t value) {
  memcpy(gSettopParams + offset, &value, sizeof value);
}

static void *handle_at(int offset) {
#ifdef PRETEND_LIBRARY
  return maker_handle(offset == SETTOP_CLOCK ? MAKER_CLOCK
    : offset == SETTOP_AUDIO ? MAKER_AUDIO_DECODER : MAKER_VIDEO_DECODER);
#endif
  void *handle;
  memcpy(&handle, gSettopParams + offset, sizeof handle);
  return handle;
}

static void two_tracks(struct ts_tracks *tracks) {
  memset(tracks, 0, sizeof *tracks);
  tracks->audio_count = TRACKS;
  for (int i = 0; i < TRACKS; i++) {
    tracks->audio[i].pid = (uint16_t)(i + 1);
    snprintf(tracks->audio[i].codec, sizeof tracks->audio[i].codec, "MPEG2AUDIO");
  }
}

static int real_video_start(void *decoder, const void *settings) {
  (void)decoder;
  (void)settings;
  return 0;
}

static int real_clock_rate(void *channel, unsigned increment, unsigned prescale) {
  (void)channel;
  catch_up();
  clock_percent = increment * 100 / (prescale + 1);
  return 0;
}

static int real_sound_state(void *decoder, const struct playback_sound *state) {
  (void)decoder;
  decoder_sound = *state;
  return 0;
}

static int real_set_output(void *output, const void *settings) {
  (void)output;
  (void)settings;
  return 0;
}

static int real_read(void *source, int size, void *bytes, int *got) {
  if (source != library_stream) return NO_DATA_YET;
  if (!opened_by_other_library() || stream.library_at >= opened_length()) return END_OF_FILE;
  *got = (int)copy_file(stream.library_at, bytes, size);
  stream.library_at += *got;
  return 0;
}

static int real_wait(void *source) {
  (void)source;
  return 0;
}

static void end_the_stream(void) {
  stream.over = 1;
  ymm_stream_waitPlayFinished(library_stream);
}

static int real_offset(void *source, int64_t *offset) {
  (void)source;
  *offset = stream.library_at + growth.wrong_offset;
  return 0;
}

static int64_t copy_file(int64_t offset, void *bytes, int64_t size) {
  const int64_t left = file_ms(stream.medium) * BYTES_PER_MS - offset;
  const int64_t copied = left < 0 ? 0 : left < size ? left : size;
  for (int64_t i = 0; i < copied; i++) ((unsigned char *)bytes)[i] = byte_at(offset + i);
  return copied;
}

static unsigned char byte_at(int64_t offset) {
  return (unsigned char)((uint32_t)offset * BYTE_PATTERN >> 24);
}
