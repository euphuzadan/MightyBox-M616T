#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ui_guide_internal.h"
#include "voice_results.h"

#define SCHEDULED_LIMIT (UI_SCHEDULE_LIMIT + UI_SERIES_LIMIT)

static int collect_scheduled(const struct voice_sources *sources,
  struct search_scheduled *scheduled, struct scheduled_ref *refs);
static void result_of(const struct search_hit *hit, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, const struct scheduled_ref *refs,
  struct ui_voice_result *result);
static int series_rule_exists(const struct voice_sources *sources, const char *uuid);
static void built_in_game_result(enum ui_place place, struct ui_voice_result *result);
static void setting_result(enum ui_place place, struct ui_voice_result *result);
static void menu_result(enum ui_place place, struct ui_voice_result *result);
static int airing(const struct voice_programme *programme, int64_t now);

int voice_results_catalogue(const struct voice_sources *sources,
  struct voice_catalogue *catalogue) {
  memset(catalogue, 0, sizeof *catalogue);
  catalogue->now = (int64_t)time(NULL);
  struct voice_channel *channels = calloc((size_t)sources->channel_count + 1, sizeof *channels);
  const int event_count = sources->guide ? sources->guide->event_count : 0;
  struct voice_programme *programmes = calloc((size_t)event_count + 1, sizeof *programmes);
  const char **recordings = calloc((size_t)sources->recording_count + 1, sizeof *recordings);
  const int other_room = sources->game_file_count + sources->series_count +
    sources->scheduled_count;
  const char **others = calloc((size_t)other_room + 1, sizeof *others);
  if (!channels || !programmes || !recordings || !others) {
    free(channels);
    free(programmes);
    free(recordings);
    free(others);
    return -1;
  }
  int channel_count = 0;
  for (int i = 0; i < sources->channel_count; i++) {
    const struct ui_channel *channel = &sources->channels[i];
    if (channel->hidden) continue;
    channels[channel_count++] = (struct voice_channel){channel->number, channel->name};
  }
  for (int i = 0; i < sources->recording_count; i++) recordings[i] = sources->recordings[i].title;
  int other_count = 0;
  for (int i = 0; i < sources->game_file_count; i++) {
    others[other_count++] = sources->game_files[i].name;
  }
  for (int i = 0; i < sources->series_count; i++) others[other_count++] = sources->series[i].title;
  for (int i = 0; i < sources->scheduled_count; i++) {
    others[other_count++] = sources->scheduled[i].title;
  }
  catalogue->channels = channels;
  catalogue->channel_count = channel_count;
  catalogue->programmes = programmes;
  catalogue->programme_count = voice_lists_programmes(sources, programmes);
  catalogue->recordings = recordings;
  catalogue->recording_count = sources->recording_count;
  catalogue->other_titles = others;
  catalogue->other_title_count = other_count;
  return 0;
}

void voice_results_free(struct voice_catalogue *catalogue) {
  free((void *)catalogue->channels);
  free((void *)catalogue->programmes);
  free((void *)catalogue->recordings);
  free((void *)catalogue->other_titles);
}

int voice_results_search(const char *query, int games_only,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources,
  struct ui_voice_result *results) {
  static struct search_scheduled scheduled[SCHEDULED_LIMIT];
  static struct scheduled_ref refs[SCHEDULED_LIMIT];
  const char *place_titles[UI_PLACE_COUNT] = {0};
  const char *place_paths[UI_PLACE_COUNT] = {0};
  for (int place = UI_PLACE_NONE + 1; place < UI_PLACE_COUNT; place++) {
    ui_place_name((enum ui_place)place, &place_titles[place], &place_paths[place]);
  }
  if (!ui_kids_in_menu()) place_titles[UI_PLACE_KIDS] = NULL;
  const struct search_sources everywhere = {
    catalogue, scheduled, collect_scheduled(sources, scheduled, refs),
    catalogue->other_titles, sources->game_file_count, place_titles, place_paths,
    games_only, 0,
  };
  struct search_hit hits[UI_VOICE_RESULT_LIMIT];
  const int count = search_everywhere(query, &everywhere, hits, UI_VOICE_RESULT_LIMIT);
  for (int i = 0; i < count; i++) result_of(&hits[i], catalogue, sources, refs, &results[i]);
  return count;
}

static int collect_scheduled(const struct voice_sources *sources,
  struct search_scheduled *scheduled, struct scheduled_ref *refs) {
  int count = 0;
  for (int i = 0; i < sources->series_count && count < SCHEDULED_LIMIT; i++) {
    const struct ui_series_rule *rule = &sources->series[i];
    scheduled[count] = (struct search_scheduled){rule->title,
      rule->upcoming ? rule->next_start : INT64_MAX};
    refs[count++] = (struct scheduled_ref){1, i};
  }
  for (int i = 0; i < sources->scheduled_count && count < SCHEDULED_LIMIT; i++) {
    const struct ui_scheduled *entry = &sources->scheduled[i];
    if (entry->series[0] && series_rule_exists(sources, entry->series)) continue;
    scheduled[count] = (struct search_scheduled){entry->title, entry->start};
    refs[count++] = (struct scheduled_ref){0, i};
  }
  return count;
}

static void result_of(const struct search_hit *hit, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, const struct scheduled_ref *refs,
  struct ui_voice_result *result) {
  memset(result, 0, sizeof *result);
  result->recording = -1;
  switch (hit->item) {
    case SEARCH_CHANNEL:
      voice_result_channel(&catalogue->channels[hit->index], catalogue, result);
      return;
    case SEARCH_PROGRAMME:
      voice_result_programme(&catalogue->programmes[hit->index], catalogue, sources, result);
      return;
    case SEARCH_RECORDING:
    case SEARCH_RECORDING_FOLDER:
      voice_result_recording(hit, catalogue, sources, result);
      return;
    case SEARCH_SCHEDULED:
      voice_result_scheduled(&refs[hit->index], sources, catalogue->now, result);
      return;
    case SEARCH_GAME_FILE:
      voice_result_game_file(&sources->game_files[hit->index], result);
      return;
    case SEARCH_BUILT_IN_GAME:
      built_in_game_result((enum ui_place)hit->index, result);
      return;
    case SEARCH_SETTING:
      setting_result((enum ui_place)hit->index, result);
      return;
    case SEARCH_MENU:
      menu_result((enum ui_place)hit->index, result);
      return;
  }
}

void voice_result_channel(const struct voice_channel *channel,
  const struct voice_catalogue *catalogue, struct ui_voice_result *result) {
  snprintf(result->title, sizeof result->title, "%s", channel->name);
  snprintf(result->detail, sizeof result->detail, "Channel %d", channel->number);
  for (int i = 0; i < catalogue->programme_count; i++) {
    const struct voice_programme *programme = &catalogue->programmes[i];
    if (programme->channel_number != channel->number || !airing(programme, catalogue->now)) {
      continue;
    }
    snprintf(result->detail, sizeof result->detail, "Channel %d \xc2\xb7 %s", channel->number,
      programme->title);
    break;
  }
  result->live_channel = channel->number;
}

void voice_result_programme(const struct voice_programme *programme,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources,
  struct ui_voice_result *result) {
  const int on_now = airing(programme, catalogue->now);
  char when[48];
  char time_text[24];
  ui_guide_format_time(on_now ? programme->stop : programme->start, sources->clock_24_hour, 0,
    time_text, sizeof time_text);
  if (on_now) snprintf(when, sizeof when, "On now until %s", time_text);
  else {
    char day[48];
    ui_guide_format_day(programme->start, catalogue->now, 0, day, sizeof day);
    snprintf(when, sizeof when, "%s %s", day, time_text);
  }
  snprintf(result->title, sizeof result->title, "%s", programme->title);
  snprintf(result->detail, sizeof result->detail, "%s \xc2\xb7 %s", when,
    voice_results_channel_name(sources, programme->channel_number));
  result->event_id = programme->event_id;
  result->live_channel = on_now ? programme->channel_number : 0;
}

void voice_result_recording(const struct search_hit *hit, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct ui_voice_result *result) {
  const struct ui_recording *recording = &sources->recordings[hit->index];
  snprintf(result->title, sizeof result->title, "%s", recording->title);
  if (hit->item == SEARCH_RECORDING_FOLDER) {
    result->kind = UI_VOICE_RESULT_RECORDING_FOLDER;
    snprintf(result->detail, sizeof result->detail, "%d recordings", hit->count);
    snprintf(result->target, sizeof result->target, "%s", recording->title);
    return;
  }
  char day[48];
  ui_guide_format_day(recording->start_time, catalogue->now, 1, day, sizeof day);
  snprintf(result->detail, sizeof result->detail, "Recorded %s", day);
  result->recording = hit->index;
}

void voice_result_scheduled(const struct scheduled_ref *ref, const struct voice_sources *sources,
  int64_t now, struct ui_voice_result *result) {
  result->kind = UI_VOICE_RESULT_SCHEDULED;
  if (ref->series) {
    const struct ui_series_rule *rule = &sources->series[ref->index];
    const char *kind = rule->watch ? UI_WATCHLIST_NAME : "Series";
    snprintf(result->title, sizeof result->title, "%s", rule->title);
    if (rule->upcoming) {
      snprintf(result->detail, sizeof result->detail, "%s \xc2\xb7 %d %s coming up", kind,
        rule->upcoming, rule->upcoming == 1 ? "episode" : "episodes");
    } else {
      snprintf(result->detail, sizeof result->detail, "%s \xc2\xb7 not in the Guide yet", kind);
    }
    snprintf(result->target, sizeof result->target, "%s", rule->uuid);
    return;
  }
  const struct ui_scheduled *entry = &sources->scheduled[ref->index];
  snprintf(result->title, sizeof result->title, "%s", entry->title);
  if (entry->recording_now) snprintf(result->detail, sizeof result->detail, "Recording now");
  else {
    char day[48];
    char time_text[24];
    ui_guide_format_day(entry->start, now, 0, day, sizeof day);
    ui_guide_format_time(entry->start, sources->clock_24_hour, 0, time_text, sizeof time_text);
    snprintf(result->detail, sizeof result->detail, "%s %s \xc2\xb7 %s", day, time_text,
      entry->channel);
  }
  snprintf(result->target, sizeof result->target, "%s", entry->uuid);
}

void voice_result_game_file(const struct ui_game_file *file, struct ui_voice_result *result) {
  result->kind = UI_VOICE_RESULT_GAME;
  snprintf(result->title, sizeof result->title, "%s", file->name);
  snprintf(result->detail, sizeof result->detail, "Your games \xc2\xb7 %s",
    ui_game_system_name(file->system));
  snprintf(result->target, sizeof result->target, "%s", file->path);
}

const char *voice_results_channel_name(const struct voice_sources *sources, int number) {
  for (int i = 0; i < sources->channel_count; i++) {
    if (sources->channels[i].number == number) return sources->channels[i].name;
  }
  return "";
}

static int series_rule_exists(const struct voice_sources *sources, const char *uuid) {
  for (int i = 0; i < sources->series_count; i++) {
    if (!strcmp(sources->series[i].uuid, uuid)) return 1;
  }
  return 0;
}

static void built_in_game_result(enum ui_place place, struct ui_voice_result *result) {
  const char *title;
  const char *path;
  ui_place_name(place, &title, &path);
  result->kind = UI_VOICE_RESULT_GAME;
  result->place = place;
  snprintf(result->title, sizeof result->title, "%s", title);
  snprintf(result->detail, sizeof result->detail, "Built-in game");
}

static void setting_result(enum ui_place place, struct ui_voice_result *result) {
  const char *title;
  const char *path;
  ui_place_name(place, &title, &path);
  result->kind = UI_VOICE_RESULT_SETTING;
  result->place = place;
  snprintf(result->title, sizeof result->title, "%s", title);
  snprintf(result->detail, sizeof result->detail, "%s", path[0] ? path : "Settings");
}

static void menu_result(enum ui_place place, struct ui_voice_result *result) {
  setting_result(place, result);
  result->kind = UI_VOICE_RESULT_MENU;
  snprintf(result->detail, sizeof result->detail, "Main menu");
}

static int airing(const struct voice_programme *programme, int64_t now) {
  return programme->start <= now && programme->stop > now;
}
