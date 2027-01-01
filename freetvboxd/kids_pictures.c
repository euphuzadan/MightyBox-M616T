#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "durable_file.h"
#include "folder_reader.h"
#include "kids_pictures.h"
#include "large_file.h"

#define DIRECTORY_SIZE 160
#define PATH_SIZE 224
#define NAME_ENDING ".argb"
#define OLDEST_NAME 64
#define HASH_START 1469598103934665603ULL
#define HASH_PRIME 1099511628211ULL

static char directory[DIRECTORY_SIZE];

static void name_of(const char *title, char *out, size_t size);
static void path_of(const char *title, char *out, size_t size);
static int count_unchosen(const struct ui_kids_rules *rules, char *oldest, size_t size);
static int belongs_to_chosen(const char *name, const struct ui_kids_rules *rules);

void kids_pictures_use(const char *path) {
  snprintf(directory, sizeof directory, "%s", path);
}

int kids_picture_saved(const char *title) {
  char path[PATH_SIZE];
  path_of(title, path, sizeof path);
  FILE *file = fopen(path, "rb");
  if (!file) return 0;
  const int whole = !fseek(file, 0, SEEK_END) && ftell(file) == (long)KIDS_PICTURE_PIXELS * 4;
  fclose(file);
  return whole;
}

int kids_picture_save(const char *title, const uint32_t *pixels) {
  if (!directory[0]) return 1;
  mkdir(directory, 0755);
  char path[PATH_SIZE];
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  path_of(title, path, sizeof path);
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return 1;
  fwrite(pixels, 4, KIDS_PICTURE_PIXELS, file);
  return durable_file_commit(file, temporary, path) != 0;
}

int kids_picture_load(const char *title, uint32_t *pixels) {
  char path[PATH_SIZE];
  path_of(title, path, sizeof path);
  FILE *file = fopen(path, "rb");
  if (!file) return 1;
  const int whole = fread(pixels, 4, KIDS_PICTURE_PIXELS, file) == KIDS_PICTURE_PIXELS &&
    fgetc(file) == EOF;
  fclose(file);
  return !whole;
}

int kids_picture_due(struct kids_picture_turns *turns, int turn, const char *title,
  int64_t monotonic) {
  const int same = !strcmp(turns->titles[turn], title);
  if (same && monotonic - turns->tried[turn] < KIDS_PICTURE_RETRY_SECONDS) return 0;
  snprintf(turns->titles[turn], sizeof turns->titles[turn], "%s", title);
  turns->tried[turn] = monotonic;
  return !kids_picture_saved(title);
}

int kids_picture_wanted(struct kids_picture_turns *turns, const struct ui_kids_rules *rules,
  int64_t monotonic) {
  for (int i = 0; i < rules->series_count; i++) {
    if (kids_picture_due(turns, i, rules->series[i], monotonic)) return i;
  }
  return -1;
}

int kids_pictures_trim(const struct ui_kids_rules *rules, int limit) {
  const int keep = limit > rules->series_count ? limit - rules->series_count : 0;
  int removed = 0;
  char oldest[OLDEST_NAME] = "";
  while (count_unchosen(rules, oldest, sizeof oldest) > keep) {
    char path[PATH_SIZE + sizeof oldest];
    snprintf(path, sizeof path, "%s/%s", directory, oldest);
    if (unlink(path)) break;
    removed++;
  }
  return removed;
}

static int count_unchosen(const struct ui_kids_rules *rules, char *oldest, size_t size) {
  struct folder_reader *folder = directory[0] ? folder_open(directory) : NULL;
  if (!folder) return 0;
  int count = 0;
  int64_t oldest_at = 0;
  struct folder_entry entry;
  while (folder_next(folder, &entry) > 0) {
    const int counted = entry.name[0] != '.' && strlen(entry.name) < size &&
      !belongs_to_chosen(entry.name, rules);
    if (!counted) continue;
    char path[PATH_SIZE + OLDEST_NAME];
    snprintf(path, sizeof path, "%s/%s", directory, entry.name);
    const int64_t saved_at = large_file_modified(path);
    if (!count++ || saved_at < oldest_at) {
      oldest_at = saved_at;
      snprintf(oldest, size, "%s", entry.name);
    }
  }
  folder_close(folder);
  return count;
}

static void name_of(const char *title, char *out, size_t size) {
  uint64_t hash = HASH_START;
  for (; *title; title++) {
    hash = (hash ^ (uint64_t)tolower((unsigned char)*title)) * HASH_PRIME;
  }
  snprintf(out, size, "%016llx" NAME_ENDING, (unsigned long long)hash);
}

static void path_of(const char *title, char *out, size_t size) {
  char name[32];
  name_of(title, name, sizeof name);
  snprintf(out, size, "%s/%s", directory, name);
}

static int belongs_to_chosen(const char *name, const struct ui_kids_rules *rules) {
  for (int i = 0; i < rules->series_count; i++) {
    char wanted[32];
    name_of(rules->series[i], wanted, sizeof wanted);
    if (!strcmp(name, wanted)) return 1;
  }
  return 0;
}
