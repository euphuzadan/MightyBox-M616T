#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "disk_notice.h"

#define COPY_HELP "To copy recordings, ask the person who set up MightyBox."

static const char *seen_path;
static struct disk_notice_seen seen;

static enum ui_disk_concern tv_concern(const struct ui_sensors *sensors);
static int worse_than_seen(enum ui_disk_concern concern, long worn_sectors);
static int counts_worn_sectors(enum ui_disk_concern concern);
static void remember(enum ui_disk_concern concern, long worn_sectors);
static int save(void);

void disk_notice_load(const char *path) {
  seen_path = path;
  seen = (struct disk_notice_seen){UI_DISK_CONCERN_NONE, 0};
  FILE *file = fopen(path, "r");
  if (!file) return;
  int concern = 0;
  long worn = 0;
  const int read = fscanf(file, "%d %ld", &concern, &worn);
  fclose(file);
  const int valid = read == 2 && concern >= UI_DISK_CONCERN_NONE &&
    concern <= UI_DISK_CONCERN_FAILING && worn >= 0;
  if (valid) seen = (struct disk_notice_seen){(enum ui_disk_concern)concern, worn};
}

enum ui_disk_concern disk_notice_due(const struct ui_sensors *sensors) {
  if (sensors->disk_checked <= 0) return UI_DISK_CONCERN_NONE;
  const enum ui_disk_concern concern = tv_concern(sensors);
  if (concern < seen.concern) remember(concern, sensors->disk_worn_sectors);
  return worse_than_seen(concern, sensors->disk_worn_sectors) ? concern : UI_DISK_CONCERN_NONE;
}

void disk_notice_seen(const struct ui_sensors *sensors) {
  if (sensors->disk_checked <= 0) return;
  remember(tv_concern(sensors), sensors->disk_worn_sectors);
}

struct disk_notice_seen disk_notice_last_seen(void) {
  return seen;
}

void disk_notice_describe(const struct ui_sensors *sensors, struct ui_notice *notice) {
  const enum ui_disk_concern concern = ui_disk_concern(sensors);
  memset(notice, 0, sizeof *notice);
  notice->kind = UI_NOTICE_DISK;
  snprintf(notice->accept, sizeof notice->accept, "Disk health");
  snprintf(notice->dismiss, sizeof notice->dismiss, "Close");
  if (concern == UI_DISK_CONCERN_FAILING) {
    snprintf(notice->title, sizeof notice->title, "The disk is failing");
    snprintf(notice->detail, sizeof notice->detail, "Recordings may be lost soon. Copy recordings "
      "you want to keep, then replace the disk. " COPY_HELP);
    return;
  }
  snprintf(notice->title, sizeof notice->title, "The disk is wearing out");
  snprintf(notice->detail, sizeof notice->detail, "Some areas of the disk no longer hold data. "
    "Copy recordings you want to keep. " COPY_HELP);
}

static enum ui_disk_concern tv_concern(const struct ui_sensors *sensors) {
  const enum ui_disk_concern concern = ui_disk_concern(sensors);
  return concern == UI_DISK_CONCERN_OLD ? UI_DISK_CONCERN_NONE : concern;
}

static int worse_than_seen(enum ui_disk_concern concern, long worn_sectors) {
  if (concern > seen.concern) return 1;
  const int same_grade = concern == seen.concern && counts_worn_sectors(concern);
  return same_grade && worn_sectors > seen.worn_sectors;
}

static int counts_worn_sectors(enum ui_disk_concern concern) {
  return concern == UI_DISK_CONCERN_WORN || concern == UI_DISK_CONCERN_FAILING;
}

static void remember(enum ui_disk_concern concern, long worn_sectors) {
  const struct disk_notice_seen next = {concern, worn_sectors};
  if (!memcmp(&next, &seen, sizeof next)) return;
  seen = next;
  save();
}

static int save(void) {
  if (!seen_path) return 0;
  char temporary[256];
  snprintf(temporary, sizeof temporary, "%s.new", seen_path);
  FILE *file = fopen(temporary, "w");
  if (!file) return 1;
  const int printed = fprintf(file, "%d %ld\n", (int)seen.concern, seen.worn_sectors) > 0;
  const int flushed = !fflush(file) && !fsync(fileno(file));
  const int closed = !fclose(file);
  if (printed && flushed && closed && !rename(temporary, seen_path)) return 0;
  unlink(temporary);
  return 2;
}
