#include <stdio.h>
#include <string.h>
#include "sleep_timer.h"
#include "ui_agent.h"
#include "voice_rows.h"

#define SOUND "Sound"
#define LIVE_TV "Live TV"
#define MENU "Menu"
#define SETTINGS "Settings"

static int find_action(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out);
static int find_place(const struct voice_row *row, struct voice_found *out);
static int find_channel(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out);
static int find_programme(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out);
static int find_recording(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out);
static int find_scheduled(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out);
static int find_game_file(const struct voice_row *row, const struct voice_sources *sources,
  struct voice_found *out);
static int find_shown_programme(const struct voice_row *row,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources,
  struct voice_found *out);
static struct voice_programme programme_of(const struct ui_guide *guide,
  const struct ui_guide_event *event);
static int show_programme(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out);
static int next_showing(const char *title, const struct voice_catalogue *catalogue, int later);
static int first_showing(const char *title, const struct voice_catalogue *catalogue, int later,
  int by_key);
static int same_title(const char *title, const char *key, const char *other);
static int has_series(const struct voice_programme *programme, const struct ui_guide *guide);
static const char *action_detail(const struct voice_row *row, char *out, size_t size);
static const char *what_plays(char *out, size_t size);
static void name_row(struct voice_found *out, const char *title, const char *detail);

int voice_rows_find(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out) {
  memset(out, 0, sizeof *out);
  out->result.recording = -1;
  switch (row->kind) {
    case VOICE_KIND_ACTION:
      return find_action(row, catalogue, sources, out);
    case VOICE_KIND_PAGE:
    case VOICE_KIND_SETTING:
      return find_place(row, out);
    case VOICE_KIND_CHANNEL:
      return find_channel(row, catalogue, sources, out);
    case VOICE_KIND_PROGRAMME:
      return find_programme(row, catalogue, sources, out);
    case VOICE_KIND_RECORDING:
      return find_recording(row, catalogue, sources, out);
    case VOICE_KIND_SCHEDULED:
      return find_scheduled(row, catalogue, sources, out);
    case VOICE_KIND_GAME_FILE:
      return find_game_file(row, sources, out);
  }
  return 0;
}

static int find_action(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out) {
  if (row->event_id) return find_shown_programme(row, catalogue, sources, out);
  if (row->action == VOICE_ACTION_RECORD) {
    const struct ui_guide_event *event = voice_lists_on_now(sources->guide,
      ui_watched_channel_number(), catalogue->now);
    if (!event) return 0;
    out->programme = programme_of(sources->guide, event);
    return show_programme(row, catalogue, sources, out);
  }
  char detail[UI_LONG_TEXT];
  const int either = row->action == VOICE_ACTION_MUTE && row->mute_name == VOICE_SAID_EITHER;
  const int unmutes = row->action == VOICE_ACTION_MUTE && row->mute_name == VOICE_SAID_UNMUTE;
  name_row(out, either ? "Mute or unmute" : unmutes ? "Unmute" : row->title,
    action_detail(row, detail, sizeof detail));
  out->shown.stays_open = row->action == VOICE_ACTION_VOLUME_UP ||
    row->action == VOICE_ACTION_VOLUME_DOWN;
  return 1;
}

static int find_place(const struct voice_row *row, struct voice_found *out) {
  if (row->place == UI_PLACE_NONE) return 0;
  if (row->place == UI_PLACE_KIDS && !ui_kids_in_menu()) return 0;
  char detail[UI_LONG_TEXT * 2];
  ui_voice_place_detail(row->place, detail, sizeof detail);
  const int in_menu = row->place != UI_PLACE_GAMES || ui_games_menu_shown();
  name_row(out, row->title, detail[0] ? detail : in_menu ? MENU : SETTINGS);
  return 1;
}

static int find_channel(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out) {
  for (int i = 0; i < sources->channel_count; i++) {
    const struct ui_channel *channel = &sources->channels[i];
    if (channel->number != row->channel_number || channel->hidden) continue;
    const struct voice_channel named = {channel->number, channel->name};
    voice_result_channel(&named, catalogue, &out->result);
    name_row(out, out->result.title, out->result.detail);
    return 1;
  }
  return 0;
}

static int find_programme(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out) {
  if (row->event_id) return find_shown_programme(row, catalogue, sources, out);
  const int showing = next_showing(row->title, catalogue, row->does == VOICE_ROW_REMINDS);
  if (showing < 0) return 0;
  out->programme = catalogue->programmes[showing];
  return show_programme(row, catalogue, sources, out);
}

static int find_shown_programme(const struct voice_row *row,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources,
  struct voice_found *out) {
  const struct ui_guide *guide = sources->guide;
  for (int i = 0; guide && i < guide->event_count; i++) {
    const struct ui_guide_event *event = &guide->events[i];
    if (event->id != row->event_id) continue;
    const int64_t over = row->does == VOICE_ROW_REMINDS ? event->start : event->stop;
    if (over <= catalogue->now) return 0;
    out->programme = programme_of(guide, event);
    return show_programme(row, catalogue, sources, out);
  }
  return 0;
}

static struct voice_programme programme_of(const struct ui_guide *guide,
  const struct ui_guide_event *event) {
  return (struct voice_programme){voice_lists_event_title(guide, event),
    voice_lists_event_channel(guide, event), event->start, event->stop, event->id};
}

static int show_programme(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out) {
  voice_result_programme(&out->programme, catalogue, sources, &out->result);
  const char *title = out->programme.title;
  char named[UI_LONG_TEXT + 32];
  switch (row->does) {
    case VOICE_ROW_OPENS:
      name_row(out, title, out->result.detail);
      return 1;
    case VOICE_ROW_RECORDS:
      snprintf(named, sizeof named, "Record %s", title);
      name_row(out, named, out->result.detail);
      return 1;
    case VOICE_ROW_RECORDS_SERIES:
      name_row(out, "Record series", title);
      return has_series(&out->programme, sources->guide);
    case VOICE_ROW_REMINDS:
      snprintf(named, sizeof named, "Remind me about %s", title);
      name_row(out, named, out->result.detail);
      return 1;
  }
  return 0;
}

static int find_recording(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out) {
  char key[VOICE_INTENT_TEXT];
  voice_intent_title_key(row->title, key, sizeof key);
  struct search_hit hit = {.item = SEARCH_RECORDING, .index = -1};
  for (int i = 0; i < sources->recording_count; i++) {
    if (!same_title(row->title, key, sources->recordings[i].title)) continue;
    if (hit.index < 0) hit.index = i;
    hit.count++;
  }
  if (hit.index < 0) return 0;
  if (hit.count > 1) hit.item = SEARCH_RECORDING_FOLDER;
  voice_result_recording(&hit, catalogue, sources, &out->result);
  name_row(out, out->result.title, out->result.detail);
  return 1;
}

static int find_scheduled(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct voice_found *out) {
  char key[VOICE_INTENT_TEXT];
  voice_intent_title_key(row->title, key, sizeof key);
  struct scheduled_ref ref = {.index = -1};
  for (int i = 0; i < sources->scheduled_count && ref.index < 0; i++) {
    if (same_title(row->title, key, sources->scheduled[i].title)) ref.index = i;
  }
  for (int i = 0; i < sources->series_count && !ref.series; i++) {
    if (same_title(row->title, key, sources->series[i].title)) ref = (struct scheduled_ref){1, i};
  }
  if (ref.index < 0) return 0;
  voice_result_scheduled(&ref, sources, catalogue->now, &out->result);
  name_row(out, out->result.title, out->result.detail);
  return 1;
}

static int find_game_file(const struct voice_row *row, const struct voice_sources *sources,
  struct voice_found *out) {
  for (int i = 0; i < sources->game_file_count; i++) {
    if (strcmp(sources->game_files[i].name, row->title)) continue;
    voice_result_game_file(&sources->game_files[i], &out->result);
    name_row(out, out->result.title, out->result.detail);
    return 1;
  }
  return 0;
}

static int next_showing(const char *title, const struct voice_catalogue *catalogue, int later) {
  const int exact = first_showing(title, catalogue, later, 0);
  return exact >= 0 ? exact : first_showing(title, catalogue, later, 1);
}

static int first_showing(const char *title, const struct voice_catalogue *catalogue, int later,
  int by_key) {
  char key[VOICE_INTENT_TEXT];
  voice_intent_title_key(title, key, sizeof key);
  int found = -1;
  for (int i = 0; i < catalogue->programme_count; i++) {
    const struct voice_programme *programme = &catalogue->programmes[i];
    if ((later ? programme->start : programme->stop) <= catalogue->now) continue;
    if (found >= 0 && programme->start >= catalogue->programmes[found].start) continue;
    const int same = by_key ? same_title(title, key, programme->title)
      : !strcmp(title, programme->title);
    if (same) found = i;
  }
  return found;
}

static int same_title(const char *title, const char *key, const char *other) {
  if (!strcmp(title, other)) return 1;
  char other_key[VOICE_INTENT_TEXT];
  voice_intent_title_key(other, other_key, sizeof other_key);
  return !strcmp(key, other_key);
}

static int has_series(const struct voice_programme *programme, const struct ui_guide *guide) {
  for (int i = 0; guide && i < guide->event_count; i++) {
    const struct ui_guide_event *event = &guide->events[i];
    if (event->id == programme->event_id) return !(event->flags & UI_GUIDE_ONE_OFF);
  }
  return 0;
}

static const char *action_detail(const struct voice_row *row, char *out, size_t size) {
  out[0] = 0;
  switch (row->action) {
    case VOICE_ACTION_VOLUME_UP:
    case VOICE_ACTION_VOLUME_DOWN:
    case VOICE_ACTION_MUTE:
      return SOUND;
    case VOICE_ACTION_CHANNEL_UP:
    case VOICE_ACTION_CHANNEL_DOWN:
    case VOICE_ACTION_FAVOURITES_ONLY:
    case VOICE_ACTION_ALL_CHANNELS:
    case VOICE_ACTION_WHATS_ON:
      return LIVE_TV;
    case VOICE_ACTION_PAUSE:
    case VOICE_ACTION_PLAY:
    case VOICE_ACTION_STOP:
      return what_plays(out, size);
    case VOICE_ACTION_SLEEP:
      if (row->minutes == VOICE_SLEEP_CHOOSE) return out;
      if (!sleep_timer_choice(row->minutes)) return "Off";
      snprintf(out, size, "Standby in %d minutes", sleep_timer_choice(row->minutes));
      return out;
    default:
      return out;
  }
}

static const char *what_plays(char *out, size_t size) {
  struct ui_now_playing now;
  ui_now_playing(&now);
  snprintf(out, size, "%s", now.title);
  return out;
}

static void name_row(struct voice_found *out, const char *title, const char *detail) {
  snprintf(out->shown.title, sizeof out->shown.title, "%s", title);
  snprintf(out->shown.detail, sizeof out->shown.detail, "%s", detail);
}
