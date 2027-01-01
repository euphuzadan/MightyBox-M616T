#ifndef FREETVBOX_PRETEND_PLAYER_H
#define FREETVBOX_PRETEND_PLAYER_H

#include <stdint.h>

#define PRETEND_ITEMS 3
#define PRETEND_BAD_ITEM 1
#define PRETEND_ID_TEXT 48
#define PRETEND_START_MS 600000
#define PRETEND_LENGTH_MS 7200000
#define PRETEND_KEPT_MS 600000
#define PRETEND_GROWING_START_MS 2400000

enum pretend_trait {
  PRETEND_FOUR_OPENINGS = 1 << 0,
  PRETEND_KEEPS_A_PAUSE = 1 << 1,
  PRETEND_GOES_BACK = 1 << 2,
  PRETEND_SLOW_STOP = 1 << 3,
  PRETEND_SILENT_SOURCE = 1 << 4,
  PRETEND_FAILED_OPEN = 1 << 5,
  PRETEND_NEW_CLOCK = 1 << 6,
  PRETEND_SHORT_GROWTH = 1 << 7,
  PRETEND_GROWS_IN_STEPS = 1 << 8,
  PRETEND_TRAITS = 9,
};

enum pretend_medium {
  PRETEND_LIVE,
  PRETEND_RECORDING,
  PRETEND_GROWING,
  PRETEND_FILM,
  PRETEND_SONG,
  PRETEND_RADIO,
  PRETEND_STATION,
  PRETEND_MEDIA,
};

struct pretend_truth {
  int sources;
  enum pretend_medium medium;
  int item;
  int open;
  int moving;
  int sounds;
  int silenced;
  int frozen;
  int64_t place_ms;
  int speed;
  int tempo;
  int audio;
  int subtitle;
  int tiles;
  int tile_items[2];
  int tile_sounding;
  int tuners_held;
  int opens;
  int over;
  int held;
  const char *fault;
};

enum pretend_cure {
  PRETEND_CURED_BY_FLUSH = 1,
  PRETEND_CURED_BY_START,
  PRETEND_CURED_BY_TUNE,
  PRETEND_NEVER_CURED,
};

struct pretend_steps {
  int flushes;
  int starts;
  int tunes;
};

struct pretend_growth {
  int64_t start_ms;
  int64_t step_ms;
  int64_t stops_after_ms;
  int64_t closes_after_ms;
  int other_library;
  int wrong_offset;
  int radio;
  int64_t holds_below_ms;
};

struct pretend_opening {
  int64_t takes_ms;
  int ends_at_once;
};

enum pretend_counter {
  PRETEND_COUNTS,
  PRETEND_COUNTS_NOTHING,
  PRETEND_UNREADABLE,
};

void pretend_stop_tile(int tile);
#ifdef PRETEND_LIBRARY
void pretend_codecs(int item, const char *video, const char *audio);
void pretend_unknown_sums(void);
void pretend_prefer_description(int on);
int pretend_band_of(int item);
uint32_t pretend_video_codec(int item);
int pretend_way_runs(void);
#endif
void pretend_tile_counter(enum pretend_counter counter);
void pretend_tile_starts_after(int64_t milliseconds);
int pretend_bare_tile_changes(void);
void pretend_stop_live_picture(int starts);
int pretend_decoder_reopenings(void);
void pretend_hang_picture(enum pretend_cure cure);
void pretend_let_picture_go(void);
void pretend_sound_stops(int stops);
void pretend_video_data(int percent);
struct pretend_steps pretend_steps_taken(void);
void pretend_grow(struct pretend_growth growth);
void pretend_start_video_late(int64_t late_ms);
void pretend_read_ahead(void);
void pretend_end_openings(int count);
void pretend_unknown_library(int unknown);
void pretend_look_slowly(int64_t look_ms);
void pretend_open(struct pretend_opening opening);
void pretend_say_opening(int64_t for_ms);
void pretend_say_opening_at_each_seek(int64_t for_ms);
void pretend_player_begin(unsigned traits);
void pretend_player_look(struct pretend_truth *truth);
int64_t pretend_oldest_ms(void);
int64_t pretend_end_ms(enum pretend_medium medium);
unsigned pretend_open_file(enum pretend_medium medium, int item);
void pretend_name(enum pretend_medium medium, int item, char out[PRETEND_ID_TEXT]);

#endif
