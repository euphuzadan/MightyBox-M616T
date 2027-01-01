#include <stdio.h>
#include <string.h>
#include "ui_agent.h"
#include "ui_clash_internal.h"
#include "ui_guide_internal.h"
#include "ui_kids.h"
#include "ui_kids_screens.h"
#include "ui_media_internal.h"
#include "ui_reset.h"

#define STARTED_NOTICE_MS 5000
#define MESSAGE_LINE (UI_AGENT_NAME_BYTES + UI_AGENT_MESSAGE_BYTES + 4)
#define STARTED_LINE (UI_AGENT_NAME_BYTES + UI_LONG_TEXT * 2 + 24)

static enum ui_agent_screen overlay_screen(void);
static enum ui_agent_screen game_screen(void);
static enum ui_agent_screen question_screen(void);
static int covered_by_unknown(enum ui_agent_screen screen);
static int shows_flag(lv_obj_t *object, lv_obj_flag_t flag);
static int shows_child(lv_obj_t *layer);
static enum ui_agent_answer play_channel(const struct ui_agent_play *wanted);
static enum ui_agent_answer play_recording(const struct ui_agent_play *wanted);
static enum ui_agent_answer play_file(const struct ui_agent_play *wanted);
static enum ui_agent_answer play_game(const struct ui_agent_play *wanted);
static int changes_to_unknown_programme(enum ui_agent_screen screen, enum ui_key key);
static int opened_with_a_pin(int watched_before);
static const char *title_of(const struct ui_agent_play *wanted);

enum ui_agent_screen ui_agent_screen_now(void) {
  const enum ui_agent_screen overlay = overlay_screen();
  const enum ui_agent_screen screen = overlay == UI_AGENT_SCREEN_UNKNOWN ? ui_agent_page() : overlay;
  return covered_by_unknown(screen) ? UI_AGENT_SCREEN_UNKNOWN : screen;
}

enum ui_agent_answer ui_agent_may(enum ui_agent_act act, const struct ui_agent_box *box) {
  const enum ui_agent_answer answer = ui_agent_refusal(act, box, ui_agent_screen_now());
  const int in_kids_game = ui_kids_in_use() && ui_game_playing() && !ui_game_cover_open();
  const int plays = act == UI_AGENT_PLAY && answer == UI_AGENT_OK;
  return plays && in_kids_game ? UI_AGENT_GAME_OPEN : answer;
}

enum ui_agent_answer ui_agent_play_refusal(const struct ui_agent_play *wanted,
  const struct ui_agent_box *box) {
  const enum ui_agent_answer refusal = ui_agent_may(UI_AGENT_PLAY, box);
  if (refusal != UI_AGENT_OK) return refusal;
  if (wanted->kind == UI_AGENT_PLAY_CHANNEL) return ui_agent_channel_refusal(wanted->target);
  if (wanted->kind == UI_AGENT_PLAY_RECORDING) return ui_agent_recording_refusal(wanted->target);
  if (wanted->kind == UI_AGENT_PLAY_FILE) {
    return ui_parental_strict_media(wanted->file->kind) ? UI_AGENT_BLOCKED : UI_AGENT_OK;
  }
  if (ui_game_playing() && !ui_game_cover_open()) return UI_AGENT_GAME_OPEN;
  const int known = wanted->target >= 0 && wanted->target < UI_BUILT_IN_GAMES;
  return known ? UI_AGENT_OK : UI_AGENT_CANNOT_PLAY;
}

enum ui_agent_answer ui_agent_play(const struct ui_agent_play *wanted, int woke,
  char *replaced, size_t size) {
  if (woke) ui_pin_cancel();
  struct ui_now_playing before;
  ui_now_playing(&before);
  snprintf(replaced, size, "%s", before.title);
  char title[UI_LONG_TEXT * 2];
  snprintf(title, sizeof title, "%s", title_of(wanted));
  ui_close_overlays();
  static enum ui_agent_answer (*const starts[])(const struct ui_agent_play *) = {
    [UI_AGENT_PLAY_CHANNEL] = play_channel, [UI_AGENT_PLAY_RECORDING] = play_recording,
    [UI_AGENT_PLAY_FILE] = play_file, [UI_AGENT_PLAY_GAME] = play_game,
  };
  const enum ui_agent_answer answer = starts[wanted->kind](wanted);
  if (answer != UI_AGENT_OK) return answer;
  char line[STARTED_LINE];
  ui_agent_started_text(title, wanted->by, line, sizeof line);
  ui_show_agent_message(line, STARTED_NOTICE_MS);
  return UI_AGENT_OK;
}

enum ui_agent_answer ui_agent_control(const struct ui_agent_playback_order *order,
  const struct ui_agent_box *box) {
  const enum ui_agent_answer refusal = ui_agent_may(UI_AGENT_PLAYBACK, box);
  if (refusal != UI_AGENT_OK) return refusal;
  ui_agent_leave_settings();
  struct ui_now_playing now;
  ui_now_playing(&now);
  if (now.kind == UI_PLAYING_NOTHING) return UI_AGENT_NOTHING_PLAYS;
  if (order->what == UI_AGENT_STOP) {
    ui_close_overlays();
    ui_stop_playing();
    return UI_AGENT_OK;
  }
  if (now.state == UI_PLAYING_BLOCKED) return UI_AGENT_BLOCKED;
  return order->what == UI_AGENT_SKIP ? ui_agent_skip(order->seconds)
    : ui_set_paused(order->what == UI_AGENT_PAUSE);
}

enum ui_agent_answer ui_agent_press(enum ui_key key, const struct ui_agent_box *box) {
  const enum ui_agent_screen screen = ui_agent_screen_now();
  const enum ui_agent_answer refusal = ui_agent_refusal(UI_AGENT_KEY, box, screen);
  if (refusal != UI_AGENT_OK) return refusal;
  if (!ui_agent_key_allowed(screen, key)) return UI_AGENT_KEY_REFUSED;
  if (changes_to_unknown_programme(screen, key)) return UI_AGENT_BLOCKED;
  const int watched_before = ui_watched_channel_number();
  ui_agent_leave_settings();
  ui_handle_key(key);
  if (ui_pin_showing()) {
    ui_pin_cancel();
    return UI_AGENT_KEY_REFUSED;
  }
  return opened_with_a_pin(watched_before) ? UI_AGENT_BLOCKED : UI_AGENT_OK;
}

enum ui_agent_answer ui_agent_message(const char *name, const char *text, int seconds,
  const struct ui_agent_box *box) {
  const enum ui_agent_answer refusal = ui_agent_may(UI_AGENT_MESSAGE, box);
  if (refusal != UI_AGENT_OK) return refusal;
  if (ui_box_message_showing()) return UI_AGENT_BUSY;
  char line[MESSAGE_LINE];
  ui_agent_message_text(name, text, line, sizeof line);
  ui_screensaver_stop();
  ui_game_interrupt();
  ui_show_agent_message(line, seconds * 1000);
  return UI_AGENT_OK;
}

static enum ui_agent_screen overlay_screen(void) {
  if (ui_install_hold_showing()) return UI_AGENT_SCREEN_INSTALLING;
  if (ui_reset_running()) return UI_AGENT_SCREEN_RESETTING;
  if (ui_pin_showing()) return UI_AGENT_SCREEN_PIN;
  if (ui_pair_showing()) return UI_AGENT_SCREEN_PAIRING;
  if (ui_uninstall_showing()) return UI_AGENT_SCREEN_UNINSTALL;
  if (ui_updating_showing()) return UI_AGENT_SCREEN_UPDATING;
  if (ui_learning_showing() || ui_button_capture_showing()) return UI_AGENT_SCREEN_REMOTE_SETUP;
  if (ui_intro_playing()) return UI_AGENT_SCREEN_INTRO;
  if (ui_welcome_playing()) return UI_AGENT_SCREEN_WELCOME_VIDEO;
  const enum ui_agent_screen question = question_screen();
  if (question != UI_AGENT_SCREEN_UNKNOWN) return question;
  if (ui_kids_in_use()) return UI_AGENT_SCREEN_KIDS_MENU;
  if (ui_welcome_page_showing()) return UI_AGENT_SCREEN_WELCOME_PAGE;
  if (ui_help_showing()) return UI_AGENT_SCREEN_HELP;
  if (ui_voice_busy() || ui_voice_showing_results()) return UI_AGENT_SCREEN_VOICE;
  if (ui_search_showing()) return UI_AGENT_SCREEN_KEYBOARD;
  if (ui_game_playing()) return game_screen();
  if (ui_slideshow_showing()) {
    return ui_slideshow_options_open() ? UI_AGENT_SCREEN_CHOICES : UI_AGENT_SCREEN_PHOTOS;
  }
  return UI_AGENT_SCREEN_UNKNOWN;
}

static enum ui_agent_screen question_screen(void) {
  const int asks = ui_resolution_confirm_showing() || ui_update_prompt_showing() ||
    ui_notice_shown() != UI_NOTICE_NONE || ui_clash_open() || ui_live_record_open() ||
    ui_sleep_sheet_open() || ui_confirm_open() || ui_extra_time_showing() ||
    ui_guide_confirm_open() || ui_subtitles_sheet_open() || ui_kids_sheet_showing();
  return asks ? UI_AGENT_SCREEN_QUESTION : UI_AGENT_SCREEN_UNKNOWN;
}

static enum ui_agent_screen game_screen(void) {
  return ui_game_cover_open() ? UI_AGENT_SCREEN_GAME_COVER : UI_AGENT_SCREEN_GAME;
}

static int covered_by_unknown(enum ui_agent_screen screen) {
  const struct ui_agent_screen_rule *rule = ui_agent_rule(screen);
  if (!rule->picture && !rule->keys && !rule->message && !rule->play) return 0;
  if (shows_flag(lv_screen_active(), UI_KEYBOARD_FLAG)) return 1;
  if (rule->has_sheet) return 0;
  return shows_child(lv_layer_top()) || ui_modal_showing();
}

int ui_modal_showing(void) {
  return shows_flag(lv_screen_active(), UI_MODAL_FLAG);
}

static int shows_child(lv_obj_t *layer) {
  const uint32_t count = lv_obj_get_child_count(layer);
  for (uint32_t i = 0; i < count; i++) {
    lv_obj_t *child = lv_obj_get_child(layer, (int32_t)i);
    const int drawn = lv_obj_get_child_count(child) > 0 ||
      lv_obj_get_style_bg_opa(child, 0) > LV_OPA_TRANSP;
    if (!lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) && drawn) return 1;
  }
  return 0;
}

static int shows_flag(lv_obj_t *object, lv_obj_flag_t flag) {
  if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return 0;
  if (lv_obj_has_flag(object, flag)) return 1;
  const uint32_t count = lv_obj_get_child_count(object);
  for (uint32_t i = 0; i < count; i++) {
    if (shows_flag(lv_obj_get_child(object, (int32_t)i), flag)) return 1;
  }
  return 0;
}

static enum ui_agent_answer play_channel(const struct ui_agent_play *wanted) {
  if (ui_watching() && ui_watched_channel_number() == wanted->target) return UI_AGENT_OK;
  return ui_watch_channel(wanted->target) ? UI_AGENT_OK : UI_AGENT_NO_CHANNEL;
}

static enum ui_agent_answer play_recording(const struct ui_agent_play *wanted) {
  int count = 0;
  const struct ui_recording *recordings = ui_recordings_all(&count);
  if (wanted->target < 0 || wanted->target >= count) return UI_AGENT_NO_RECORDING;
  const struct ui_recording *recording = &recordings[wanted->target];
  const int resumes = !wanted->from_start && recording->position_seconds > 0 &&
    !recording->watched;
  ui_stop_playing();
  ui_open_place(UI_PLACE_RECORDINGS);
  ui_watch_recording(wanted->target, resumes ? UI_RECORDING_CONTINUE : UI_RECORDING_PLAY);
  return ui_watching_recording() ? UI_AGENT_OK : UI_AGENT_CANNOT_PLAY;
}

static enum ui_agent_answer play_file(const struct ui_agent_play *wanted) {
  ui_stop_playing();
  return ui_media_play_file(wanted->file) ? UI_AGENT_CANNOT_PLAY : UI_AGENT_OK;
}

static enum ui_agent_answer play_game(const struct ui_agent_play *wanted) {
  ui_stop_playing();
  ui_open_place((enum ui_place)(UI_PLACE_SNAKE + wanted->target));
  return ui_game_playing() ? UI_AGENT_OK : UI_AGENT_CANNOT_PLAY;
}

static int changes_to_unknown_programme(enum ui_agent_screen screen, enum ui_key key) {
  const int changes = key == UI_KEY_CHANNEL_UP || key == UI_KEY_CHANNEL_DOWN;
  if (!changes || screen != UI_AGENT_SCREEN_LIVE_TV || ui_parental_clock_known()) return 0;
  return ui_parental_strict((struct ui_watch_subject){0}, 0);
}

static int opened_with_a_pin(int watched_before) {
  const int watched = ui_watched_channel_number();
  if (watched < 0 || watched == watched_before || ui_lock_screen_showing()) return 0;
  if (ui_agent_channel_refusal(watched) != UI_AGENT_BLOCKED) return 0;
  ui_stop_live();
  return 1;
}

static const char *title_of(const struct ui_agent_play *wanted) {
  if (wanted->kind == UI_AGENT_PLAY_FILE) return wanted->file->title;
  if (wanted->kind == UI_AGENT_PLAY_GAME) return ui_games_built_in_name(wanted->target);
  if (wanted->kind == UI_AGENT_PLAY_RECORDING) {
    int count = 0;
    const struct ui_recording *recordings = ui_recordings_all(&count);
    return wanted->target >= 0 && wanted->target < count ? recordings[wanted->target].title : "";
  }
  return ui_channel_name_numbered(wanted->target);
}
