#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include "display_output.h"
#include "monotonic.h"
#include "output_format.h"
#include "picture_notices.h"
#include "picture_shape.h"
#include "player.h"
#include "screen_copy.h"
#include "settings.h"

#define OUTPUT_PIP_WAIT_MS 3000
#define CONNECT_CHECK_MS 1000
#define SHARP_UI_LINES 1080
#define START_CONNECT_WAIT_MS 2000
#define START_CONNECT_STEP_MS 100
#ifndef PICTURE_REST_SWITCH
#define PICTURE_REST_SWITCH "/tmp/freetvbox-standby-picture"
#endif
#define NOT_RESTING -1
#define TRIAL_4K_SECONDS_MOST 30
#define OFFER_SETTLE_MS 3000
#define STEADY_LIST_MS 60000
#define SURE_LIST_MS 10000
#define OWN_CHANGES_MOST 3
#define OWN_CHANGES_MS 600000

enum apply_result { APPLIED, REFUSED, PLAYER_BUSY };

int yhw_vout_getHdmiConnectStatus(int *connected, int *powered);
int yhw_vout_getHdmiSupportTVSystemStatus(int tv_system, int *supported);
int yhw_vout_getHdmiVendorInfo(char *maker, char *model);
int yhw_vout_getHdmiVersion(int *version);
int yhw_vout_getTVSystem(int *hd_system, int *sd_system);
int yhw_vout_setTVSystem(int hd_system, int sd_system);
int yhw_vout_getDisplaySizeByTVSystem(int system, int *width, int *height);

static pthread_mutex_t published_lock = PTHREAD_MUTEX_INITIALIZER;
static struct output_state published;
static int started;
static int game_rate_restore = -1;
static int pip_restore = -1;
static int game_active, pip_active;
static struct output_choice choice = {UI_RESOLUTION_COUNT, UI_PICTURE_RATE_COUNT};
static struct output_choice tried;
static struct output_trial trial;
static struct output_revert revert;
static int seconds_shown;
static struct tv_watch watch;
static volatile int hotplug_noted;
static int64_t next_connect_check_ms;
static int choice_due;
static int64_t link_began_ms;
static int came_from_4k;
static int change_failed;
static struct tv_reading known_tv;
static struct tv_formats last_list;
static int64_t list_began_ms;
static struct { int count; int told; int64_t at_ms[OWN_CHANGES_MOST]; } own_changes;
static int resting;
static int rested_from = NOT_RESTING;
static struct { int tv_system, seconds; } trial_4k_wanted;
static struct { int active, before; int64_t end_ms; } trial_4k;
static int menus_wait_for_restart;

static void look_at_tv(int64_t now);
static void read_tv_again(int hotplug, int64_t now);
static void use_tv(const char *reason);
static int follows_4k_rule(void);
static int waits_for_a_quiet_time(void);
static void leave_4k(const char *reason, int base);
static enum apply_result leave_4k_at(const char *reason, int attempt);
static enum tv_listing known_listing(int tv_system);
static int shows_4k(void);
static int link_is_new(void);
static void believe_a_steady_list(int64_t now);
static void note_list(const struct tv_reading *tv, int64_t now);
static int held_by_the_limit(int64_t now);
static int changed_too_often(int64_t now);
static void note_own_change(int64_t now);
static int something_shows(void);
static int game_keeps_format(void);
static int pip_keeps_format(void);
static void choose_and_apply(const char *reason, int base);
static void keep_current(const char *reason);
static enum apply_result apply_tv_system(int tv_system);
static void try_choice(struct output_choice wanted, enum output_question question);
static void show_question(int seconds);
static int standing_tv_system(void);
static void save_choice(enum output_question question);
static void revert_trial(const char *reason);
static void retry_revert(int64_t now);
static int resting_tv_system(void);
static void log_4k_lists(void);
static void take_4k_request(int64_t now);
static const char *trial_4k_refusal(int tv_system);
static void end_4k_trial(const char *reason);
static void show_setting(void);
static void publish(const struct tv_formats *tv);
static void publish_now(void);
static void read_tv(struct tv_reading *tv);
static void read_tv_formats(struct tv_formats *tv);
static enum tv_listing listing_of(int tv_system);
static int hdmi_connected(void);
static int current_tv_system(void);
static int lines_of(int tv_system);
static void wait_for_tv(void);
static void note_ui_scale(void);
static void rest_picture(void);
static void restore_picture(void);

void display_output_choose(enum ui_resolution resolution, enum ui_picture_rate rate) {
  choice.resolution = output_setting_chosen(resolution) ? resolution : UI_RESOLUTION_COUNT;
  choice.rate = output_rate_chosen(rate) ? rate : UI_PICTURE_RATE_COUNT;
  came_from_4k = 0;
  known_tv = (struct tv_reading){0};
  own_changes.count = 0;
  change_failed = 0;
  if (choice.resolution == UI_RESOLUTION_AUTOMATIC || follows_4k_rule()) wait_for_tv();
  struct tv_reading tv;
  read_tv(&tv);
  log_4k_lists();
  tv_watch_start(&watch, &tv, monotonic_ms());
  known_tv = tv_reading_joined(known_tv, &tv);
  note_list(&tv, monotonic_ms());
  if (follows_4k_rule()) leave_4k("START", current_tv_system());
  else if (output_choice_made(choice)) choose_and_apply("START", current_tv_system());
  else keep_current("START");
}

void display_output_start(void) {
  started = 1;
  show_setting();
}

int display_output_wants_sharp_ui(void) {
  return lines_of(current_tv_system()) >= SHARP_UI_LINES;
}

void display_output_note_hotplug(void) {
  hotplug_noted = 1;
}

void display_output_rest(int rest) {
  end_4k_trial("STANDBY");
  resting = rest;
  if (rest) {
    rest_picture();
    return;
  }
  if (started) read_tv_again(0, monotonic_ms());
  choice_due |= change_failed && follows_4k_rule() && watch.tv.connected;
  if (choice_due) use_tv("WAKE");
  restore_picture();
}

void display_output_poll(void) {
  if (!started) return;
  const int64_t now = monotonic_ms();
  if (output_revert_due(&revert, now)) retry_revert(now);
  if (trial_4k.active && now >= trial_4k.end_ms) end_4k_trial("TIME");
  if (trial_4k.active) return;
  take_4k_request(now);
  if (revert.active || trial_4k.active) return;
  if (trial.active) {
    if (output_trial_expired(&trial, now)) {
      revert_trial("TIMEOUT");
      return;
    }
    const int seconds = output_trial_seconds_left(&trial, now);
    if (seconds == seconds_shown) return;
    show_question(seconds);
    return;
  }
  look_at_tv(now);
  believe_a_steady_list(now);
  if (choice_due && !game_keeps_format() && !pip_keeps_format()) use_tv("CONNECTED");
}

void display_output_try(enum ui_resolution wanted) {
  try_choice((struct output_choice){output_setting_valid((int)wanted), choice.rate},
    OUTPUT_QUESTION_RESOLUTION);
}

void display_output_try_rate(enum ui_picture_rate wanted) {
  if (!output_rate_chosen(wanted)) return;
  try_choice((struct output_choice){choice.resolution, wanted}, OUTPUT_QUESTION_RATE);
}

void display_output_answer(int keep) {
  if (!trial.active) return;
  if (!keep) {
    revert_trial("REVERT");
    return;
  }
  trial.active = 0;
  choice = tried;
  save_choice(trial.question);
  printf("FREETVBOXD OUTPUT KEPT SETTING=%s FORMAT=%s\n", output_setting_key(choice.resolution),
    output_format_name(current_tv_system()));
  menus_wait_for_restart = display_output_wants_sharp_ui() && !ui_sharp();
  publish_now();
  show_setting();
}

int display_output_offer_due(void) {
  const int busy = !started || resting || trial.active || trial_4k.active || revert.active ||
    choice_due || rested_from != NOT_RESTING || game_rate_restore >= 0;
  const int answered = output_setting_chosen(choice.resolution) || settings_resolution_offered();
  if (answered || busy || came_from_4k || !watch.tv.connected) return 0;
  if (monotonic_ms() - watch.changed_ms < OFFER_SETTLE_MS) return 0;
  return output_format_offer(choice, &watch.tv.formats, current_tv_system()) != 0;
}

void display_output_describe_offer(struct ui_notice *notice) {
  const int current = current_tv_system();
  const int offered = output_format_offer(choice, &watch.tv.formats, current);
  const struct output_names names = output_question_names(offered, current);
  picture_notice_offer(notice, names.previous, names.tried, OUTPUT_TRIAL_MS / 1000);
}

void display_output_answer_offer(int accepted) {
  printf("FREETVBOXD OUTPUT OFFER ACCEPTED=%d\n", accepted);
  settings_set_resolution_offered();
  if (accepted) display_output_try(UI_RESOLUTION_AUTOMATIC);
}

int display_output_sharp_menus_due(void) {
  return menus_wait_for_restart && !trial.active && display_output_wants_sharp_ui() && !ui_sharp();
}

void display_output_sharp_menus_told(void) {
  menus_wait_for_restart = 0;
}

void display_output_cancel_trial(void) {
  end_4k_trial("CANCELLED");
  if (trial.active) revert_trial("CANCELLED");
}

void display_output_set_game_rate(int sixty_hertz) {
  game_active = !!sixty_hertz;
  end_4k_trial("GAME");
  if (!sixty_hertz) {
    if (game_rate_restore < 0) return;
    if (choice_due) {
      use_tv("GAME_ENDED");
      if (game_rate_restore < 0) return;
    }
    const int failed = apply_tv_system(game_rate_restore);
    if (failed) output_revert_start(&revert, game_rate_restore, monotonic_ms());
    printf("FREETVBOXD OUTPUT GAME RATE RESTORED TO=%s FAILED=%d\n",
      output_format_name(game_rate_restore), failed);
    game_rate_restore = -1;
    publish_now();
    return;
  }
  if (trial.active || revert.active || game_rate_restore >= 0 || !hdmi_connected()) return;
  const int before = current_tv_system();
  if (sixty_hertz < 0) return;
  int target = output_format_sixty_hertz_of(before);
  if (sixty_hertz == 50) {
    switch (before) {
      case TV_SYSTEM_720P_60: target = TV_SYSTEM_720P_50; break;
      case TV_SYSTEM_1080P_60: target = TV_SYSTEM_1080P_50; break;
      case TV_SYSTEM_2160P_60: target = TV_SYSTEM_2160P_50; break;
      default: return;
    }
  }
  if (target == before) return;
  int supported = 0;
  const int known = target >= 0 && yhw_vout_getHdmiSupportTVSystemStatus(target, &supported) == 0;
  printf("FREETVBOXD OUTPUT GAME RATE FROM=%s TO=%s TV_LISTS=%d\n", output_format_name(before),
    output_format_name(target), known && supported);
  if (!known || !supported) return;
  if (apply_tv_system(target)) {
    if (apply_tv_system(before)) output_revert_start(&revert, before, monotonic_ms());
    return;
  }
  game_rate_restore = before;
  publish_now();
}

void display_output_set_pip(int open, int needs_full_hd) {
  pip_active = open;
  if (open) end_4k_trial("PIP");
  if (!open) {
    if (pip_restore < 0) return;
    if (choice_due && !resting) {
      use_tv("PIP_CLOSED");
      if (pip_restore < 0) return;
    }
    const int format = pip_restore;
    pip_restore = -1;
    if (rested_from != NOT_RESTING) {
      rested_from = format;
      return;
    }
    const int failed = apply_tv_system(format);
    printf("FREETVBOXD OUTPUT PIP RESTORED TO=%s FAILED=%d\n", output_format_name(format), failed);
    if (failed) output_revert_start(&revert, format, monotonic_ms());
    return;
  }
  if (!needs_full_hd || pip_restore >= 0 || trial.active || revert.active) return;
  const int before = current_tv_system();
  const int target = output_format_for_pip(before);
  if (target < 0) return;
  const int failed = apply_tv_system(target);
  printf("FREETVBOXD OUTPUT PIP FROM=%s TO=%s FAILED=%d\n", output_format_name(before),
    output_format_name(target), failed);
  if (!failed) pip_restore = before;
  else if (apply_tv_system(before)) output_revert_start(&revert, before, monotonic_ms());
}

int display_output_in_4k(void) {
  return output_format_for_pip(current_tv_system()) >= 0;
}

void display_banner_format(char *out, size_t size, char *brief, size_t capacity, unsigned width, unsigned height) {
  pthread_mutex_lock(&published_lock);
  const struct output_state state = published;
  pthread_mutex_unlock(&published_lock);
  const enum ui_picture_rate rate = output_format_rate_of(state.tv_system);
  if (!width || !height || state.width <= 0 || state.height <= 0 || !output_rate_chosen(rate)) {
    brief[0] = out[0] = 0;
    return;
  }
  snprintf(brief, capacity, "%u to %s", height, output_format_name(state.tv_system));
  snprintf(out, size, "%ux%u to %dx%d @ %d Hz", width, height, state.width, state.height,
    rate == UI_PICTURE_RATE_60 ? 60 : 50);
}

enum output_shown display_output_shown(void) {
  pthread_mutex_lock(&published_lock);
  const enum output_shown shown = output_format_shown(published.tv_system);
  pthread_mutex_unlock(&published_lock);
  return shown;
}

int display_output_shown_hertz(void) {
  pthread_mutex_lock(&published_lock);
  const int hertz = output_shown_hertz(published.choice, published.tv_system);
  pthread_mutex_unlock(&published_lock);
  return hertz;
}

void display_output_describe_json(char *out, size_t size) {
  if (!started) {
    snprintf(out, size, "null");
    return;
  }
  pthread_mutex_lock(&published_lock);
  const struct output_state state = published;
  pthread_mutex_unlock(&published_lock);
  output_format_json(&state, out, size);
}

int display_output_make_ready_for_pip(void) {
  if (output_format_shown(revert.tv_system) == OUTPUT_SHOWN_4K) revert.active = 0;
  if (!started || !shows_4k()) return 1;
  end_4k_trial("PIP");
  revert.active = 0;
  enum apply_result result = APPLIED;
  for (int attempt = 0; shows_4k() && result != PLAYER_BUSY; attempt++) {
    if (!output_format_below_4k(choice, &known_tv.formats, attempt)) break;
    result = leave_4k_at("PIP", attempt);
  }
  publish_now();
  show_setting();
  return !shows_4k();
}

int display_output_request_4k_trial(int hertz, int seconds) {
  const int tv_system = output_format_4k_of_rate(hertz);
  if (!tv_system || seconds < 1 || seconds > TRIAL_4K_SECONDS_MOST) return 1;
  pthread_mutex_lock(&published_lock);
  trial_4k_wanted.tv_system = tv_system;
  trial_4k_wanted.seconds = seconds;
  pthread_mutex_unlock(&published_lock);
  return 0;
}

static void take_4k_request(int64_t now) {
  pthread_mutex_lock(&published_lock);
  const int tv_system = trial_4k_wanted.tv_system;
  const int seconds = trial_4k_wanted.seconds;
  trial_4k_wanted.tv_system = 0;
  pthread_mutex_unlock(&published_lock);
  if (!tv_system) return;
  log_4k_lists();
  const char *refusal = trial_4k_refusal(tv_system);
  if (refusal) {
    printf("FREETVBOXD OUTPUT 4K REFUSED TO=%s CAUSE=%s\n", output_format_name(tv_system),
      refusal);
    return;
  }
  trial_4k.before = current_tv_system();
  trial_4k.active = 1;
  trial_4k.end_ms = now + seconds * 1000;
  printf("FREETVBOXD OUTPUT 4K START FROM=%s TO=%s SECONDS=%d\n",
    output_format_name(trial_4k.before), output_format_name(tv_system), seconds);
  const int failed = apply_tv_system(tv_system);
  printf("FREETVBOXD OUTPUT 4K SET TO=%s NOW=%s FAILED=%d\n", output_format_name(tv_system),
    output_format_name(current_tv_system()), failed);
  if (failed) end_4k_trial("FAILED");
  else publish_now();
}

static const char *trial_4k_refusal(int tv_system) {
  if (listing_of(tv_system) != TV_LISTING_YES) return "tv-does-not-list-it";
  if (trial.active || revert.active) return "other-change-running";
  if (pip_active) return "pip";
  if (game_active) return "game";
  if (!hdmi_connected()) return "disconnected";
  if (resting || rested_from != NOT_RESTING) return "standby";
  return current_tv_system() < 0 ? "format-unknown" : NULL;
}

static void end_4k_trial(const char *reason) {
  if (!trial_4k.active) return;
  trial_4k.active = 0;
  output_revert_start(&revert, trial_4k.before, monotonic_ms());
  retry_revert(monotonic_ms());
  printf("FREETVBOXD OUTPUT 4K END CAUSE=%s NOW=%s REVERTED=%d\n", reason,
    output_format_name(current_tv_system()), !revert.active);
}

static void log_4k_lists(void) {
  static const int rates[] = {24, 25, 30, 50, 60};
  printf("FREETVBOXD OUTPUT 4K LISTS=");
  for (size_t i = 0; i < sizeof rates / sizeof rates[0]; i++) {
    const enum tv_listing listing = hdmi_connected()
      ? listing_of(output_format_4k_of_rate(rates[i])) : TV_LISTING_UNKNOWN;
    printf("%s%d:%s", i ? "," : "", rates[i],
      listing == TV_LISTING_YES ? "yes" : listing == TV_LISTING_NO ? "no" : "unknown");
  }
  printf("\n");
}

static void try_choice(struct output_choice wanted, enum output_question question) {
  end_4k_trial("OTHER_CHOICE");
  if (!started || trial.active || revert.active) return;
  struct tv_formats tv;
  read_tv_formats(&tv);
  const int before = pip_restore >= 0 ? pip_restore : current_tv_system();
  const int target = output_format_wanted(wanted, &tv, before);
  printf("FREETVBOXD OUTPUT TRY SETTING=%s HZ=%d FROM=%s TO=%s\n",
    output_setting_key(wanted.resolution),
    output_choice_rate(wanted, before) == UI_PICTURE_RATE_60 ? 60 : 50,
    output_format_name(before), output_format_name(target));
  if (target == before) {
    choice = wanted;
    save_choice(question);
    publish(&tv);
    show_setting();
    return;
  }
  pip_restore = -1;
  if (question == OUTPUT_QUESTION_RESOLUTION) settings_set_resolution_offered();
  if (apply_tv_system(target)) {
    const int restored = apply_tv_system(before);
    printf("FREETVBOXD OUTPUT TRY FAILED TO=%s RESTORED=%s RESTORE_FAILED=%d\n",
      output_format_name(target), output_format_name(current_tv_system()), restored);
    if (restored) output_revert_start(&revert, before, monotonic_ms());
    publish(&tv);
    ui_show_message(question == OUTPUT_QUESTION_RATE
      ? "This picture rate is not available"
      : "This resolution is not available");
    return;
  }
  tried = wanted;
  output_trial_start(&trial, question, choice, before, monotonic_ms());
  publish(&tv);
  show_question(OUTPUT_TRIAL_MS / 1000);
}

static void show_question(int seconds) {
  seconds_shown = seconds;
  if (trial.question == OUTPUT_QUESTION_RATE) {
    ui_picture_rate_confirm_show(tried.rate, seconds);
    return;
  }
  const struct output_names names =
    output_question_names(current_tv_system(), trial.previous_tv_system);
  ui_resolution_confirm_show(names.tried, names.previous, seconds);
}

static void save_choice(enum output_question question) {
  if (question == OUTPUT_QUESTION_RATE) settings_set_picture_rate(choice.rate);
  else settings_set_resolution(choice.resolution);
}

static void look_at_tv(int64_t now) {
  const int hotplug = hotplug_noted;
  if (hotplug) hotplug_noted = 0;
  if (!hotplug && now < next_connect_check_ms) return;
  next_connect_check_ms = now + CONNECT_CHECK_MS;
  if (tv_watch_read_due(&watch, hdmi_connected(), hotplug, now)) read_tv_again(hotplug, now);
}

static void read_tv_again(int hotplug, int64_t now) {
  static const char *const names[] = {"SAME", "GONE", "CONNECTED", "REPLACED"};
  struct tv_reading tv;
  read_tv(&tv);
  const enum tv_change change = tv_watch_note(&watch, &tv, hotplug, now);
  if (change == TV_CHANGE_NONE) return;
  known_tv = tv_reading_joined(known_tv, &tv);
  note_list(&tv, now);
  if (change == TV_CHANGE_CONNECTED) link_began_ms = now;
  log_4k_lists();
  printf("FREETVBOXD OUTPUT TV %s MAKER=%.3s MODEL=%.15s HDMI=%d LISTS_1080P=%d LISTS_1080I=%d "
    "LISTS_720P=%d STANDBY=%d\n", names[change], tv.maker, tv.model, tv.hdmi_version,
    tv.formats.lists[UI_RESOLUTION_1080P], tv.formats.lists[UI_RESOLUTION_1080I],
    tv.formats.lists[UI_RESOLUTION_720P], resting);
  publish(&tv.formats);
  show_setting();
  choice_due = tv.connected;
  if (change == TV_CHANGE_REPLACED) player_set_surround_sound(settings_surround_sound());
}

static void use_tv(const char *reason) {
  const int64_t now = monotonic_ms();
  const int from_4k = follows_4k_rule();
  if (resting || (from_4k && (waits_for_a_quiet_time() || held_by_the_limit(now)))) return;
  choice_due = 0;
  if (!output_choice_made(choice) && !from_4k) return;
  const int base = standing_tv_system();
  rested_from = NOT_RESTING;
  game_rate_restore = -1;
  pip_restore = -1;
  if (from_4k) leave_4k(reason, base);
  else choose_and_apply(reason, base);
  if (from_4k && current_tv_system() != base) note_own_change(now);
  show_setting();
}

static void believe_a_steady_list(int64_t now) {
  if (!came_from_4k || now - list_began_ms < STEADY_LIST_MS) return;
  if (!tv_lists_less(&watch.tv, &known_tv)) return;
  known_tv = watch.tv;
  choice_due = 1;
}

static void note_list(const struct tv_reading *tv, int64_t now) {
  if (!tv->connected || tv_formats_same(&tv->formats, &last_list)) return;
  last_list = tv->formats;
  list_began_ms = now;
}

static int held_by_the_limit(int64_t now) {
  const int needs_it = known_listing(current_tv_system()) == TV_LISTING_NO &&
    now - list_began_ms >= SURE_LIST_MS;
  return !needs_it && changed_too_often(now);
}

static int changed_too_often(int64_t now) {
  const int64_t oldest_ms = own_changes.at_ms[own_changes.count % OWN_CHANGES_MOST];
  const int held = own_changes.count >= OWN_CHANGES_MOST && now - oldest_ms < OWN_CHANGES_MS;
  if (held && !own_changes.told) {
    printf("FREETVBOXD OUTPUT LIMIT CHANGES=%d MINUTES=%d\n", OWN_CHANGES_MOST,
      OWN_CHANGES_MS / 60000);
  }
  own_changes.told = held;
  return held;
}

static void note_own_change(int64_t now) {
  own_changes.at_ms[own_changes.count++ % OWN_CHANGES_MOST] = now;
}

static int follows_4k_rule(void) {
  if (output_setting_chosen(choice.resolution) || trial_4k.active) return 0;
  if (came_from_4k) return 1;
  return !settings_resolution_offered() &&
    output_format_shown(standing_tv_system()) == OUTPUT_SHOWN_4K;
}

static int waits_for_a_quiet_time(void) {
  if (!something_shows() || link_is_new()) return 0;
  return known_listing(current_tv_system()) != TV_LISTING_NO;
}

static void leave_4k(const char *reason, int base) {
  enum apply_result result = REFUSED;
  change_failed = 0;
  for (int attempt = 0; result == REFUSED; attempt++) {
    const int target = output_format_below_4k(choice, &known_tv.formats, attempt);
    if (known_listing(target) != TV_LISTING_YES) break;
    result = leave_4k_at(reason, attempt);
    change_failed |= result != APPLIED;
  }
  if (result == APPLIED) {
    publish_now();
    return;
  }
  if (apply_tv_system(base)) output_revert_start(&revert, base, monotonic_ms());
  keep_current(reason);
}

static enum apply_result leave_4k_at(const char *reason, int attempt) {
  const struct tv_formats *tv = &known_tv.formats;
  const int before = current_tv_system();
  const int target = output_format_below_4k(choice, tv, attempt);
  const enum apply_result result = apply_tv_system(target);
  came_from_4k |= result == APPLIED;
  printf("FREETVBOXD OUTPUT %s SETTING=%s HZ=%d LISTS_1080P=%d LISTS_1080I=%d "
    "LISTS_720P=%d FROM=%s TO=%s LISTED=%d FAILED=%d\n", reason,
    output_setting_key(choice.resolution),
    output_format_rate_of(target) == UI_PICTURE_RATE_60 ? 60 : 50,
    tv->lists[UI_RESOLUTION_1080P], tv->lists[UI_RESOLUTION_1080I], tv->lists[UI_RESOLUTION_720P],
    output_format_name(before), output_format_name(target), known_listing(target), result);
  return result;
}

static enum tv_listing known_listing(int tv_system) {
  return tv_listing_of(&known_tv.formats, tv_system);
}

static int shows_4k(void) {
  return output_format_shown(current_tv_system()) == OUTPUT_SHOWN_4K;
}

static int link_is_new(void) {
  return monotonic_ms() - link_began_ms < TV_SETTLE_MS;
}

static int something_shows(void) {
  return started && (ui_shows_video() || ui_game_playing());
}

static int game_keeps_format(void) {
  return game_rate_restore >= 0 &&
    tv_listing_of(&watch.tv.formats, current_tv_system()) != TV_LISTING_NO;
}

static int pip_keeps_format(void) {
  return pip_restore >= 0 &&
    tv_listing_of(&watch.tv.formats, current_tv_system()) != TV_LISTING_NO;
}

static void choose_and_apply(const char *reason, int base) {
  const struct tv_formats *tv = &watch.tv.formats;
  const int before = current_tv_system();
  const int target = output_format_choose(choice, tv, base);
  const int failed = target != before && apply_tv_system(target);
  printf("FREETVBOXD OUTPUT %s SETTING=%s HZ=%d LISTS_1080P=%d LISTS_1080I=%d LISTS_720P=%d "
    "FROM=%s TO=%s FAILED=%d\n", reason, output_setting_key(choice.resolution),
    output_format_rate_of(target) == UI_PICTURE_RATE_60 ? 60 : 50,
    tv->lists[UI_RESOLUTION_1080P], tv->lists[UI_RESOLUTION_1080I], tv->lists[UI_RESOLUTION_720P],
    output_format_name(before), output_format_name(target), failed);
  if (failed && apply_tv_system(base)) output_revert_start(&revert, base, monotonic_ms());
  change_failed = failed;
  publish(tv);
}

static void keep_current(const char *reason) {
  const struct tv_formats *tv = &watch.tv.formats;
  printf("FREETVBOXD OUTPUT %s SETTING=unchosen LISTS_1080P=%d LISTS_1080I=%d LISTS_720P=%d "
    "KEPT=%s\n", reason, tv->lists[UI_RESOLUTION_1080P], tv->lists[UI_RESOLUTION_1080I],
    tv->lists[UI_RESOLUTION_720P], output_format_name(current_tv_system()));
  publish(tv);
}

static enum apply_result apply_tv_system(int tv_system) {
  int hd = -1;
  int sd = -1;
  yhw_vout_getTVSystem(&hd, &sd);
  if (hd == tv_system) return APPLIED;
  const int pip_wait = player_pip_close_and_wait(OUTPUT_PIP_WAIT_MS);
  printf("FREETVBOXD OUTPUT PIP_CLOSED WAIT_RC=%d\n", pip_wait);
  if (pip_wait) return PLAYER_BUSY;
  picture_shape_hold_window();
  screen_copy_settle();
  const int rc = yhw_vout_setTVSystem(tv_system, sd);
  player_note_new_format();
  picture_shape_let_window_go();
  int after_hd = -1;
  int after_sd = -1;
  yhw_vout_getTVSystem(&after_hd, &after_sd);
  printf("FREETVBOXD OUTPUT SET HD=%d SD=%d RC=%d NOW_HD=%d NOW_SD=%d\n", tv_system, sd, rc,
    after_hd, after_sd);
  screen_copy_measure_again();
  if (started) note_ui_scale();
  return rc || after_hd != tv_system ? REFUSED : APPLIED;
}

static void rest_picture(void) {
  if (rested_from != NOT_RESTING || access(PICTURE_REST_SWITCH, F_OK)) return;
  const int before = revert.active ? revert.tv_system : current_tv_system();
  const int resting = resting_tv_system();
  if (before < 0 || before == resting) return;
  if (apply_tv_system(resting)) {
    const int restored = apply_tv_system(before);
    if (restored) output_revert_start(&revert, before, monotonic_ms());
    printf("FREETVBOXD OUTPUT REST FAILED FROM=%s RESTORE_FAILED=%d\n", output_format_name(before),
      restored);
    return;
  }
  rested_from = before;
  revert.active = 0;
  printf("FREETVBOXD OUTPUT REST FROM=%s TO=%s\n", output_format_name(before),
    output_format_name(resting));
}

static int resting_tv_system(void) {
  return output_format_tv_system_of(UI_RESOLUTION_720P,
    choice.rate == UI_PICTURE_RATE_60 ? UI_PICTURE_RATE_60 : UI_PICTURE_RATE_50);
}

static void restore_picture(void) {
  if (rested_from == NOT_RESTING) return;
  const int format = rested_from;
  rested_from = NOT_RESTING;
  const int failed = apply_tv_system(format);
  printf("FREETVBOXD OUTPUT RESTORED TO=%s FAILED=%d\n", output_format_name(format), failed);
  if (failed) output_revert_start(&revert, format, monotonic_ms());
  if (started) publish_now();
}

static void note_ui_scale(void) {
  if (display_output_wants_sharp_ui() == ui_sharp()) return;
  printf("FREETVBOXD UI SCALE KEPT LAYER=%s OUTPUT=%s CHANGES_AT_NEXT_START=1\n",
    ui_sharp() ? "1920x1080" : "1280x720", output_format_name(current_tv_system()));
}

static void revert_trial(const char *reason) {
  trial.active = 0;
  choice = trial.previous;
  output_revert_start(&revert, trial.previous_tv_system, monotonic_ms());
  retry_revert(monotonic_ms());
  printf("FREETVBOXD OUTPUT %s FORMAT=%s REVERTED=%d\n", reason,
    output_format_name(current_tv_system()), !revert.active);
  ui_resolution_confirm_hide();
  publish_now();
  show_setting();
  ui_show_message(trial.question == OUTPUT_QUESTION_RATE
    ? "Picture rate not changed"
    : "Picture resolution not changed");
}

static void retry_revert(int64_t now) {
  const int failed = apply_tv_system(revert.tv_system);
  output_revert_note(&revert, !failed, now);
  printf("FREETVBOXD OUTPUT REVERT TO=%s FAILED=%d NEXT_WAIT_MS=%d\n",
    output_format_name(revert.tv_system), failed, failed ? revert.wait_ms : 0);
  if (failed) return;
  publish_now();
  show_setting();
}

static void show_setting(void) {
  const int current = standing_tv_system();
  const struct output_choice automatic = {UI_RESOLUTION_AUTOMATIC, choice.rate};
  const int given = output_format_choose(automatic, &watch.tv.formats, current);
  const enum tv_listing listing = tv_listing_of(&watch.tv.formats, given);
  const int only_guessed = output_format_shown(current) == OUTPUT_SHOWN_4K
    ? listing != TV_LISTING_YES
    : listing == TV_LISTING_NO && choice.resolution != UI_RESOLUTION_AUTOMATIC;
  ui_set_resolution(choice.resolution, output_format_short_name(current),
    only_guessed ? "" : output_format_short_name(given));
  ui_set_picture_rate(output_shown_hertz(choice, current));
}

static int standing_tv_system(void) {
  if (rested_from != NOT_RESTING) return rested_from;
  if (game_rate_restore >= 0) return game_rate_restore;
  return pip_restore >= 0 ? pip_restore : current_tv_system();
}

static void publish_now(void) {
  struct tv_formats tv;
  read_tv_formats(&tv);
  publish(&tv);
}

static void publish(const struct tv_formats *tv) {
  struct output_state state = {
    choice, current_tv_system(), 0, 0, *tv, trial.active, revert.active,
  };
  /* Report the temporary game mode without changing the saved preference. */
  if (game_rate_restore >= 0) state.choice.rate = output_format_rate_of(state.tv_system);
  yhw_vout_getDisplaySizeByTVSystem(state.tv_system, &state.width, &state.height);
  pthread_mutex_lock(&published_lock);
  published = state;
  pthread_mutex_unlock(&published_lock);
}

static void read_tv(struct tv_reading *tv) {
  *tv = (struct tv_reading){.connected = hdmi_connected()};
  if (!tv->connected) return;
  char maker[TV_MAKER_TEXT] = {0};
  char model[TV_MODEL_TEXT] = {0};
  if (!yhw_vout_getHdmiVendorInfo(maker, model)) {
    snprintf(tv->maker, sizeof tv->maker, "%.3s", maker);
    snprintf(tv->model, sizeof tv->model, "%.15s", model);
  }
  if (yhw_vout_getHdmiVersion(&tv->hdmi_version)) tv->hdmi_version = 0;
  read_tv_formats(&tv->formats);
}

static void read_tv_formats(struct tv_formats *tv) {
  *tv = (struct tv_formats){0};
  if (!hdmi_connected()) return;
  for (int i = UI_RESOLUTION_1080P; i < UI_RESOLUTION_COUNT; i++) {
    const enum ui_resolution resolution = (enum ui_resolution)i;
    tv->lists[i] = listing_of(output_format_tv_system_of(resolution, UI_PICTURE_RATE_50));
    tv->sixty_lists[i] = listing_of(output_format_tv_system_of(resolution, UI_PICTURE_RATE_60));
  }
  *tv = tv_formats_trusted(*tv);
}

static enum tv_listing listing_of(int tv_system) {
  int supported = 0;
  if (yhw_vout_getHdmiSupportTVSystemStatus(tv_system, &supported)) return TV_LISTING_UNKNOWN;
  return supported ? TV_LISTING_YES : TV_LISTING_NO;
}

static int hdmi_connected(void) {
  int connected = 0;
  int powered = 0;
  return yhw_vout_getHdmiConnectStatus(&connected, &powered) == 0 && connected;
}

static int current_tv_system(void) {
  int hd = -1;
  int sd = -1;
  return yhw_vout_getTVSystem(&hd, &sd) == 0 ? hd : -1;
}

static void wait_for_tv(void) {
  int waited_ms = 0;
  while (waited_ms < START_CONNECT_WAIT_MS && !hdmi_connected()) {
    usleep(START_CONNECT_STEP_MS * 1000);
    waited_ms += START_CONNECT_STEP_MS;
  }
  printf("FREETVBOXD OUTPUT START WAITED_MS=%d CONNECTED=%d\n", waited_ms, hdmi_connected());
}

static int lines_of(int tv_system) {
  int width = 0;
  int height = 0;
  if (tv_system < 0 || yhw_vout_getDisplaySizeByTVSystem(tv_system, &width, &height)) return 0;
  return height;
}
