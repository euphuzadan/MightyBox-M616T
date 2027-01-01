#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "durable_file.h"
#include "kids_menu.h"
#include "settings_lock.h"

#define LINE_SIZE (UI_GAME_PATH_TEXT + 32)
#define PATH_SIZE 256
#define LOCK_NOT_READ -1

static pthread_mutex_t kids_lock = PTHREAD_MUTEX_INITIALIZER;
static char rules_file[PATH_SIZE];
static char open_file[PATH_SIZE];
static struct ui_kids_rules saved;
static struct ui_kids_rules found;
static struct ui_kids_rules now;
static struct ui_kids_session session;
static struct ui_kids_state state = {.phase = UI_KIDS_FULL_MENU, .seconds_left = -1};
static int chosen;
static int rules_unread;
static int stepped;
static int open_saved;

static const struct ui_kids_rules *rules_now(void);
static int locked_now(void);
static int pin_set(void);
static void note_lock(int locked);
static void read_saved(void);
static int read_rules(const char *path, struct ui_kids_rules *into);
static void read_line(const char *line, struct ui_kids_rules *into);
static int read_number(const char *line, const char *key, int count, int when_wrong, int *value);
static const char *text_after(const char *line, const char *key);
static void read_bedtime(const char *text, struct ui_kids_bedtime *bedtime);
static int write_rules(const struct ui_kids_rules *from);
static int read_open(const char *path);
static int save_open(int open);
static int one_line(const char *text);

void kids_menu_load(const char *rules_path, const char *open_path) {
  pthread_mutex_lock(&kids_lock);
  snprintf(rules_file, sizeof rules_file, "%s", rules_path);
  snprintf(open_file, sizeof open_file, "%s", open_path);
  ui_kids_start_choices(&found, NULL, 0, NULL);
  read_saved();
  if (rules_unread) printf("FREETVBOXD KIDS NOT_READ\n");
  open_saved = read_open(open_file);
  ui_kids_session_start(&session, &saved, open_saved);
  stepped = 0;
  state = (struct ui_kids_state){
    .phase = session.open ? UI_KIDS_NO_CLOCK : UI_KIDS_FULL_MENU, .locked = saved.locked,
    .seconds_left = -1,
  };
  pthread_mutex_unlock(&kids_lock);
}

int kids_menu_chosen(void) {
  pthread_mutex_lock(&kids_lock);
  const int value = chosen;
  pthread_mutex_unlock(&kids_lock);
  return value;
}

void kids_menu_copy(struct ui_kids_rules *out) {
  pthread_mutex_lock(&kids_lock);
  *out = *rules_now();
  pthread_mutex_unlock(&kids_lock);
}

void kids_menu_saved_copy(struct ui_kids_rules *out) {
  pthread_mutex_lock(&kids_lock);
  *out = saved;
  ui_kids_use_found(out, &found);
  pthread_mutex_unlock(&kids_lock);
}

int kids_menu_locked(void) {
  pthread_mutex_lock(&kids_lock);
  const int locked = locked_now();
  pthread_mutex_unlock(&kids_lock);
  return locked;
}

int kids_menu_find(const struct ui_channel *channels, int channel_count,
  const struct ui_recording *recordings, int recording_count) {
  static struct ui_kids_rules before;
  pthread_mutex_lock(&kids_lock);
  before = found;
  memset(found.channels, 0, sizeof found.channels);
  memset(found.series, 0, sizeof found.series);
  ui_kids_find_channels(&found, channels, channel_count);
  ui_kids_find_series(&found, &found, recordings, recording_count);
  const int changed = memcmp(&before, &found, sizeof found) != 0;
  pthread_mutex_unlock(&kids_lock);
  return changed;
}

int kids_menu_locks_too_soon(const struct ui_kids_rules *wanted, int lists_read) {
  pthread_mutex_lock(&kids_lock);
  const int keeps_found_lists = wanted->locked && !saved.locked &&
    !(wanted->own_channels && wanted->own_series);
  pthread_mutex_unlock(&kids_lock);
  return keeps_found_lists && !lists_read;
}

int kids_menu_replace(const struct ui_kids_rules *rules) {
  static struct ui_kids_rules wanted;
  pthread_mutex_lock(&kids_lock);
  if (rules_unread) {
    read_saved();
    if (!rules_unread) {
      pthread_mutex_unlock(&kids_lock);
      return 1;
    }
  }
  wanted = *rules;
  ui_kids_settle(&wanted);
  const int locks_open_menu = session.open && wanted.locked && wanted.opens != UI_KIDS_OFF &&
    !open_saved && pin_set();
  const int failed = (locks_open_menu && save_open(1)) || write_rules(&wanted);
  if (!failed) {
    const int bedtime_changed = memcmp(&saved.bedtime, &wanted.bedtime, sizeof saved.bedtime);
    if (bedtime_changed) session.extra_until = 0;
    if (wanted.opens == UI_KIDS_OFF && session.open) {
      ui_kids_session_leave(&session);
      save_open(0);
    }
    saved = wanted;
    chosen = 1;
    rules_unread = 0;
  }
  pthread_mutex_unlock(&kids_lock);
  return failed;
}

int kids_menu_forget_channel(const char *uuid) {
  pthread_mutex_lock(&kids_lock);
  const int listed = saved.own_channels && ui_kids_channel_chosen(&saved, uuid);
  if (listed) ui_kids_choose_channel(&saved, uuid, 0);
  if (!saved.own_channels && ui_kids_channel_chosen(&found, uuid)) {
    ui_kids_choose_channel(&found, uuid, 0);
    found.own_channels = 0;
  }
  const int failed = listed && chosen && !rules_unread && write_rules(&saved);
  pthread_mutex_unlock(&kids_lock);
  return failed;
}

void kids_menu_step(int enabled, const struct ui_kids_moment *moment, struct ui_kids_state *out) {
  pthread_mutex_lock(&kids_lock);
  const struct ui_kids_rules *rules = rules_now();
  note_lock(rules->locked);
  state = ui_kids_step(&session, rules, enabled && rules->opens != UI_KIDS_OFF, moment);
  *out = state;
  pthread_mutex_unlock(&kids_lock);
}

void kids_menu_peek(const struct ui_kids_moment *moment, struct ui_kids_state *out) {
  struct ui_kids_session opened;
  ui_kids_session_open(&opened);
  pthread_mutex_lock(&kids_lock);
  const struct ui_kids_rules *rules = rules_now();
  *out = ui_kids_step(&opened, rules, rules->opens != UI_KIDS_OFF, moment);
  pthread_mutex_unlock(&kids_lock);
}

void kids_menu_state(struct ui_kids_state *out) {
  pthread_mutex_lock(&kids_lock);
  *out = state;
  pthread_mutex_unlock(&kids_lock);
}

int kids_menu_controls(void) {
  pthread_mutex_lock(&kids_lock);
  const int controls = ui_kids_controls(state.phase);
  pthread_mutex_unlock(&kids_lock);
  return controls;
}

int kids_menu_open(void) {
  pthread_mutex_lock(&kids_lock);
  const int usable = saved.opens != UI_KIDS_OFF;
  if (usable && !session.open) ui_kids_session_open(&session);
  const int failed = !usable || (locked_now() && save_open(1));
  pthread_mutex_unlock(&kids_lock);
  return failed;
}

int kids_menu_leave(void) {
  pthread_mutex_lock(&kids_lock);
  if (rules_unread) read_saved();
  ui_kids_session_leave(&session);
  const int failed = open_saved && save_open(0);
  pthread_mutex_unlock(&kids_lock);
  return failed;
}

int kids_menu_add_time(const struct ui_kids_moment *moment, int minutes) {
  pthread_mutex_lock(&kids_lock);
  const int refused = ui_kids_session_add_time(&session, rules_now(), moment, minutes);
  pthread_mutex_unlock(&kids_lock);
  return refused;
}

int kids_menu_note_standby(void) {
  pthread_mutex_lock(&kids_lock);
  const int was_open = session.open;
  ui_kids_session_standby(&session, rules_now());
  session.closed_since = 0;
  const int opened = session.open && !was_open;
  const int failed = opened && save_open(1);
  pthread_mutex_unlock(&kids_lock);
  return failed;
}

void kids_menu_note_key(int64_t monotonic) {
  pthread_mutex_lock(&kids_lock);
  ui_kids_session_note_key(&session, monotonic);
  pthread_mutex_unlock(&kids_lock);
}

int kids_menu_standby_due(int64_t monotonic) {
  pthread_mutex_lock(&kids_lock);
  const int due = ui_kids_standby_due(&session, monotonic);
  pthread_mutex_unlock(&kids_lock);
  return due;
}

int kids_menu_phone_refused(const char *channel_uuid, const char *title) {
  pthread_mutex_lock(&kids_lock);
  const struct ui_kids_rules *rules = rules_now();
  const int listed = title ? ui_kids_series_chosen(rules, title)
    : ui_kids_channel_chosen(rules, channel_uuid);
  const int refused = ui_kids_phone_refusal(rules, state.phase, listed) != UI_KIDS_ALLOWED;
  pthread_mutex_unlock(&kids_lock);
  return refused;
}

static const struct ui_kids_rules *rules_now(void) {
  now = saved;
  ui_kids_use_found(&now, &found);
  if (!locked_now()) ui_kids_keep_open_rules(&now);
  return &now;
}

static int locked_now(void) {
  return saved.locked && saved.opens != UI_KIDS_OFF && pin_set();
}

static int pin_set(void) {
  struct settings_lock_state lock;
  settings_lock_state(settings_lock_clock(), &lock);
  return lock.on;
}

static void note_lock(int locked) {
  if (!stepped && !locked) ui_kids_session_leave(&session);
  if (stepped && locked && !state.locked && open_saved != session.open) save_open(session.open);
  stepped = 1;
}

static void read_saved(void) {
  ui_kids_start_choices(&saved, NULL, 0, NULL);
  chosen = read_rules(rules_file, &saved);
}

static int read_rules(const char *path, struct ui_kids_rules *into) {
  FILE *file = fopen(path, "r");
  rules_unread = !file && errno != ENOENT;
  if (!file && !rules_unread) return 0;
  into->opens = UI_KIDS_AT_POWER_ON;
  into->locked = LOCK_NOT_READ;
  into->bedtime.on = 1;
  into->channel_count = into->series_count = into->game_count = 0;
  into->own_channels = into->own_series = into->own_games = 1;
  char line[LINE_SIZE];
  while (file && fgets(line, sizeof line, file)) {
    line[strcspn(line, "\r\n")] = 0;
    read_line(line, into);
  }
  if (file) {
    rules_unread = ferror(file) != 0;
    fclose(file);
  }
  if (into->locked == LOCK_NOT_READ) into->locked = into->opens != UI_KIDS_OFF;
  ui_kids_settle(into);
  return 1;
}

static void read_line(const char *line, struct ui_kids_rules *into) {
  int value = 0;
  if (read_number(line, "opens=", UI_KIDS_OPENS_COUNT, UI_KIDS_AT_POWER_ON, &value)) {
    into->opens = (enum ui_kids_opens)value;
  } else if (read_number(line, "locked=", 2, 1, &value)) {
    into->locked = value;
  } else if (read_number(line, "exit=", UI_KIDS_SEQUENCE_COUNT, UI_KIDS_FIRST_BUTTONS, &value)) {
    into->buttons = (enum ui_kids_sequence)value;
  } else if (read_number(line, "own-channels=", 2, 1, &value)) {
    into->own_channels = value;
  } else if (read_number(line, "own-series=", 2, 1, &value)) {
    into->own_series = value;
  } else if (read_number(line, "own-games=", 2, 1, &value)) {
    into->own_games = value;
  } else if (read_number(line, "stop=", UI_KIDS_STOP_COUNT, UI_KIDS_STOP_AT_TIME, &value)) {
    into->stop = (enum ui_kids_stop)value;
  } else if (read_number(line, "leave=", UI_KIDS_LEAVE_COUNT, UI_KIDS_LEAVE_WITH_PIN, &value)) {
    into->leave = (enum ui_kids_leave)value;
  } else if (read_number(line, "limit-from=", UI_KIDS_LIMIT_FROM_COUNT, UI_KIDS_LIMIT_OWN,
    &value)) {
    into->limit_from = (enum ui_kids_limit_from)value;
  } else if (read_number(line, "phone=", UI_KIDS_PHONE_COUNT, UI_KIDS_PHONE_CHOSEN, &value)) {
    into->phone = (enum ui_kids_phone)value;
  } else if (read_number(line, "sharing=", UI_KIDS_SHARING_COUNT, UI_KIDS_SHARING_PAUSED,
    &value)) {
    into->sharing = (enum ui_kids_sharing)value;
  } else if (read_number(line, "limit=", UI_LIMIT_COUNT, UI_LIMIT_G, &value)) {
    into->limit = (enum ui_rating_limit)value;
  }
  const char *text = text_after(line, "bedtime=");
  if (text) read_bedtime(text, &into->bedtime);
  if ((text = text_after(line, "channel="))) ui_kids_choose_channel(into, text, 1);
  if ((text = text_after(line, "series="))) ui_kids_choose_series(into, text, 1);
  if ((text = text_after(line, "game="))) ui_kids_choose_game(into, text, 1);
}

static int read_number(const char *line, const char *key, int count, int when_wrong, int *value) {
  const char *text = text_after(line, key);
  if (!text) return 0;
  char *end = NULL;
  const long read = strtol(text, &end, 10);
  const int valid = end != text && !*end && read >= 0 && read < count;
  *value = valid ? (int)read : when_wrong;
  return 1;
}

static const char *text_after(const char *line, const char *key) {
  const size_t length = strlen(key);
  return strncmp(line, key, length) ? NULL : line + length;
}

static void read_bedtime(const char *text, struct ui_kids_bedtime *bedtime) {
  struct ui_kids_bedtime read;
  if (sscanf(text, "%d %d %d %d", &read.on, &read.weekdays, &read.weekends, &read.morning) != 4) {
    return;
  }
  if (read.on < 0 || read.on > 1 || !ui_kids_bedtime_valid(&read)) return;
  *bedtime = read;
}

static int write_rules(const struct ui_kids_rules *from) {
  if (!rules_file[0]) return 1;
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(rules_file, temporary, sizeof temporary);
  if (!file) return 1;
  fprintf(file, "opens=%d\nstop=%d\nleave=%d\nlimit-from=%d\nphone=%d\nsharing=%d\nlimit=%d\n",
    (int)from->opens, (int)from->stop, (int)from->leave, (int)from->limit_from,
    (int)from->phone, (int)from->sharing, (int)from->limit);
  fprintf(file, "locked=%d\nexit=%d\nown-channels=%d\nown-series=%d\nown-games=%d\n",
    from->locked, (int)from->buttons, from->own_channels, from->own_series, from->own_games);
  fprintf(file, "bedtime=%d %d %d %d\n", from->bedtime.on, from->bedtime.weekdays,
    from->bedtime.weekends, from->bedtime.morning);
  for (int i = 0; from->own_channels && i < from->channel_count; i++) {
    fprintf(file, "channel=%s\n", from->channels[i]);
  }
  for (int i = 0; from->own_series && i < from->series_count; i++) {
    if (one_line(from->series[i])) fprintf(file, "series=%s\n", from->series[i]);
  }
  for (int i = 0; from->own_games && i < from->game_count; i++) {
    if (one_line(from->games[i])) fprintf(file, "game=%s\n", from->games[i]);
  }
  return durable_file_commit(file, temporary, rules_file) != 0;
}

static int read_open(const char *path) {
  FILE *file = fopen(path, "r");
  if (!file) return errno != ENOENT;
  const int first = fgetc(file);
  fclose(file);
  return first != '0';
}

static int save_open(int open) {
  if (!open_file[0]) return 1;
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(open_file, temporary, sizeof temporary);
  if (!file) return 1;
  fprintf(file, "%d\n", open != 0);
  if (durable_file_commit(file, temporary, open_file)) return 1;
  open_saved = open != 0;
  return 0;
}

static int one_line(const char *text) {
  return !strpbrk(text, "\r\n");
}
