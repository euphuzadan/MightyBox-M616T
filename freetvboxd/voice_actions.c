#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bluetooth.h"
#include "settings.h"
#include "search_everywhere.h"
#include "sleep_timer.h"
#include "tv_cec.h"
#include "updates.h"
#include "ui_guide_internal.h"
#include "voice.h"
#include "voice_actions.h"
#include "voice_intent.h"
#include "voice_kit.h"

#define SCHEDULED_LIMIT (UI_SCHEDULE_LIMIT + UI_SERIES_LIMIT)
#define SAY_A_CHANNEL "Say a channel, like \xe2\x80\x9c" "ABC\xe2\x80\x9d"

struct scheduled_ref {
  int series;
  int index;
};

struct search_scope {
  int games_only;
  int spoken;
  int open_best;
  int winner;
};

struct volume_wait {
  unsigned press;
  const char *done;
  int shown_as_taken;
  char heard[UI_TEXT];
};

static struct volume_wait volume_wait;
static struct voice_action_handlers action_handlers;
static struct ui_voice_search shown_search = {.percent = -1};
static int ignoring_utterance;

static void handle_event(const struct voice_event *event, const struct voice_sources *sources);
static int ignore_event(const struct voice_event *event);
static void show_blocked(enum ui_voice_block block);
static void act_on_playback(enum voice_intent_kind kind);
static void go_live(void);
static void zap(int delta);
static void record_this(const struct voice_catalogue *catalogue,
  const struct voice_sources *sources);
static void show_waiting(void);
static void act_on_text(const char *heard, const struct voice_sources *sources);
static void act(const struct voice_intent *intent, const char *heard,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources);
static void tune(int number, const char *heard, const struct voice_sources *sources,
  const struct voice_catalogue *catalogue, const struct voice_intent *intent);
static void confirm_record(const struct voice_programme *programme,
  const struct voice_sources *sources);
static void search(const struct voice_intent *intent, const char *heard,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources);
static void search_typed(const char *query, const struct voice_sources *sources);
static int search_results(const char *query, struct search_scope *scope,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources,
  struct ui_voice_result *results);
static int collect_scheduled(const struct voice_sources *sources,
  struct search_scheduled *scheduled, struct scheduled_ref *refs);
static int series_rule_exists(const struct voice_sources *sources, const char *uuid);
static void result_of(const struct search_hit *hit, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, const struct scheduled_ref *refs,
  struct ui_voice_result *result);
static void channel_result(const struct voice_channel *channel,
  const struct voice_catalogue *catalogue, struct ui_voice_result *result);
static void programme_result(const struct voice_programme *programme,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources,
  struct ui_voice_result *result);
static void recording_result(const struct search_hit *hit, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, struct ui_voice_result *result);
static void scheduled_result(const struct scheduled_ref *ref, const struct voice_sources *sources,
  int64_t now, struct ui_voice_result *result);
static void game_file_result(const struct ui_game_file *file, struct ui_voice_result *result);
static void built_in_game_result(enum ui_place place, struct ui_voice_result *result);
static void setting_result(enum ui_place place, struct ui_voice_result *result);
static void menu_result(enum ui_place place, struct ui_voice_result *result);
static int type_into_field(const char *heard);
static int airing(const struct voice_programme *programme, int64_t now);
static void record(uint32_t event_id, int series);
static void set_sleep_timer(int minutes, const char *heard);
static void remind(const struct voice_programme *programme, const char *heard,
  const struct voice_sources *sources);
static void set_subtitles(int enabled, const char *heard, const struct voice_sources *sources);
static void suggest(const struct voice_intent *intent);
static void no_channel(int number);
static void show_channels(int favourites_only, const char *heard);
static void press_tv_key(uint8_t code, const char *heard, const char *done);
static void show_volume_answer(void);
static void show(enum ui_voice_state state, const char *heard, const char *detail);
static void show_problem(const char *title, const char *detail);
static void publish_search_setting(void);
static void prepare_kit(const struct voice_sources *sources);
static const char *channel_name(const struct voice_sources *sources, int number);
static int build_catalogue(const struct voice_sources *sources, struct voice_catalogue *catalogue);
static void free_catalogue(struct voice_catalogue *catalogue);
static void shown_text(const char *heard, char *out, size_t size);

void voice_actions_start(const struct voice_action_handlers *handlers) {
  action_handlers = *handlers;
  const struct ui_voice_handlers ui_handlers = {record};
  ui_set_voice_handlers(&ui_handlers);
  bluetooth_set_message_handler(voice_note_message);
  voice_start();
}

void voice_actions_apply(const struct voice_sources *sources, int standing_by) {
  publish_search_setting();
  voice_stop_when_off();
  prepare_kit(sources);
  if (standing_by) volume_wait.press = 0;
  show_volume_answer();
  struct voice_event event;
  while (voice_take_event(&event)) {
    if (!standing_by && settings_voice_search()) handle_event(&event, sources);
  }
  char query[UI_TEXT];
  if (!standing_by && ui_search_take_query(query)) search_typed(query, sources);
}

void voice_actions_mic_pressed(void) {
  struct ui_bluetooth bluetooth;
  bluetooth_copy(&bluetooth);
  if (bluetooth.connected || bluetooth.pairing || !settings_voice_search()) return;
  if (ui_voice_blocked() != UI_VOICE_BLOCK_NONE) return;
  if (!bluetooth.running || !bluetooth.available) show(UI_VOICE_NO_BLUETOOTH, "", "");
  else show(bluetooth.paired ? UI_VOICE_NOT_CONNECTED : UI_VOICE_NOT_PAIRED, "", "");
}

static void handle_event(const struct voice_event *event, const struct voice_sources *sources) {
  volume_wait.press = 0;
  if (ignore_event(event)) return;
  switch (event->kind) {
    case VOICE_EVENT_LISTENING:
      if (voice_kit_state() == KIT_READY) show(UI_VOICE_LISTENING, "", "");
      else show_waiting();
      return;
    case VOICE_EVENT_LEVEL:
      ui_voice_set_level(event->level);
      return;
    case VOICE_EVENT_WORKING:
      show(UI_VOICE_WORKING, "", "");
      return;
    case VOICE_EVENT_TEXT:
      if (!type_into_field(event->text)) act_on_text(event->text, sources);
      return;
    case VOICE_EVENT_NO_SPEECH:
      show(UI_VOICE_NO_SPEECH, "", "");
      return;
    case VOICE_EVENT_UNAVAILABLE:
      show_waiting();
      return;
    case VOICE_EVENT_FAILED:
      show_problem("Voice search failed", "Hold the mic button and try again");
      return;
  }
}

static int ignore_event(const struct voice_event *event) {
  if (event->kind == VOICE_EVENT_LISTENING) {
    const enum ui_voice_block block = ui_voice_blocked();
    ignoring_utterance = block != UI_VOICE_BLOCK_NONE;
    if (ignoring_utterance) show_blocked(block);
    return ignoring_utterance;
  }
  if (!ignoring_utterance) return 0;
  const int finished = event->kind != VOICE_EVENT_LEVEL && event->kind != VOICE_EVENT_WORKING;
  if (finished) ignoring_utterance = 0;
  return 1;
}

static void show_blocked(enum ui_voice_block block) {
  if (block == UI_VOICE_BLOCK_QUESTION) {
    show_problem("Voice search is off for this question", "Choose an answer with the remote");
  }
}

static void show_waiting(void) {
  const enum kit_state kit = voice_kit_state();
  if (kit == KIT_READY) {
    show_problem("Voice search is starting", "Try again in a moment");
    return;
  }
  if (kit == KIT_FAILED) {
    show_problem("Voice search couldn't set up", "Check the internet connection, then try again");
    return;
  }
  struct ui_voice_view view = {.state = UI_VOICE_DOWNLOADING, .level = voice_kit_percent()};
  ui_voice_show(&view);
}

static void act_on_text(const char *heard, const struct voice_sources *sources) {
  struct voice_catalogue catalogue;
  if (build_catalogue(sources, &catalogue)) return;
  struct voice_intent intent;
  voice_intent_match(heard, &catalogue, &intent);
  printf("FREETVBOXD VOICE HEARD=\"%s\" INTENT=%d CHANNEL=%d PROGRAMME=%d SCORE=%d QUERY=\"%s\"\n",
    heard, intent.kind, intent.channel_number, intent.programme, intent.score, intent.query);
  act(&intent, heard, &catalogue, sources);
  free_catalogue(&catalogue);
}

static void act(const struct voice_intent *intent, const char *heard,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources) {
  switch (intent->kind) {
    case VOICE_INTENT_NOTHING:
      show(UI_VOICE_NO_SPEECH, "", "");
      return;
    case VOICE_INTENT_TUNE:
      tune(intent->channel_number, heard, sources, catalogue, intent);
      return;
    case VOICE_INTENT_RECORD:
      confirm_record(&catalogue->programmes[intent->programme], sources);
      return;
    case VOICE_INTENT_SEARCH:
      search(intent, heard, catalogue, sources);
      return;
    case VOICE_INTENT_OPEN:
      ui_open_place(intent->place);
      return;
    case VOICE_INTENT_WHATS_ON:
      ui_voice_hide();
      if (!ui_show_now_playing()) ui_open_place(UI_PLACE_GUIDE);
      return;
    case VOICE_INTENT_UNCLEAR:
      show(UI_VOICE_NO_MATCH, heard, "");
      return;
    case VOICE_INTENT_PAUSE:
    case VOICE_INTENT_PLAY:
    case VOICE_INTENT_STOP:
    case VOICE_INTENT_BACK:
      act_on_playback(intent->kind);
      return;
    case VOICE_INTENT_LIVE:
      go_live();
      return;
    case VOICE_INTENT_CHANNEL_UP:
    case VOICE_INTENT_CHANNEL_DOWN:
      zap(intent->kind == VOICE_INTENT_CHANNEL_UP ? 1 : -1);
      return;
    case VOICE_INTENT_RECORD_THIS:
      record_this(catalogue, sources);
      return;
    case VOICE_INTENT_SUBTITLES_ON:
    case VOICE_INTENT_SUBTITLES_OFF:
      set_subtitles(intent->kind == VOICE_INTENT_SUBTITLES_ON, heard, sources);
      return;
    case VOICE_INTENT_VOLUME_UP:
      press_tv_key(TV_CEC_VOLUME_UP, heard, "TV volume up");
      return;
    case VOICE_INTENT_VOLUME_DOWN:
      press_tv_key(TV_CEC_VOLUME_DOWN, heard, "TV volume down");
      return;
    case VOICE_INTENT_MUTE:
      press_tv_key(TV_CEC_MUTE, heard, "TV mute");
      return;
    case VOICE_INTENT_UNMUTE:
      press_tv_key(TV_CEC_MUTE, heard, "TV unmute");
      return;
    case VOICE_INTENT_SLEEP:
      set_sleep_timer(intent->minutes, heard);
      return;
    case VOICE_INTENT_REMIND:
      remind(&catalogue->programmes[intent->programme], heard, sources);
      return;
    case VOICE_INTENT_SUGGEST:
      suggest(intent);
      return;
    case VOICE_INTENT_NO_CHANNEL:
      no_channel(intent->channel_number);
      return;
    case VOICE_INTENT_FAVOURITES_ONLY:
    case VOICE_INTENT_ALL_CHANNELS:
      show_channels(intent->kind == VOICE_INTENT_FAVOURITES_ONLY, heard);
      return;
  }
}

static void tune(int number, const char *heard, const struct voice_sources *sources,
  const struct voice_catalogue *catalogue, const struct voice_intent *intent) {
  if (!ui_watch_channel(number)) {
    search(intent, heard, catalogue, sources);
    return;
  }
  ui_voice_hide();
}

static void act_on_playback(enum voice_intent_kind kind) {
  ui_voice_hide();
  if (kind == VOICE_INTENT_BACK) {
    ui_apply_key(UI_KEY_BACK);
    return;
  }
  const enum ui_playback command = kind == VOICE_INTENT_PAUSE ? UI_PLAYBACK_PAUSE
    : kind == VOICE_INTENT_PLAY ? UI_PLAYBACK_PLAY
    : UI_PLAYBACK_STOP;
  if (!ui_playback(command)) show_problem("Nothing is playing", SAY_A_CHANNEL);
}

static void go_live(void) {
  if (ui_live_behind_menu()) ui_open_place(UI_PLACE_LIVE_TV);
  if (!ui_return_to_live()) ui_open_place(UI_PLACE_LIVE_TV);
}

static void zap(int delta) {
  ui_voice_hide();
  if (!ui_zap_channel(delta)) show_problem("No channel to change", SAY_A_CHANNEL);
}

static void record_this(const struct voice_catalogue *catalogue,
  const struct voice_sources *sources) {
  const int number = ui_watched_channel_number();
  if (number < 0) {
    show_problem("Nothing to record", "Say \xe2\x80\x9crecord\xe2\x80\x9d and a programme name");
    return;
  }
  for (int i = 0; i < catalogue->programme_count; i++) {
    const struct voice_programme *programme = &catalogue->programmes[i];
    const int on_now = programme->start <= catalogue->now && programme->stop > catalogue->now;
    if (programme->channel_number != number || !on_now) continue;
    confirm_record(programme, sources);
    return;
  }
  show_problem("Nothing to record", "No programme information for this channel");
}

static void confirm_record(const struct voice_programme *programme,
  const struct voice_sources *sources) {
  char day[48];
  char span[48];
  char when[UI_LONG_TEXT];
  ui_guide_format_day(programme->start, (int64_t)time(NULL), 0, day, sizeof day);
  ui_guide_format_span(programme->start, programme->stop, sources->clock_24_hour, span,
    sizeof span);
  snprintf(when, sizeof when, "%s %s \xc2\xb7 %s", day, span,
    channel_name(sources, programme->channel_number));
  ui_voice_confirm_record(programme->title, when, programme->event_id);
}

static int airing(const struct voice_programme *programme, int64_t now) {
  return programme->start <= now && programme->stop > now;
}

static void search(const struct voice_intent *intent, const char *heard,
  const struct voice_catalogue *catalogue, const struct voice_sources *sources) {
  struct ui_voice_result results[UI_VOICE_RESULT_LIMIT] = {0};
  struct search_scope scope = {.spoken = 1, .open_best = intent->open_best};
  const int used = search_results(intent->query, &scope, catalogue, sources, results);
  if (!used && intent->place != UI_PLACE_NONE) {
    suggest(intent);
    return;
  }
  char shown[VOICE_TEXT_BYTES];
  shown_text(heard, shown, sizeof shown);
  printf("FREETVBOXD VOICE RESULTS COUNT=%d TOP=\"%s\" OPENED=%d\n", used,
    used ? results[scope.winner >= 0 ? scope.winner : 0].title : "", scope.winner >= 0);
  if (scope.winner >= 0) {
    ui_voice_open_winner(shown, results, used, scope.winner);
    return;
  }
  ui_voice_show_results(shown, results, used);
}

static void search_typed(const char *query, const struct voice_sources *sources) {
  struct ui_voice_result results[UI_VOICE_RESULT_LIMIT] = {0};
  int used = 0;
  struct voice_catalogue catalogue;
  if (query[0] && !build_catalogue(sources, &catalogue)) {
    struct search_scope scope = {.games_only = ui_search_games_only()};
    used = search_results(query, &scope, &catalogue, sources, results);
    free_catalogue(&catalogue);
  }
  ui_search_show_results(query, results, used);
}

static int search_results(const char *query, struct search_scope *scope,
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
    scope->games_only, scope->spoken,
  };
  struct search_hit hits[UI_VOICE_RESULT_LIMIT];
  const int count = search_everywhere(query, &everywhere, hits, UI_VOICE_RESULT_LIMIT);
  scope->winner = scope->open_best ? search_clear_winner(hits, count) : -1;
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

static int series_rule_exists(const struct voice_sources *sources, const char *uuid) {
  for (int i = 0; i < sources->series_count; i++) {
    if (!strcmp(sources->series[i].uuid, uuid)) return 1;
  }
  return 0;
}

static void result_of(const struct search_hit *hit, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources, const struct scheduled_ref *refs,
  struct ui_voice_result *result) {
  memset(result, 0, sizeof *result);
  result->recording = -1;
  switch (hit->item) {
    case SEARCH_CHANNEL:
      channel_result(&catalogue->channels[hit->index], catalogue, result);
      return;
    case SEARCH_PROGRAMME:
      programme_result(&catalogue->programmes[hit->index], catalogue, sources, result);
      return;
    case SEARCH_RECORDING:
    case SEARCH_RECORDING_FOLDER:
      recording_result(hit, catalogue, sources, result);
      return;
    case SEARCH_SCHEDULED:
      scheduled_result(&refs[hit->index], sources, catalogue->now, result);
      return;
    case SEARCH_GAME_FILE:
      game_file_result(&sources->game_files[hit->index], result);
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

static void channel_result(const struct voice_channel *channel,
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

static void programme_result(const struct voice_programme *programme,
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
    channel_name(sources, programme->channel_number));
  result->event_id = programme->event_id;
  result->live_channel = on_now ? programme->channel_number : 0;
}

static void recording_result(const struct search_hit *hit, const struct voice_catalogue *catalogue,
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

static void scheduled_result(const struct scheduled_ref *ref, const struct voice_sources *sources,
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

static void game_file_result(const struct ui_game_file *file, struct ui_voice_result *result) {
  result->kind = UI_VOICE_RESULT_GAME;
  snprintf(result->title, sizeof result->title, "%s", file->name);
  snprintf(result->detail, sizeof result->detail, "Your games \xc2\xb7 %s",
    ui_game_system_name(file->system));
  snprintf(result->target, sizeof result->target, "%s", file->path);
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

static int type_into_field(const char *heard) {
  struct ui_text_field field;
  ui_text_field_current(&field);
  if (!field.active) return 0;
  char words[VOICE_TEXT_BYTES];
  shown_text(heard, words, sizeof words);
  memset(&field, 0, sizeof field);
  show(UI_VOICE_HIDDEN, "", "");
  if (!words[0]) {
    show(UI_VOICE_NO_SPEECH, "", "");
    return 1;
  }
  ui_text_field_add_words(words);
  memset(words, 0, sizeof words);
  return 1;
}

static void record(uint32_t event_id, int series) {
  if (action_handlers.record) {
    action_handlers.record(series ? UI_GUIDE_RECORD_SERIES : UI_GUIDE_RECORD, event_id);
  }
  show(UI_VOICE_DONE, "", series ? "Series recording set" : "Recording set");
}

static void set_sleep_timer(int minutes, const char *heard) {
  if (minutes == VOICE_SLEEP_CHOOSE) {
    ui_voice_hide();
    ui_open_sleep_timer();
    return;
  }
  const int chosen = sleep_timer_choice(minutes);
  if (action_handlers.set_sleep_timer) action_handlers.set_sleep_timer(chosen);
  char detail[UI_TEXT];
  if (chosen) snprintf(detail, sizeof detail, "Standby in %d minutes", chosen);
  else snprintf(detail, sizeof detail, "Sleep timer off");
  show(UI_VOICE_DONE, heard, detail);
}

static void remind(const struct voice_programme *programme, const char *heard,
  const struct voice_sources *sources) {
  struct ui_reminder reminder = {
    .start = programme->start,
    .stop = programme->stop,
    .channel_number = programme->channel_number,
    .event_id = programme->event_id,
  };
  snprintf(reminder.channel, sizeof reminder.channel, "%s",
    channel_name(sources, programme->channel_number));
  snprintf(reminder.title, sizeof reminder.title, "%s", programme->title);
  if (action_handlers.add_reminder) action_handlers.add_reminder(&reminder);
  char day[48];
  char start[24];
  char detail[UI_TEXT];
  ui_guide_format_day(programme->start, (int64_t)time(NULL), 0, day, sizeof day);
  ui_guide_format_time(programme->start, sources->clock_24_hour, 0, start, sizeof start);
  snprintf(detail, sizeof detail, "Reminder set \xc2\xb7 %s %s", day, start);
  show(UI_VOICE_DONE, heard, detail);
}

static void set_subtitles(int enabled, const char *heard, const struct voice_sources *sources) {
  if (action_handlers.set_subtitles) action_handlers.set_subtitles(enabled);
  ui_set_subtitle_settings(enabled, sources->prefer_audio_description);
  if (ui_watching()) {
    ui_voice_hide();
    return;
  }
  show(UI_VOICE_DONE, heard, enabled ? "Subtitles on" : "Subtitles off");
}

static void suggest(const struct voice_intent *intent) {
  char note[UI_TEXT] = "";
  const int number = intent->channel_number;
  if (number > 0) snprintf(note, sizeof note, "No channel %d", number);
  ui_voice_confirm_place(intent->place, note);
}

static void no_channel(int number) {
  char title[UI_TEXT];
  snprintf(title, sizeof title, "No channel %d", number);
  show_problem(title, SAY_A_CHANNEL);
}

static void show_channels(int favourites_only, const char *heard) {
  if (ui_show_favourites_only(favourites_only)) {
    show(UI_VOICE_DONE, heard, favourites_only ? "Favourites only" : "All channels");
    return;
  }
  ui_open_place(favourites_only ? ui_favourites_place() : UI_PLACE_LIVE_TV);
}

static void press_tv_key(uint8_t code, const char *heard, const char *done) {
  volume_wait = (struct volume_wait){.press = tv_cec_press_tv_key(code), .done = done};
  shown_text(heard, volume_wait.heard, sizeof volume_wait.heard);
  show_volume_answer();
}

static void show_volume_answer(void) {
  if (!volume_wait.press) return;
  const enum tv_volume_answer answer = tv_cec_volume_answer(volume_wait.press);
  if (answer == TV_VOLUME_WAITING) return;
  if (answer == TV_VOLUME_NOT_REFUSED) {
    if (!volume_wait.shown_as_taken) show(UI_VOICE_DONE, volume_wait.heard, volume_wait.done);
    volume_wait.shown_as_taken = 1;
    return;
  }
  volume_wait.press = 0;
  show_problem(answer == TV_VOLUME_REFUSED
    ? "No volume by voice on this TV"
    : "TV volume unavailable", "Use the TV remote for volume control");
}

static void show(enum ui_voice_state state, const char *heard, const char *detail) {
  struct ui_voice_view view = {.state = state};
  shown_text(heard, view.heard, sizeof view.heard);
  snprintf(view.detail, sizeof view.detail, "%s", detail);
  ui_voice_show(&view);
}

static void show_problem(const char *title, const char *detail) {
  struct ui_voice_view view = {.state = UI_VOICE_PROBLEM};
  snprintf(view.heard, sizeof view.heard, "%s", title);
  snprintf(view.detail, sizeof view.detail, "%s", detail);
  ui_voice_show(&view);
}

static void publish_search_setting(void) {
  const enum kit_state kit = voice_kit_state();
  const struct ui_voice_search fresh = {
    settings_voice_search(),
    kit == KIT_READY ? UI_VOICE_KIT_READY
      : kit == KIT_DOWNLOADING ? UI_VOICE_KIT_DOWNLOADING
      : UI_VOICE_KIT_MISSING,
    kit == KIT_DOWNLOADING ? voice_kit_percent() : 0,
  };
  if (!memcmp(&fresh, &shown_search, sizeof fresh)) return;
  shown_search = fresh;
  ui_set_voice_search(&fresh);
}

static void prepare_kit(const struct voice_sources *sources) {
  if (!settings_voice_search() || sources->recording_now || !updates_clock_synced()) return;
  const enum kit_state kit = voice_kit_state();
  if (kit == KIT_READY || kit == KIT_DOWNLOADING) return;
  struct ui_bluetooth bluetooth;
  bluetooth_copy(&bluetooth);
  if (bluetooth.paired && bluetooth.voice) voice_kit_request();
}

static const char *channel_name(const struct voice_sources *sources, int number) {
  for (int i = 0; i < sources->channel_count; i++) {
    if (sources->channels[i].number == number) return sources->channels[i].name;
  }
  return "";
}

static int build_catalogue(const struct voice_sources *sources, struct voice_catalogue *catalogue) {
  memset(catalogue, 0, sizeof *catalogue);
  catalogue->now = (int64_t)time(NULL);
  struct voice_channel *channels = calloc((size_t)sources->channel_count + 1, sizeof *channels);
  const struct ui_guide *guide = sources->guide;
  const int event_count = guide ? guide->event_count : 0;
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
  for (int i = 0; i < sources->channel_count; i++) {
    channels[i] = (struct voice_channel){sources->channels[i].number, sources->channels[i].name};
  }
  for (int i = 0; i < event_count; i++) {
    const struct ui_guide_event *event = &guide->events[i];
    const char *title = event->title < guide->text_size ? guide->text + event->title : "";
    const int number = event->channel < guide->channel_count
      ? guide->channels[event->channel].number
      : 0;
    programmes[i] = (struct voice_programme){title, number, event->start, event->stop, event->id};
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
  catalogue->channel_count = sources->channel_count;
  catalogue->programmes = programmes;
  catalogue->programme_count = event_count;
  catalogue->recordings = recordings;
  catalogue->recording_count = sources->recording_count;
  catalogue->other_titles = others;
  catalogue->other_title_count = other_count;
  return 0;
}

static void free_catalogue(struct voice_catalogue *catalogue) {
  free((void *)catalogue->channels);
  free((void *)catalogue->programmes);
  free((void *)catalogue->recordings);
  free((void *)catalogue->other_titles);
}

static void shown_text(const char *heard, char *out, size_t size) {
  size_t length = strlen(heard);
  while (length && strchr(" .,!?", heard[length - 1])) length--;
  snprintf(out, size, "%.*s", (int)length, heard);
}
