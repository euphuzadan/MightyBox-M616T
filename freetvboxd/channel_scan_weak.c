#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "channel_scan_weak.h"
#include "durable_file.h"

#define LINE_SIZE 512
#define FIELD_COUNT 8

static pthread_mutex_t weak_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t file_lock = PTHREAD_MUTEX_INITIALIZER;
static const char *weak_path;
static struct ui_weak_group groups[UI_WEAK_GROUPS];
static int group_count;

static int parse_group(char *line, struct ui_weak_group *out);
static int find_group(uint32_t frequency_hz);
static int find_near(uint32_t frequency_hz);
static void drop_near(uint32_t frequency_hz);
static int insertion_place(uint32_t frequency_hz);
static struct ui_weak_group *open_group(uint32_t frequency_hz);
static void copy_clean(char *out, size_t size, const char *text);
static void save(void);

void weak_groups_load(const char *path) {
  pthread_mutex_lock(&weak_lock);
  weak_path = path;
  group_count = 0;
  FILE *file = fopen(path, "r");
  char line[LINE_SIZE];
  while (file && group_count < UI_WEAK_GROUPS && fgets(line, sizeof line, file)) {
    if (parse_group(line, &groups[group_count])) group_count++;
  }
  if (file) fclose(file);
  pthread_mutex_unlock(&weak_lock);
}

int weak_groups_copy(struct ui_weak_group *out, int limit) {
  pthread_mutex_lock(&weak_lock);
  const int count = group_count < limit ? group_count : limit;
  memcpy(out, groups, sizeof groups[0] * (size_t)count);
  pthread_mutex_unlock(&weak_lock);
  return count;
}

int weak_groups_find(uint32_t frequency_hz, struct ui_weak_group *out) {
  pthread_mutex_lock(&weak_lock);
  const int at = find_group(frequency_hz);
  if (at >= 0 && out) *out = groups[at];
  pthread_mutex_unlock(&weak_lock);
  return at >= 0;
}

void weak_groups_note(uint32_t frequency_hz, const struct channel_scan_reading *reading,
  int checked_again, int64_t now) {
  pthread_mutex_lock(&weak_lock);
  struct ui_weak_group *group = open_group(frequency_hz);
  if (group) {
    group->strength_percent = reading->strength_percent;
    group->errors = reading->errors;
    group->checked_again = checked_again;
    group->checked_at = now;
  }
  pthread_mutex_unlock(&weak_lock);
  if (group) save();
}

void weak_groups_name(uint32_t frequency_hz, const char *name, const char *names, int channels) {
  pthread_mutex_lock(&weak_lock);
  const int at = find_group(frequency_hz);
  if (at >= 0) {
    copy_clean(groups[at].name, sizeof groups[at].name, name);
    copy_clean(groups[at].names, sizeof groups[at].names, names);
    groups[at].channels = channels;
  }
  pthread_mutex_unlock(&weak_lock);
  if (at >= 0) save();
}

void weak_groups_remove(uint32_t frequency_hz) {
  pthread_mutex_lock(&weak_lock);
  const int before = group_count;
  drop_near(frequency_hz);
  const int dropped = group_count < before;
  pthread_mutex_unlock(&weak_lock);
  if (dropped) save();
}

static void drop_near(uint32_t frequency_hz) {
  for (int at = find_near(frequency_hz); at >= 0; at = find_near(frequency_hz)) {
    group_count--;
    memmove(&groups[at], &groups[at + 1], sizeof groups[0] * (size_t)(group_count - at));
  }
}

static struct ui_weak_group *open_group(uint32_t frequency_hz) {
  const int known = find_group(frequency_hz);
  if (known >= 0) return &groups[known];
  drop_near(frequency_hz);
  if (group_count == UI_WEAK_GROUPS) return NULL;
  const int at = insertion_place(frequency_hz);
  memmove(&groups[at + 1], &groups[at], sizeof groups[0] * (size_t)(group_count - at));
  group_count++;
  memset(&groups[at], 0, sizeof groups[at]);
  groups[at].frequency_hz = frequency_hz;
  return &groups[at];
}

static int insertion_place(uint32_t frequency_hz) {
  int at = 0;
  while (at < group_count && groups[at].frequency_hz < frequency_hz) at++;
  return at;
}

static int find_group(uint32_t frequency_hz) {
  for (int i = 0; i < group_count; i++) if (groups[i].frequency_hz == frequency_hz) return i;
  return -1;
}

static int find_near(uint32_t frequency_hz) {
  for (int i = 0; i < group_count; i++) {
    if (channel_scan_near(groups[i].frequency_hz, frequency_hz)) return i;
  }
  return -1;
}

static int parse_group(char *line, struct ui_weak_group *out) {
  line[strcspn(line, "\r\n")] = 0;
  char *fields[FIELD_COUNT];
  char *at = line;
  for (int i = 0; i < FIELD_COUNT; i++) {
    if (!at) return 0;
    fields[i] = at;
    at = strchr(at, '\t');
    if (at) *at++ = 0;
  }
  memset(out, 0, sizeof *out);
  out->frequency_hz = (uint32_t)strtoul(fields[0], NULL, 10);
  out->strength_percent = atoi(fields[1]);
  out->errors = atoi(fields[2]);
  out->checked_again = atoi(fields[3]) != 0;
  out->checked_at = strtoll(fields[4], NULL, 10);
  out->channels = atoi(fields[5]);
  copy_clean(out->name, sizeof out->name, fields[6]);
  copy_clean(out->names, sizeof out->names, fields[7]);
  return out->frequency_hz != 0 && find_near(out->frequency_hz) < 0;
}

static void save(void) {
  pthread_mutex_lock(&file_lock);
  static struct ui_weak_group saved[UI_WEAK_GROUPS];
  const int count = weak_groups_copy(saved, UI_WEAK_GROUPS);
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(weak_path, temporary, sizeof temporary);
  for (int i = 0; file && i < count; i++) {
    const struct ui_weak_group *group = &saved[i];
    fprintf(file, "%u\t%d\t%d\t%d\t%lld\t%d\t%s\t%s\n", group->frequency_hz,
      group->strength_percent, group->errors, group->checked_again,
      (long long)group->checked_at, group->channels, group->name, group->names);
  }
  if (file) durable_file_commit(file, temporary, weak_path);
  pthread_mutex_unlock(&file_lock);
}

static void copy_clean(char *out, size_t size, const char *text) {
  snprintf(out, size, "%s", text);
  for (char *at = out; *at; at++) if (*at == '\t' || *at == '\n' || *at == '\r') *at = ' ';
}
