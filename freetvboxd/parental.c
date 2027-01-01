#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "durable_file.h"
#include "own_stream_rules.h"
#include "parental.h"

#define LINE_SIZE 128
#define LIMIT_KEY "limit="
#define UNRATED_KEY "unrated="
#define BLOCKED_KEY "blocked="
#define HOURS_KEY "hours="
#define UNLOCK_KEY "unlock="

static pthread_mutex_t parental_lock = PTHREAD_MUTEX_INITIALIZER;
static const char *parental_path;
static int unread;
static enum ui_rating_limit limit;
static int unrated_needs_pin;
static char blocked[PARENTAL_BLOCKED_LIMIT][UI_CHANNEL_UUID_SIZE];
static int blocked_count;
static struct ui_pin_hours hours;
static int unlock_minutes;
static unsigned generation;

static int still_unread(void);
static void read_file(void);
static void close_all(void);
static void read_line(const char *line);
static void read_hours(const char *text);
static void add_blocked(const char *uuid);
static int blocked_index(const char *uuid);
static int usable_uuid(const char *uuid);
static int save(void);

void parental_load(const char *path) {
  pthread_mutex_lock(&parental_lock);
  parental_path = path;
  read_file();
  pthread_mutex_unlock(&parental_lock);
}

int parental_read_again(void) {
  pthread_mutex_lock(&parental_lock);
  const int failed = still_unread();
  pthread_mutex_unlock(&parental_lock);
  return failed;
}

static int still_unread(void) {
  if (unread) read_file();
  return unread;
}

static void read_file(void) {
  limit = UI_LIMIT_NONE;
  unrated_needs_pin = 0;
  blocked_count = 0;
  hours = (struct ui_pin_hours){0, UI_PIN_HOURS_FROM, UI_PIN_HOURS_UNTIL};
  unlock_minutes = 0;
  errno = 0;
  FILE *file = fopen(parental_path, "r");
  unread = !file && errno != ENOENT;
  char line[LINE_SIZE];
  while (file && fgets(line, sizeof line, file)) {
    line[strcspn(line, "\r\n")] = 0;
    read_line(line);
  }
  if (file) {
    unread = ferror(file) != 0;
    fclose(file);
  }
  if (unread) close_all();
  generation++;
}

static void close_all(void) {
  printf("FREETVBOXD PARENTAL NOT_READ\n");
  limit = UI_LIMIT_G;
  unrated_needs_pin = 1;
  blocked_count = 0;
  hours = (struct ui_pin_hours){0, UI_PIN_HOURS_FROM, UI_PIN_HOURS_UNTIL};
  unlock_minutes = 0;
}

enum ui_rating_limit parental_limit(void) {
  pthread_mutex_lock(&parental_lock);
  const enum ui_rating_limit value = limit;
  pthread_mutex_unlock(&parental_lock);
  return value;
}

int parental_set_limit(enum ui_rating_limit wanted) {
  pthread_mutex_lock(&parental_lock);
  if (still_unread()) {
    pthread_mutex_unlock(&parental_lock);
    return 1;
  }
  limit = ui_rating_limit_checked((int)wanted);
  const int failed = save();
  pthread_mutex_unlock(&parental_lock);
  return failed;
}

int parental_unrated_needs_pin(void) {
  pthread_mutex_lock(&parental_lock);
  const int value = unrated_needs_pin;
  pthread_mutex_unlock(&parental_lock);
  return value;
}

int parental_set_unrated_needs_pin(int needs_pin) {
  pthread_mutex_lock(&parental_lock);
  if (still_unread()) {
    pthread_mutex_unlock(&parental_lock);
    return 1;
  }
  unrated_needs_pin = needs_pin != 0;
  const int failed = save();
  pthread_mutex_unlock(&parental_lock);
  return failed;
}

int parental_channel_blocked(const char *uuid) {
  pthread_mutex_lock(&parental_lock);
  const int found = blocked_index(uuid) >= 0;
  pthread_mutex_unlock(&parental_lock);
  return found;
}

int parental_set_channel_blocked(const char *uuid, int wanted) {
  if (!usable_uuid(uuid)) return 1;
  pthread_mutex_lock(&parental_lock);
  if (still_unread()) {
    pthread_mutex_unlock(&parental_lock);
    return 1;
  }
  const int at = blocked_index(uuid);
  if (wanted && at < 0) add_blocked(uuid);
  if (!wanted && at >= 0) {
    memmove(blocked[at], blocked[at + 1], sizeof blocked[0] * (size_t)(blocked_count - at - 1));
    blocked_count--;
  }
  const int failed = (wanted && blocked_index(uuid) < 0) || save();
  pthread_mutex_unlock(&parental_lock);
  return failed;
}

int parental_blocked_count(void) {
  pthread_mutex_lock(&parental_lock);
  const int count = blocked_count;
  pthread_mutex_unlock(&parental_lock);
  return count;
}

int parental_copy_blocked(char (*out)[UI_CHANNEL_UUID_SIZE], int limit) {
  pthread_mutex_lock(&parental_lock);
  const int count = blocked_count < limit ? blocked_count : limit;
  memcpy(out, blocked, sizeof blocked[0] * (size_t)(count > 0 ? count : 0));
  pthread_mutex_unlock(&parental_lock);
  return count;
}

int parental_forget_streams(int (*gone)(const char *id)) {
  pthread_mutex_lock(&parental_lock);
  int kept = 0;
  for (int i = 0; i < blocked_count; i++) {
    if (own_stream_is_id(blocked[i]) && gone(blocked[i])) continue;
    if (kept != i) memcpy(blocked[kept], blocked[i], sizeof blocked[0]);
    kept++;
  }
  const int changed = kept != blocked_count;
  blocked_count = kept;
  if (changed) save();
  pthread_mutex_unlock(&parental_lock);
  return changed;
}

int parental_any_set(void) {
  pthread_mutex_lock(&parental_lock);
  const int any = limit != UI_LIMIT_NONE || unrated_needs_pin || blocked_count > 0;
  pthread_mutex_unlock(&parental_lock);
  return any;
}

void parental_describe(int pin_set, struct ui_parental *out) {
  pthread_mutex_lock(&parental_lock);
  out->pin_set = pin_set != 0;
  out->limit = limit;
  out->unrated_needs_pin = unrated_needs_pin;
  out->blocked_count = blocked_count;
  out->hours = hours;
  out->unlock_minutes = unlock_minutes;
  out->unread = unread;
  pthread_mutex_unlock(&parental_lock);
}

struct ui_pin_hours parental_hours(void) {
  pthread_mutex_lock(&parental_lock);
  const struct ui_pin_hours value = hours;
  pthread_mutex_unlock(&parental_lock);
  return value;
}

int parental_set_hours(const struct ui_pin_hours *wanted) {
  if (!ui_pin_hours_valid(wanted)) return 1;
  pthread_mutex_lock(&parental_lock);
  if (still_unread()) {
    pthread_mutex_unlock(&parental_lock);
    return 1;
  }
  hours = *wanted;
  hours.limited = wanted->limited != 0;
  const int failed = save();
  pthread_mutex_unlock(&parental_lock);
  return failed;
}

int parental_unlock_minutes(void) {
  pthread_mutex_lock(&parental_lock);
  const int value = unlock_minutes;
  pthread_mutex_unlock(&parental_lock);
  return value;
}

int parental_set_unlock_minutes(int minutes) {
  if (!ui_unlock_minutes_valid(minutes)) return 1;
  pthread_mutex_lock(&parental_lock);
  if (still_unread()) {
    pthread_mutex_unlock(&parental_lock);
    return 1;
  }
  unlock_minutes = minutes;
  const int failed = save();
  pthread_mutex_unlock(&parental_lock);
  return failed;
}

unsigned parental_generation(void) {
  pthread_mutex_lock(&parental_lock);
  const unsigned value = generation;
  pthread_mutex_unlock(&parental_lock);
  return value;
}

static void read_line(const char *line) {
  if (!strncmp(line, LIMIT_KEY, strlen(LIMIT_KEY))) {
    limit = ui_rating_limit_checked(atoi(line + strlen(LIMIT_KEY)));
  } else if (!strncmp(line, UNRATED_KEY, strlen(UNRATED_KEY))) {
    unrated_needs_pin = atoi(line + strlen(UNRATED_KEY)) == 1;
  } else if (!strncmp(line, HOURS_KEY, strlen(HOURS_KEY))) {
    read_hours(line + strlen(HOURS_KEY));
  } else if (!strncmp(line, UNLOCK_KEY, strlen(UNLOCK_KEY))) {
    const int minutes = atoi(line + strlen(UNLOCK_KEY));
    if (ui_unlock_minutes_valid(minutes)) unlock_minutes = minutes;
  } else if (!strncmp(line, BLOCKED_KEY, strlen(BLOCKED_KEY))) {
    const char *uuid = line + strlen(BLOCKED_KEY);
    if (usable_uuid(uuid) && blocked_index(uuid) < 0) add_blocked(uuid);
  }
}

static void read_hours(const char *text) {
  struct ui_pin_hours read;
  if (sscanf(text, "%d %d %d", &read.limited, &read.from, &read.until) != 3) return;
  if (read.limited < 0 || read.limited > 1 || !ui_pin_hours_valid(&read)) return;
  hours = read;
}

static void add_blocked(const char *uuid) {
  if (blocked_count == PARENTAL_BLOCKED_LIMIT) return;
  snprintf(blocked[blocked_count++], sizeof blocked[0], "%s", uuid);
}

static int blocked_index(const char *uuid) {
  if (!uuid || !uuid[0]) return -1;
  for (int i = 0; i < blocked_count; i++) {
    if (!strcmp(blocked[i], uuid)) return i;
  }
  return -1;
}

static int usable_uuid(const char *uuid) {
  if (!uuid || !uuid[0] || strlen(uuid) >= UI_CHANNEL_UUID_SIZE) return 0;
  return own_stream_id_good(uuid) || strspn(uuid, "0123456789abcdefABCDEF") == strlen(uuid);
}

static int save(void) {
  generation++;
  if (!parental_path) return 1;
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(parental_path, temporary, sizeof temporary);
  if (!file) return 1;
  fprintf(file, "%s%d\n%s%d\n", LIMIT_KEY, (int)limit, UNRATED_KEY, unrated_needs_pin);
  fprintf(file, "%s%d %d %d\n%s%d\n", HOURS_KEY, hours.limited, hours.from, hours.until, UNLOCK_KEY,
    unlock_minutes);
  for (int i = 0; i < blocked_count; i++) fprintf(file, "%s%s\n", BLOCKED_KEY, blocked[i]);
  return durable_file_commit(file, temporary, parental_path) != 0;
}
