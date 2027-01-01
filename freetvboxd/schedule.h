#ifndef FREETVBOX_SCHEDULE_H
#define FREETVBOX_SCHEDULE_H

#include <stddef.h>
#include <stdint.h>
#include "recording_clash.h"
#include "recording_priority.h"
#include "ui.h"

#define SCHEDULE_LIVE_UUIDS 4
#define SCHEDULE_ADDED_ID "new"

struct schedule_snapshot {
  struct ui_scheduled recordings[UI_SCHEDULE_LIMIT];
  struct ui_series_rule series[UI_SERIES_LIMIT];
  struct ui_clash clashes[UI_CLASH_LIMIT];
  char order[PRIORITY_LIMIT][UI_TEXT];
  int recording_count;
  int series_count;
  int clash_count;
  int order_count;
};

struct schedule_live_clash {
  char uuids[SCHEDULE_LIVE_UUIDS][UI_TEXT];
  int uuid_count;
  char title[UI_LONG_TEXT];
  char channel[UI_TEXT];
  int64_t start;
};

struct schedule_added {
  const char *channel_uuid;
  const char *title;
  int64_t start;
  int64_t stop;
  int starts_now;
};

struct schedule_added_skip {
  char uuid[UI_TEXT];
  char title[UI_LONG_TEXT];
  char network[UI_TEXT];
};

struct schedule_added_clash {
  int networks;
  int tuners;
  int skip_count;
  struct schedule_added_skip skips[CLASH_ADDED_SKIPS];
};

int schedule_start(void);
unsigned schedule_generation(void);
void schedule_copy(struct schedule_snapshot *snapshot);
int schedule_records(const char *uuid);
void schedule_refresh(void);
void schedule_forget_clash(const char *uuid);
void schedule_request(enum ui_schedule_action action, const char *uuid);
int schedule_recording_due(int64_t now, int lead_seconds);
int schedule_take_message(char *out, size_t size);
void schedule_set_priority(const char (*order)[UI_TEXT], int count);
int schedule_move_priority(const char *id, int step);
void schedule_watch_event(uint32_t event_id);
void schedule_set_channel_definitions(const struct ui_channel *channels, int count);
int schedule_take_clash_prompt(struct ui_clash_prompt *prompt);
int schedule_find_live_clash(int64_t now, int lead_seconds, int tuners_for_recordings,
  struct schedule_live_clash *out);
int schedule_check_added(const struct schedule_added *added, struct schedule_added_clash *out);
void schedule_note_added(const struct schedule_added *added, const char *uuid);
int schedule_channel_records(const char *channel_uuid, int channels);
int schedule_recording_channels(int channels);
char *schedule_describe_json(void);

#endif
