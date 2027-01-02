#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bluetooth.h"
#include "settings.h"
#include "sleep_timer.h"
#include "tv_cec.h"
#include "updates.h"
#include "ui_agent.h"
#include "ui_guide_internal.h"
#include "voice.h"
#include "voice_actions.h"
#include "voice_kit.h"
#include "voice_rank_thread.h"
#include "voice_rows.h"
#include "voice_undo.h"
#include "voice_use.h"
#include "volume.h"

#define VOICE_RANKING_LINE 1280
#define CHOSEN_LIMIT 8
#define SAY_A_CHANNEL "Say a channel, like \xe2\x80\x9c" "ABC\xe2\x80\x9d"

enum volume_words { VOLUME_TELLS_DONE, VOLUME_TELLS_REFUSAL };

struct volume_wait {
  unsigned press;
  const char *done;
  int shown_as_taken;
  enum volume_words words;
  char heard[UI_TEXT];
};

struct shown_list {
  struct voice_row rows[VOICE_RANK_ROWS];
  int count;
  int chosen[CHOSEN_LIMIT];
  int chosen_count;
};

struct doing {
  const struct voice_row *row;
  const struct voice_found *found;
  const struct voice_sources *sources;
  int at_once;
};

static struct volume_wait volume_wait;
static struct voice_action_handlers action_handlers;
static struct ui_voice_search shown_search = {.percent = -1};
static int ignoring_utterance;
static int lists_changed = 1;
static char asked_text[VOICE_TEXT_BYTES];
static int answer_waits;
static struct voice_state at_press;
static int could_lose_place;
static struct shown_list list;
static struct voice_undo_note undo_note;
static int undo_asked;
static enum volume_order undo_order;
static volatile unsigned volume_presses;

static void forget_everything(void);
static void forget_answer(void);
static void handle_event(const struct voice_event *event, const struct voice_sources *sources);
static int ignore_event(const struct voice_event *event);
static void show_blocked(enum ui_voice_block block);
static void show_waiting(void);
static void ask(const char *heard, const struct voice_sources *sources);
static void offer_changed_lists(const struct voice_sources *sources);
static void describe_situation(const struct voice_sources *sources,
  struct voice_situation *situation);
static void take_answer(const struct voice_sources *sources);
static void note_press(void);
static int other_thing_plays(void);
static void follow(const struct voice_answer *answer, const struct voice_sources *sources);
static int titles_for(const struct voice_row *rows, int count, const struct voice_sources *sources,
  struct voice_catalogue *catalogue);
static int asks_pin(const struct voice_row *row);
static void tell_not_now(enum voice_action action);
static int act_at_once(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources);
static void open_list(const struct voice_answer *answer, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources);
static void note_chosen(int row);
static void do_chosen(const struct voice_sources *sources);
static void do_chosen_row(const struct voice_row *row, const struct voice_sources *sources);
static void count_use(const struct voice_row *row, const struct voice_state *after);
static void take_state(struct voice_state *out);
static const char *done_words(const struct voice_row *row, const struct voice_state *after);
static int do_row(const struct doing *doing);
static int do_action(const struct doing *doing);
static int do_programme(const struct doing *doing);
static int open_place(const struct voice_row *row);
static int open_result(const struct ui_voice_result *result, const struct voice_row *row);
static int playback(enum ui_playback command);
static void go_live(void);
static int zap(int delta);
static void note_undo(void);
static void close_old_undo(void);
static void undo_if_asked(const struct voice_sources *sources);
static void undo(const struct voice_sources *sources);
static void undo_press(void);
static void search_typed(const char *query, const struct voice_sources *sources);
static int type_into_field(const char *heard);
static void record(uint32_t event_id, int series);
static void set_sleep_timer(int minutes);
static void remind(const struct voice_programme *programme,
  const struct voice_sources *sources);
static void set_subtitles(int enabled, const struct voice_sources *sources);
static void choose_subtitles(int enabled, const struct voice_sources *sources);
static void no_channel(int number);
static void show_channels(int favourites_only);
static int is_volume(enum voice_action action);
static enum volume_order mute_order(enum voice_mute_name said);
static enum volume_order other_way(enum volume_order order);
static const char *volume_done(const struct voice_row *row);
static void change_volume(enum volume_order order, const struct doing *doing);
static void show_volume_answer(void);
static void tell_volume_done(void);
static void show(enum ui_voice_state state, const char *heard, const char *detail);
static void show_problem(const char *title, const char *detail);
static void publish_search_setting(void);
static void prepare_kit(const struct voice_sources *sources);
static void shown_text(const char *heard, char *out, size_t size);

void voice_actions_start(const struct voice_action_handlers *handlers, const char *use_path) {
  action_handlers = *handlers;
  ui_set_voice_list_handlers(&(struct ui_voice_list_handlers){note_chosen, note_undo});
  bluetooth_set_message_handler(voice_note_message);
  voice_use_load(use_path);
  voice_start();
  if (voice_rank_start()) printf("FREETVBOXD VOICE RANK THREAD=failed\n");
}

void voice_actions_apply(const struct voice_sources *sources, int standing_by) {
  publish_search_setting();
  voice_stop_when_off();
  prepare_kit(sources);
  if (standing_by) forget_everything();
  show_volume_answer();
  take_answer(sources);
  do_chosen(sources);
  undo_if_asked(sources);
  close_old_undo();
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

int voice_actions_heard_now(void) {
  struct ui_bluetooth remote;
  bluetooth_copy(&remote);
  const int has_mic = remote.running && remote.available && remote.paired && remote.voice;
  return has_mic && settings_voice_search() && voice_kit_state() == KIT_READY &&
    ui_voice_blocked() == UI_VOICE_BLOCK_NONE;
}

void voice_actions_lists_changed(void) {
  lists_changed = 1;
}

void voice_actions_volume_pressed(void) {
  __sync_fetch_and_add(&volume_presses, 1);
}

void voice_actions_volume_key(void) {
  voice_actions_volume_pressed();
  if (ui_voice_listening() || ui_voice_working()) ui_voice_hide();
}

static void forget_everything(void) {
  volume_wait.press = 0;
  list.chosen_count = 0;
  undo_asked = 0;
  forget_answer();
}

static void forget_answer(void) {
  if (answer_waits) voice_rank_forget();
  answer_waits = 0;
}

static void handle_event(const struct voice_event *event, const struct voice_sources *sources) {
  if (event->kind != VOICE_EVENT_LEVEL) volume_wait.press = 0;
  if (ignore_event(event)) return;
  switch (event->kind) {
    case VOICE_EVENT_LISTENING:
      forget_answer();
      note_press();
      if (voice_kit_state() == KIT_READY) show(UI_VOICE_LISTENING, "", "");
      else show_waiting();
      offer_changed_lists(sources);
      return;
    case VOICE_EVENT_LEVEL:
      ui_voice_set_level(event->level);
      return;
    case VOICE_EVENT_WORKING:
      ignoring_utterance = !ui_voice_listening() && !ui_voice_in_field();
      if (!ignoring_utterance) show(UI_VOICE_WORKING, "", "");
      return;
    case VOICE_EVENT_TEXT:
      if (!type_into_field(event->text)) ask(event->text, sources);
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

static void ask(const char *heard, const struct voice_sources *sources) {
  static struct voice_situation situation;
  if (!ui_voice_working() || ui_voice_blocked() != UI_VOICE_BLOCK_NONE) {
    show(UI_VOICE_HIDDEN, "", "");
    return;
  }
  char words[VOICE_TEXT_BYTES];
  shown_text(heard, words, sizeof words);
  if (!words[0]) {
    show(UI_VOICE_NO_SPEECH, "", "");
    return;
  }
  offer_changed_lists(sources);
  describe_situation(sources, &situation);
  snprintf(asked_text, sizeof asked_text, "%s", heard);
  answer_waits = 1;
  if (voice_rank_start() || voice_rank_ask(heard, &situation)) {
    answer_waits = 0;
    show_problem("Voice search is not ready", "Try again in a moment");
  } else take_answer(sources);
}

static void offer_changed_lists(const struct voice_sources *sources) {
  if (lists_changed) lists_changed = voice_lists_offer(sources) != 0;
}

static void describe_situation(const struct voice_sources *sources,
  struct voice_situation *situation) {
  static const enum voice_spot spots[] = {
    [UI_VOICE_SPOT_MENU] = VOICE_SPOT_MENU, [UI_VOICE_SPOT_LIVE_TV] = VOICE_SPOT_LIVE_TV,
    [UI_VOICE_SPOT_GUIDE] = VOICE_SPOT_GUIDE,
    [UI_VOICE_SPOT_RECORDINGS] = VOICE_SPOT_RECORDINGS,
    [UI_VOICE_SPOT_SETTINGS] = VOICE_SPOT_SETTINGS,
  };
  struct ui_voice_scene scene;
  ui_voice_scene(&scene);
  *situation = (struct voice_situation){.spot = spots[scene.spot], .playing = scene.playing,
    .place_can_be_lost = scene.place_can_be_lost,
    .picture_in_picture = scene.picture_in_picture, .settings_locked = scene.settings_locked,
    .now = (int64_t)time(NULL)};
  situation->use_count = voice_use_copy(situation->use, VOICE_USE_LIMIT);
  const struct ui_guide_event *on_now = voice_lists_on_now(sources->guide,
    ui_watched_channel_number(), situation->now);
  if (!on_now) return;
  snprintf(situation->on_now, sizeof situation->on_now, "%s",
    voice_lists_event_title(sources->guide, on_now));
}

static void take_answer(const struct voice_sources *sources) {
  static struct voice_answer answer;
  if (!answer_waits) return;
  if (ui_voice_blocked() != UI_VOICE_BLOCK_NONE) ui_voice_hide();
  if (!ui_voice_working()) {
    forget_answer();
    return;
  }
  if (!voice_rank_take(&answer)) return;
  answer_waits = 0;
  if (other_thing_plays()) {
    ui_voice_hide();
    return;
  }
  follow(&answer, sources);
}

static void note_press(void) {
  struct ui_voice_scene scene;
  ui_voice_scene(&scene);
  could_lose_place = scene.place_can_be_lost;
  take_state(&at_press);
}

static int other_thing_plays(void) {
  const struct voice_state before = at_press;
  const int could = could_lose_place;
  note_press();
  return strcmp(before.playing, at_press.playing) || could != could_lose_place;
}

static void follow(const struct voice_answer *answer, const struct voice_sources *sources) {
  char line[VOICE_RANKING_LINE];
  voice_answer_line(asked_text, answer, line, sizeof line);
  printf("FREETVBOXD %s\n", line);
  const int acts = answer->decision == VOICE_ACT && !asks_pin(&answer->rows[0]);
  struct voice_catalogue catalogue;
  if (titles_for(answer->rows, acts ? 1 : answer->row_count, sources, &catalogue)) {
    show(UI_VOICE_NO_MATCH, asked_text, "");
    return;
  }
  if (answer->decision == VOICE_NO_MATCH) show(UI_VOICE_NO_MATCH, asked_text, "");
  else if (answer->decision == VOICE_NOT_NOW) tell_not_now(answer->rows[0].action);
  else if (answer->decision == VOICE_NO_CHANNEL) no_channel(answer->channel_number);
  else if (!acts) open_list(answer, &catalogue, sources);
  else if (!act_at_once(&answer->rows[0], &catalogue, sources)) {
    show(UI_VOICE_NO_MATCH, asked_text, "");
  }
  voice_results_free(&catalogue);
}

static int titles_for(const struct voice_row *rows, int count, const struct voice_sources *sources,
  struct voice_catalogue *catalogue) {
  for (int i = 0; i < count; i++) {
    const int fixed = rows[i].kind == VOICE_KIND_ACTION || rows[i].kind == VOICE_KIND_PAGE ||
      rows[i].kind == VOICE_KIND_SETTING;
    if (!fixed) return voice_results_catalogue(sources, catalogue);
  }
  *catalogue = (struct voice_catalogue){.now = (int64_t)time(NULL)};
  return 0;
}

static int asks_pin(const struct voice_row *row) {
  const int number = row->kind == VOICE_KIND_CHANNEL ? row->channel_number
    : row->action == VOICE_ACTION_CHANNEL_UP ? ui_zap_number(1)
    : row->action == VOICE_ACTION_CHANNEL_DOWN ? ui_zap_number(-1) : -1;
  return number > 0 && ui_channel_asks_pin(number);
}

static void tell_not_now(enum voice_action action) {
  if (action == VOICE_ACTION_RECORD) {
    show_problem("Nothing to record", ui_watched_channel_number() < 0
      ? "Say \xe2\x80\x9crecord\xe2\x80\x9d and a programme name"
      : "No programme information for this channel");
    return;
  }
  ui_voice_hide();
  const enum ui_playback command = action == VOICE_ACTION_PAUSE ? UI_PLAYBACK_PAUSE
    : UI_PLAYBACK_PLAY;
  if (!ui_pip_open() || !ui_playback(command)) show_problem("Nothing is playing", SAY_A_CHANNEL);
}

static int act_at_once(const struct voice_row *row, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources) {
  static struct voice_found found;
  if (!voice_rows_find(row, catalogue, sources, &found)) return 0;
  struct voice_undo_note note = {.action = row->action, .undo = row->undo};
  if (row->action != VOICE_ACTION_BACK) ui_make_room_for_voice_list();
  ui_voice_hide();
  take_state(&note.before);
  do_row(&(struct doing){row, &found, sources, 1});
  take_state(&note.written);
  const int opened_page = note.undo == VOICE_UNDO_VALUE_BEFORE && !voice_undo_possible(&note);
  if (opened_page) note.undo = VOICE_UNDO_PICTURE_AGAIN;
  undo_note = note;
  if (voice_undo_possible(&note)) ui_voice_show_undo(done_words(row, &note.written));
  show_volume_answer();
  return 1;
}

static void open_list(const struct voice_answer *answer, const struct voice_catalogue *catalogue,
  const struct voice_sources *sources) {
  static struct ui_voice_list_row shown[VOICE_RANK_ROWS];
  static struct voice_found found;
  list.count = 0;
  list.chosen_count = 0;
  for (int i = 0; i < answer->row_count; i++) {
    if (!voice_rows_find(&answer->rows[i], catalogue, sources, &found)) continue;
    shown[list.count] = found.shown;
    list.rows[list.count] = answer->rows[i];
    list.rows[list.count++].event_id = found.programme.event_id;
  }
  char words[VOICE_TEXT_BYTES];
  shown_text(asked_text, words, sizeof words);
  if (!list.count) show(UI_VOICE_NO_MATCH, words, "");
  else if (!ui_voice_list_open(words, shown, list.count)) ui_voice_hide();
}

static void note_chosen(int row) {
  if (row < 0 || row >= list.count || list.chosen_count == CHOSEN_LIMIT) return;
  list.chosen[list.chosen_count++] = row;
}

static void do_chosen(const struct voice_sources *sources) {
  const int count = list.chosen_count;
  list.chosen_count = 0;
  for (int i = 0; i < count; i++) do_chosen_row(&list.rows[list.chosen[i]], sources);
}

static void do_chosen_row(const struct voice_row *row, const struct voice_sources *sources) {
  static struct voice_found found;
  struct voice_catalogue catalogue;
  if (titles_for(row, 1, sources, &catalogue)) return;
  const int there = voice_rows_find(row, &catalogue, sources, &found);
  const int done = there && do_row(&(struct doing){row, &found, sources, 0});
  voice_results_free(&catalogue);
  struct voice_state after;
  take_state(&after);
  if (done) count_use(row, &after);
  if (!there) ui_show_refusal("That's no longer available");
}

static void count_use(const struct voice_row *row, const struct voice_state *after) {
  const int blocked = row->kind == VOICE_KIND_CHANNEL &&
    ui_channel_number_blocked(row->channel_number);
  if (!blocked && !after->asks_pin) voice_use_note(row->key);
}

static void take_state(struct voice_state *out) {
  struct ui_voice_scene scene;
  struct ui_now_playing now;
  ui_voice_scene(&scene);
  ui_now_playing(&now);
  *out = (struct voice_state){.volume_presses = volume_presses, .paused = now.paused,
    .playback_asks = scene.playback_asks,
    .full_screen = scene.full_screen, .channel = ui_watched_channel_number(),
    .asks_pin = scene.asks_pin, .subtitles = settings_subtitles(),
    .favourites_radio = scene.favourites_radio, .favourites_only = scene.favourites_only,
    .game = scene.game};
  if (now.kind == UI_PLAYING_NOTHING) return;
  snprintf(out->playing, sizeof out->playing, "%d %d %s", now.kind, now.number,
    now.kind == UI_PLAYING_MEDIA ? now.title : now.recording_uuid);
}

static const char *done_words(const struct voice_row *row, const struct voice_state *after) {
  if (row->action == VOICE_ACTION_PAUSE) return "Paused";
  if (row->action == VOICE_ACTION_PLAY) return "Playing";
  if (is_volume(row->action)) return volume_done(row);
  const int channel = row->undo == VOICE_UNDO_CHANNEL_BEFORE;
  return channel ? ui_channel_name_numbered(after->channel) : row->title;
}

static int do_row(const struct doing *doing) {
  switch (doing->row->kind) {
    case VOICE_KIND_ACTION:
      return do_action(doing);
    case VOICE_KIND_PAGE:
    case VOICE_KIND_SETTING:
      return open_place(doing->row);
    case VOICE_KIND_CHANNEL:
      return ui_watch_channel(doing->row->channel_number);
    case VOICE_KIND_PROGRAMME:
      return do_programme(doing);
    case VOICE_KIND_RECORDING:
    case VOICE_KIND_SCHEDULED:
    case VOICE_KIND_GAME_FILE:
      return open_result(&doing->found->result, doing->row);
  }
  return 0;
}

static int do_action(const struct doing *doing) {
  const enum voice_action action = doing->row->action;
  switch (action) {
    case VOICE_ACTION_VOLUME_UP:
      change_volume(VOLUME_ORDER_UP, doing);
      return 1;
    case VOICE_ACTION_VOLUME_DOWN:
      change_volume(VOLUME_ORDER_DOWN, doing);
      return 1;
    case VOICE_ACTION_MUTE:
      change_volume(mute_order(doing->row->mute_name), doing);
      return 1;
    case VOICE_ACTION_PAUSE:
      return playback(UI_PLAYBACK_PAUSE);
    case VOICE_ACTION_PLAY:
      return playback(UI_PLAYBACK_PLAY);
    case VOICE_ACTION_STOP:
      return playback(UI_PLAYBACK_STOP);
    case VOICE_ACTION_BACK:
      ui_apply_key(UI_KEY_BACK);
      return 1;
    case VOICE_ACTION_LIVE:
      go_live();
      return 1;
    case VOICE_ACTION_CHANNEL_UP:
      return zap(1);
    case VOICE_ACTION_CHANNEL_DOWN:
      return zap(-1);
    case VOICE_ACTION_SUBTITLES_ON:
    case VOICE_ACTION_SUBTITLES_OFF:
      set_subtitles(action == VOICE_ACTION_SUBTITLES_ON, doing->sources);
      return 1;
    case VOICE_ACTION_FAVOURITES_ONLY:
    case VOICE_ACTION_ALL_CHANNELS:
      show_channels(action == VOICE_ACTION_FAVOURITES_ONLY);
      return 1;
    case VOICE_ACTION_WHATS_ON:
      if (!ui_show_now_playing()) ui_open_place(UI_PLACE_GUIDE);
      return 1;
    case VOICE_ACTION_RECORD:
      return do_programme(doing);
    case VOICE_ACTION_SLEEP:
      set_sleep_timer(doing->row->minutes);
      return 1;
    case VOICE_ACTION_STANDBY:
      if (action_handlers.enter_standby) action_handlers.enter_standby();
      return 1;
    case VOICE_ACTION_NONE:
    case VOICE_ACTION_COUNT:
      return 0;
  }
  return 0;
}

static int do_programme(const struct doing *doing) {
  const struct voice_programme *programme = &doing->found->programme;
  switch (doing->row->does) {
    case VOICE_ROW_OPENS:
      return open_result(&doing->found->result, doing->row);
    case VOICE_ROW_RECORDS:
    case VOICE_ROW_RECORDS_SERIES:
      record(programme->event_id, doing->row->does == VOICE_ROW_RECORDS_SERIES);
      return 1;
    case VOICE_ROW_REMINDS:
      remind(programme, doing->sources);
      return 1;
  }
  return 0;
}

static int open_place(const struct voice_row *row) {
  ui_open_place(row->place);
  return row->undo != VOICE_UNDO_LEAVE_GAME || ui_game_playing();
}

static int open_result(const struct ui_voice_result *result, const struct voice_row *row) {
  struct ui_voice_result named;
  ui_voice_keep_results(&named, result, 1);
  ui_voice_open_result(&named, NULL);
  return row->kind != VOICE_KIND_GAME_FILE || ui_game_playing();
}

static int playback(enum ui_playback command) {
  if (!ui_playback(command)) show_problem("Nothing is playing", SAY_A_CHANNEL);
  return 1;
}

static void go_live(void) {
  if (ui_live_behind_menu()) ui_open_place(UI_PLACE_LIVE_TV);
  if (!ui_return_to_live()) ui_open_place(UI_PLACE_LIVE_TV);
}

static int zap(int delta) {
  if (!ui_zap_channel(delta)) show_problem("No channel to change", SAY_A_CHANNEL);
  return 1;
}

static void note_undo(void) {
  undo_asked = 1;
}

static void close_old_undo(void) {
  if (!ui_voice_undo_showing()) return;
  struct voice_state now;
  take_state(&now);
  if (!voice_undo_holds(&undo_note, &now)) ui_voice_hide();
}

static void undo_if_asked(const struct voice_sources *sources) {
  if (!undo_asked) return;
  undo_asked = 0;
  struct voice_state now;
  take_state(&now);
  if (!voice_undo_holds(&undo_note, &now)) return;
  printf("FREETVBOXD VOICE UNDO ACTION=%d UNDO=%d\n", undo_note.action, undo_note.undo);
  undo(sources);
}

static void undo(const struct voice_sources *sources) {
  const struct voice_state *before = &undo_note.before;
  switch (undo_note.undo) {
    case VOICE_UNDO_OTHER_WAY:
      undo_press();
      return;
    case VOICE_UNDO_VALUE_BEFORE:
      if (undo_note.action == VOICE_ACTION_SUBTITLES_ON ||
        undo_note.action == VOICE_ACTION_SUBTITLES_OFF) {
        choose_subtitles(before->subtitles, sources);
      } else ui_choose_favourites_only(before->favourites_radio, before->favourites_only);
      return;
    case VOICE_UNDO_CHANNEL_BEFORE:
      ui_watch_channel(before->channel);
      return;
    case VOICE_UNDO_PICTURE_AGAIN:
      ui_open_place(UI_PLACE_LIVE_TV);
      return;
    case VOICE_UNDO_LEAVE_GAME:
      ui_game_quit();
      if (before->channel > 0) ui_watch_channel(before->channel);
      return;
    case VOICE_UNDO_MISSING:
    case VOICE_UNDO_ASKS_FIRST:
    case VOICE_UNDO_NO_PANEL:
      return;
  }
}

static void undo_press(void) {
  if (undo_note.action == VOICE_ACTION_PAUSE) ui_playback(UI_PLAYBACK_PLAY);
  else if (undo_note.action == VOICE_ACTION_PLAY) ui_playback(UI_PLAYBACK_PAUSE);
  else {
    voice_actions_volume_pressed();
    volume_wait.press = 0;
    tv_cec_change_volume(undo_order);
    tv_cec_keep_volume_from_box();
  }
}

static void search_typed(const char *query, const struct voice_sources *sources) {
  struct ui_voice_result results[UI_VOICE_RESULT_LIMIT] = {0};
  int used = 0;
  struct voice_catalogue catalogue;
  if (query[0] && !voice_results_catalogue(sources, &catalogue)) {
    used = voice_results_search(query, ui_search_games_only(), &catalogue, sources, results);
    voice_results_free(&catalogue);
  }
  ui_search_show_results(query, results, used);
}

static int type_into_field(const char *heard) {
  struct ui_text_field field;
  ui_text_field_current(&field);
  if (!field.active || ui_search_on_results()) return 0;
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
  show(UI_VOICE_DONE, asked_text, series ? "Series recording set" : "Recording set");
}

static void set_sleep_timer(int minutes) {
  if (minutes == VOICE_SLEEP_CHOOSE) {
    ui_open_sleep_timer();
    return;
  }
  const int chosen = sleep_timer_choice(minutes);
  if (action_handlers.set_sleep_timer) action_handlers.set_sleep_timer(chosen);
  char detail[UI_TEXT];
  if (chosen) snprintf(detail, sizeof detail, "Standby in %d minutes", chosen);
  else snprintf(detail, sizeof detail, "Sleep timer off");
  show(UI_VOICE_DONE, asked_text, detail);
}

static void remind(const struct voice_programme *programme,
  const struct voice_sources *sources) {
  struct ui_reminder reminder = {
    .start = programme->start,
    .stop = programme->stop,
    .channel_number = programme->channel_number,
    .event_id = programme->event_id,
  };
  snprintf(reminder.channel, sizeof reminder.channel, "%s",
    voice_results_channel_name(sources, programme->channel_number));
  snprintf(reminder.title, sizeof reminder.title, "%s", programme->title);
  if (action_handlers.add_reminder) action_handlers.add_reminder(&reminder);
  char day[48];
  char start[24];
  char detail[UI_TEXT];
  ui_guide_format_day(programme->start, (int64_t)time(NULL), 0, day, sizeof day);
  ui_guide_format_time(programme->start, sources->clock_24_hour, 0, start, sizeof start);
  snprintf(detail, sizeof detail, "Reminder set \xc2\xb7 %s %s", day, start);
  show(UI_VOICE_DONE, asked_text, detail);
}

static void set_subtitles(int enabled, const struct voice_sources *sources) {
  choose_subtitles(enabled, sources);
  if (!ui_watching()) show(UI_VOICE_DONE, asked_text, enabled ? "Subtitles on" : "Subtitles off");
}

static void choose_subtitles(int enabled, const struct voice_sources *sources) {
  if (action_handlers.set_subtitles) action_handlers.set_subtitles(enabled);
  ui_set_subtitle_settings(enabled, sources->prefer_audio_description);
}

static void no_channel(int number) {
  char title[UI_TEXT];
  snprintf(title, sizeof title, "No channel %d", number);
  show_problem(title, SAY_A_CHANNEL);
}

static void show_channels(int favourites_only) {
  if (ui_show_favourites_only(favourites_only)) {
    show(UI_VOICE_DONE, asked_text, favourites_only ? "Favourites only" : "All channels");
    return;
  }
  ui_open_place(favourites_only ? ui_favourites_place() : UI_PLACE_LIVE_TV);
}

static int is_volume(enum voice_action action) {
  return action == VOICE_ACTION_VOLUME_UP || action == VOICE_ACTION_VOLUME_DOWN ||
    action == VOICE_ACTION_MUTE;
}

static enum volume_order mute_order(enum voice_mute_name said) {
  if (said == VOICE_SAID_MUTE) return VOLUME_ORDER_MUTE;
  if (said == VOICE_SAID_UNMUTE) return VOLUME_ORDER_UNMUTE;
  int level, muted, silenced;
  volume_read(&level, &muted, &silenced);
  return muted || !level ? VOLUME_ORDER_UNMUTE : VOLUME_ORDER_MUTE;
}

static enum volume_order other_way(enum volume_order order) {
  return order == VOLUME_ORDER_UP ? VOLUME_ORDER_DOWN
    : order == VOLUME_ORDER_DOWN ? VOLUME_ORDER_UP
    : order == VOLUME_ORDER_MUTE ? VOLUME_ORDER_UNMUTE : VOLUME_ORDER_MUTE;
}

static const char *volume_done(const struct voice_row *row) {
  if (row->action == VOICE_ACTION_VOLUME_UP) return "TV volume up";
  if (row->action == VOICE_ACTION_VOLUME_DOWN) return "TV volume down";
  return row->mute_name == VOICE_SAID_UNMUTE ? "TV unmute"
    : row->mute_name == VOICE_SAID_MUTE ? "TV mute" : "TV mute or unmute";
}

static void change_volume(enum volume_order order, const struct doing *doing) {
  const int tells_done = !doing->at_once && !doing->found->shown.stays_open;
  voice_actions_volume_pressed();
  if (doing->at_once) undo_order = other_way(order);
  volume_wait = (struct volume_wait){.press = tv_cec_change_volume(order),
    .done = volume_done(doing->row),
    .words = tells_done ? VOLUME_TELLS_DONE : VOLUME_TELLS_REFUSAL};
  shown_text(asked_text, volume_wait.heard, sizeof volume_wait.heard);
  if (!doing->at_once) show_volume_answer();
}

static void show_volume_answer(void) {
  if (!volume_wait.press) return;
  const enum tv_volume_answer answer = tv_cec_volume_answer(volume_wait.press);
  if (answer == TV_VOLUME_WAITING) return;
  if (answer == TV_VOLUME_NOT_REFUSED) {
    if (!volume_wait.shown_as_taken) tell_volume_done();
    volume_wait.shown_as_taken = 1;
    return;
  }
  volume_wait.press = 0;
  if (answer == TV_VOLUME_ON_BOX) {
    if (volume_wait.words == VOLUME_TELLS_DONE || ui_voice_undo_showing()) ui_voice_hide();
    return;
  }
  show_problem(answer == TV_VOLUME_REFUSED
    ? "No volume by voice on this TV"
    : "TV volume unavailable", "Use the TV remote for volume control");
}

static void tell_volume_done(void) {
  if (volume_wait.words != VOLUME_TELLS_DONE) return;
  show(UI_VOICE_DONE, volume_wait.heard, volume_wait.done);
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

static void shown_text(const char *heard, char *out, size_t size) {
  size_t length = strlen(heard);
  while (length && strchr(" .,!?", heard[length - 1])) length--;
  snprintf(out, size, "%.*s", (int)length, heard);
}
