#ifndef FREETVBOX_OUTPUT_FORMAT_H
#define FREETVBOX_OUTPUT_FORMAT_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"

#define TV_SYSTEM_720P_50 5
#define TV_SYSTEM_1080I_50 7
#define TV_SYSTEM_1080P_50 13
#define TV_SYSTEM_720P_60 6
#define TV_SYSTEM_1080I_60 8
#define TV_SYSTEM_1080P_60 9
#define TV_SYSTEM_2160P_24 14
#define TV_SYSTEM_2160P_25 15
#define TV_SYSTEM_2160P_30 16
#define TV_SYSTEM_2160P_50 17
#define TV_SYSTEM_2160P_60 18
#define OUTPUT_TRIAL_MS 15000
#define OUTPUT_REVERT_FIRST_WAIT_MS 1000
#define OUTPUT_REVERT_LONGEST_WAIT_MS 30000
#define TV_SETTLE_MS 10000
#define TV_SETTLE_READ_MS 1000
#define TV_READ_MS 30000
#define TV_MAKER_TEXT 4
#define TV_MODEL_TEXT 16
#define OUTPUT_NAME_TEXT 24

enum output_shown {
  OUTPUT_SHOWN_OTHER,
  OUTPUT_SHOWN_1080P,
  OUTPUT_SHOWN_1080I,
  OUTPUT_SHOWN_720P,
  OUTPUT_SHOWN_4K,
};

enum tv_listing { TV_LISTING_UNKNOWN, TV_LISTING_NO, TV_LISTING_YES };

struct tv_formats {
  enum tv_listing lists[UI_RESOLUTION_COUNT];
  enum tv_listing sixty_lists[UI_RESOLUTION_COUNT];
};

enum tv_change { TV_CHANGE_NONE, TV_CHANGE_GONE, TV_CHANGE_CONNECTED, TV_CHANGE_REPLACED };

struct tv_reading {
  int connected;
  int hdmi_version;
  char maker[TV_MAKER_TEXT];
  char model[TV_MODEL_TEXT];
  struct tv_formats formats;
};

struct tv_watch {
  struct tv_reading tv;
  int64_t changed_ms;
  int64_t next_read_ms;
};

struct output_choice {
  enum ui_resolution resolution;
  enum ui_picture_rate rate;
};

enum output_question { OUTPUT_QUESTION_RESOLUTION, OUTPUT_QUESTION_RATE };

struct output_trial {
  int active;
  int64_t started_ms;
  enum output_question question;
  struct output_choice previous;
  int previous_tv_system;
};

struct output_revert {
  int active;
  int tv_system;
  int64_t next_ms;
  int wait_ms;
};

struct output_names {
  char tried[OUTPUT_NAME_TEXT];
  char previous[OUTPUT_NAME_TEXT];
};

struct output_state {
  struct output_choice choice;
  int tv_system;
  int width;
  int height;
  struct tv_formats tv;
  int confirming;
  int reverting;
};

struct tv_formats tv_formats_trusted(struct tv_formats read);
void tv_watch_start(struct tv_watch *watch, const struct tv_reading *tv, int64_t now_ms);
int tv_watch_read_due(const struct tv_watch *watch, int connected, int hotplug, int64_t now_ms);
enum tv_change tv_watch_note(struct tv_watch *watch, const struct tv_reading *tv, int hotplug,
  int64_t now_ms);
enum tv_listing tv_listing_of(const struct tv_formats *tv, int tv_system);
int output_format_choose(struct output_choice choice, const struct tv_formats *tv,
  int current_tv_system);
int output_format_wanted(struct output_choice choice, const struct tv_formats *tv,
  int current_tv_system);
int output_format_tv_system_of(enum ui_resolution setting, enum ui_picture_rate rate);
enum ui_picture_rate output_format_rate_of(int tv_system);
enum ui_picture_rate output_choice_rate(struct output_choice choice, int current_tv_system);
int output_choice_made(struct output_choice choice);
int output_rate_chosen(enum ui_picture_rate rate);
const char *output_format_name(int tv_system);
int output_format_4k_of_rate(int hertz);
int output_format_sixty_hertz_of(int tv_system);
int output_format_for_pip(int tv_system);
const char *output_format_short_name(int tv_system);
enum output_shown output_format_shown(int tv_system);
int output_format_offer(struct output_choice choice, const struct tv_formats *tv,
  int current_tv_system);
int output_format_below_4k(struct output_choice choice, const struct tv_formats *tv, int attempt);
int output_shown_hertz(struct output_choice choice, int tv_system);
struct tv_reading tv_reading_joined(struct tv_reading known, const struct tv_reading *read);
int tv_formats_same(const struct tv_formats *one, const struct tv_formats *other);
int tv_lists_less(const struct tv_reading *read, const struct tv_reading *known);
struct output_names output_question_names(int tried_tv_system, int previous_tv_system);
const char *output_setting_key(enum ui_resolution setting);
int output_setting_chosen(enum ui_resolution setting);
enum ui_resolution output_setting_valid(int value);
void output_trial_start(struct output_trial *trial, enum output_question question,
  struct output_choice previous, int previous_tv_system, int64_t now_ms);
int output_trial_seconds_left(const struct output_trial *trial, int64_t now_ms);
int output_trial_expired(const struct output_trial *trial, int64_t now_ms);
void output_revert_start(struct output_revert *revert, int tv_system, int64_t now_ms);
int output_revert_due(const struct output_revert *revert, int64_t now_ms);
void output_revert_note(struct output_revert *revert, int restored, int64_t now_ms);
void output_format_json(const struct output_state *state, char *out, size_t size);

#endif
