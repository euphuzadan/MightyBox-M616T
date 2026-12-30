#ifndef FREETVBOX_TVH_H
#define FREETVBOX_TVH_H

#include <stddef.h>
#include <stdint.h>
#include "cjson/cJSON.h"
#include "ts_tracks.h"

#define TVH_KEEP_FOREVER 2147483647
#define TVH_SUBTITLES_UNKNOWN -1
#include "ui.h"

struct tvh_guide_channel {
  int number;
  char uuid[40];
  char name[UI_TEXT];
  char icon[UI_LONG_TEXT];
  int radio;
};

struct tvh_series_rule {
  char uuid[40];
  char name[UI_LONG_TEXT];
  char channel[40];
  char comment[UI_LONG_TEXT];
  int enabled;
};

enum tvh_finding { TVH_NO_ANSWER, TVH_NOT_FOUND, TVH_FOUND };

struct tvh_finished {
  char path[UI_LONG_TEXT * 2];
  int protected;
};

typedef int (*tvh_gone_fn)(const char *uuid);

int tvh_read_channels(struct ui_channel *channels, int limit);
int tvh_now_age(const char *channel_uuid);
int tvh_recording_age(const char *uuid, char *channel_uuid, size_t size);
int tvh_read_recordings(struct ui_recording *recordings, int limit, tvh_gone_fn gone);
int tvh_answering(void);
int tvh_status(const char *path);
int tvh_remove_recording(const char *uuid);
int tvh_still_records(const char *uuid);
int tvh_stop_recording(const char *uuid);
int tvh_set_recording_protected(const char *uuid, int protected);
enum tvh_finding tvh_find_finished(const char *uuid, struct tvh_finished *out);
int tvh_read_guide_channels(struct tvh_guide_channel *channels, int limit);
cJSON *tvh_get_json(const char *path);
cJSON *tvh_get_json_within(const char *path, int milliseconds, size_t bytes);
char *tvh_get_bytes(const char *path, size_t *size);
int tvh_post_form(const char *path, const char *form);
cJSON *tvh_post_json(const char *path, const char *form);
int tvh_read_series_rules(struct tvh_series_rule *rules, int limit);
const char *tvh_string(const cJSON *object, const char *name);
double tvh_number(const cJSON *object, const char *name);

struct tvh_live_service {
  uint32_t frequency_hz;
  uint32_t bandwidth_mhz;
  uint16_t pcr_pid;
  uint16_t video_pid;
  uint16_t audio_pid;
  char video_type[16];
  char audio_type[16];
  struct ts_tracks tracks;
};

int tvh_read_live_service(const char *service_uuid, struct tvh_live_service *service);

#endif
