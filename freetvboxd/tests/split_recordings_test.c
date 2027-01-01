#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>
#include "ad_breaks.h"
#include "cjson/cJSON.h"
#include "disk_flush.h"
#include "durable_file.h"
#include "folder_reader.h"
#include "large_file.h"
#include "open_files.h"
#include "recorded_length.h"
#include "recording_state.h"
#include "split_recordings.h"
#include "tvh.h"

#define CUT 99
#define PID_WITH_CLOCK 256

static int changes;
static int cut_at;
static char order[64];

static void change(char what);
static int cut_rename(const char *from, const char *to);
static int cut_unlink(const char *path);
static ssize_t cut_write(int file, const void *bytes, size_t size);
static int cut_flush(int file);
static int cut_utimes(const char *path, const struct timeval times[2]);
static int next_with_error(struct folder_reader *folder, struct folder_entry *entry);

#define SPARE_BYTES spare_bytes
#define BLOCK_PAUSE_US 0
#define FIRST_LOOK_SECONDS 0
#define LOOK_SECONDS 0
#define LOOK_AFTER_ERROR_SECONDS 0
#define PROC_ROOT proc_root
static long long spare_bytes;
static char proc_root[PATH_MAX];

#define rename cut_rename
#define unlink cut_unlink
#define write cut_write
#define utimes cut_utimes
#define disk_flush_open cut_flush
#define folder_next next_with_error
#include "../split_recordings.c"
#undef rename
#undef unlink
#undef write
#undef utimes
#undef disk_flush_open
#undef folder_next

#define PACKETS 6000

static char root[PATH_MAX];
static int failures;
static int folder_error;
static char shifted[40];
static unsigned shifted_by;
static enum tvh_finding finding = TVH_FOUND;
static char finished_path[SPLIT_PATH];

static void test_reads_the_parts_of_one_entry(void);
static void test_joins_two_parts(void);
static void test_joins_three_parts(void);
static void test_leaves_what_it_must_not_join(void);
static void test_flushes_before_it_swaps(void);
static void test_every_power_cut(void);
static void test_waits_for_the_end_of_the_recording(void);
static void test_leaves_other_recordings_alone(void);
static void test_looks_again_after_a_read_error(void);
static void test_parts_over_the_32_bit_limits(void);
static void setup(int parts, int gap_seconds);
static void write_part(const char *name, int start_seconds, int seconds, char mark, int torn);
static void write_packet(unsigned char *packet, uint64_t seconds, char mark);
static void write_entry(const char *uuid, int parts);
static struct split_recording split_of(int parts);
static int joined_right(int parts);
static int part_there(const char *name);
static int64_t size_of(const char *name);
static int marks_in(const char *name, char *out);
static void part_path(char *out, const char *name);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  char folder[] = "/tmp/split-recordings-XXXXXX";
  if (!mkdtemp(folder)) return 1;
  snprintf(root, sizeof root, "%s", folder);
  snprintf(proc_root, sizeof proc_root, "%s/proc", folder);
  snprintf(data, sizeof data, "%s", folder);
  test_reads_the_parts_of_one_entry();
  test_joins_two_parts();
  test_joins_three_parts();
  test_leaves_what_it_must_not_join();
  test_flushes_before_it_swaps();
  test_every_power_cut();
  test_waits_for_the_end_of_the_recording();
  test_leaves_other_recordings_alone();
  test_looks_again_after_a_read_error();
  if (getenv("LARGE_PARTS")) test_parts_over_the_32_bit_limits();
  char command[PATH_MAX + 16];
  snprintf(command, sizeof command, "rm -r '%s'", folder);
  if (system(command)) failures++;
  if (failures) return 1;
  printf("split_recordings_test: all passed\n");
  return 0;
}

static void test_reads_the_parts_of_one_entry(void) {
  const char *test = "the parts of one entry";
  setup(2, 60);
  struct split_recording split;
  char folder[PATH_MAX];
  snprintf(folder, sizeof folder, "%s/alpine", root);
  expect(split_recording_read("{\"files\":[{\"filename\":\"/recordings/Show.ts\"},"
    "{\"filename\":\"/recordings/Show-1.ts\"}]}", folder, &split) && split.count == 2, test, "two");
  expect(!split_recording_read("{\"files\":[{\"filename\":\"/recordings/Show-1.ts\"}]}", folder,
    &split), test, "one file is no split, whatever lies beside it");
  expect(!split_recording_read("{\"files\":[{\"filename\":\"/recordings/Gone.ts\"},"
    "{\"filename\":\"/recordings/Show-1.ts\"}]}", folder, &split), test, "a missing first part");
  expect(!split_recording_read("{\"files\":[{\"filename\":\"/recordings/Show.ts\"},"
    "{\"filename\":\"/recordings/Show.ts\"}]}", folder, &split), test, "the same file twice");
  expect(!split_recording_read("{\"title\":\"x\"}", folder, &split), test, "no files");
  expect(!split_recording_read("{\"files\":[{", folder, &split), test, "a damaged entry");
}

static void test_joins_two_parts(void) {
  const char *test = "two parts";
  setup(2, 60);
  const struct split_recording split = split_of(2);
  int64_t added = 0;
  expect(split_recording_join(&split, root, &added) == SPLIT_JOINED, test, "joined");
  expect(joined_right(2), test, "both parts in order, with whole packets, under the last name");
  expect(added == 160000, test, "the place moves by the first part and the gap");
  expect(!part_there("Show.edl") && !part_there("Show-1.edl"), test, "old ad breaks are gone");
  char path[PATH_MAX];
  part_path(path, "Show-1.ts");
  expect(large_file_modified(path) == 1700000000, test, "the date of the recording stays");
}

static void test_joins_three_parts(void) {
  setup(3, 30);
  const struct split_recording split = split_of(3);
  int64_t added = 0;
  expect(split_recording_join(&split, root, &added) == SPLIT_JOINED && joined_right(3),
    "three parts", "joined in order");
}

static void test_leaves_what_it_must_not_join(void) {
  const char *test = "no join";
  int64_t added = 0;
  setup(2, 60);
  struct split_recording split = split_of(2);
  spare_bytes = 1LL << 60;
  expect(split_recording_join(&split, root, &added) == SPLIT_NO_ROOM, test, "on a full disk");
  spare_bytes = 0;
  char link[PATH_MAX];
  snprintf(link, sizeof link, "%s/proc/7/fd/4", root);
  if (symlink(split.parts[1], link)) failures++;
  expect(split_recording_join(&split, root, &added) == SPLIT_IN_USE, test, "while one plays it");
  unlink(link);
  write_part("Show-1.ts", 100, 100, 'b', 0);
  write_part("Show.ts", 5000, 100, 'a', 0);
  const struct split_recording backwards = split_of(2);
  expect(split_recording_join(&backwards, root, &added) == SPLIT_CLOCKS_DIFFER, test,
    "a clock that went back");
  expect(part_there("Show.ts") && size_of("Show-1.ts") == PACKETS * PACKET_BYTES, test,
    "both parts are as they were");
}

static void test_flushes_before_it_swaps(void) {
  setup(2, 60);
  const struct split_recording split = split_of(2);
  int64_t added = 0;
  memset(order, 0, sizeof order);
  changes = 0;
  split_recording_join(&split, root, &added);
  const char *swap = strchr(order, 'r');
  const char *flush = strchr(order, 'f');
  const char *last_write = strrchr(order, 'w');
  const char *first_remove = strchr(order, 'u');
  expect(swap && flush && last_write && first_remove && last_write < flush && flush < swap &&
    swap < first_remove, "the order", "write, flush, swap, remove");
}

static void test_every_power_cut(void) {
  const char *test = "a power cut";
  int step = 0;
  int code = CUT;
  while (code == CUT) {
    step++;
    setup(2, 60);
    const struct split_recording split = split_of(2);
    fflush(stdout);
    const pid_t child = fork();
    if (!child) {
      int64_t added = 0;
      changes = 0;
      cut_at = step;
      split_recording_join(&split, root, &added);
      _exit(0);
    }
    int status = 0;
    waitpid(child, &status, 0);
    code = WEXITSTATUS(status);
    expect(part_there("Show-1.ts") && (joined_right(2) || part_there("Show.ts") ||
      size_of("Show-1.ts") > PACKETS * PACKET_BYTES), test, "nothing is lost at the cut");
    expect(!split_recordings_settle(root), test, "the next start settles it");
    struct split_recording left;
    char *entry = read_entry("0123");
    char folder[PATH_MAX];
    snprintf(folder, sizeof folder, "%s/alpine", root);
    int64_t added = 0;
    if (split_recording_read(entry, folder, &left)) split_recording_join(&left, root, &added);
    free(entry);
    if (!joined_right(2)) printf("step %d: ", step);
    expect(joined_right(2), test, "the next start ends with one whole recording");
  }
  expect(step > 8, test, "every change was cut short once");
}

static void test_waits_for_the_end_of_the_recording(void) {
  const char *test = "a recording that still runs";
  setup(2, 60);
  looked_until = 0;
  pending_count = 0;
  finding = TVH_NOT_FOUND;
  find_changed_entries();
  expect(pending_count == 1, test, "found");
  join_pending();
  expect(pending_count == 1 && part_there("Show.ts"), test, "left alone until it ends");
  finding = TVH_NO_ANSWER;
  join_pending();
  expect(pending_count == 1 && part_there("Show.ts"), test, "left alone with no answer");
  finding = TVH_FOUND;
  join_pending();
  expect(!pending_count && joined_right(2), test, "joined after it ends");
  expect(!strcmp(shifted, "0123") && shifted_by == 160000, test, "the saved place moves");
}

static void test_leaves_other_recordings_alone(void) {
  const char *test = "two recordings with one name";
  setup(2, 60);
  char path[PATH_MAX];
  snprintf(path, sizeof path, "%s" RECORDER_LOG "/0123", root);
  FILE *file = fopen(path, "w");
  fputs("{\"files\":[{\"filename\":\"/recordings/Show.ts\"}]}", file);
  fclose(file);
  snprintf(path, sizeof path, "%s" RECORDER_LOG "/4567", root);
  file = fopen(path, "w");
  fputs("{\"files\":[{\"filename\":\"/recordings/Show-1.ts\"}]}", file);
  fclose(file);
  looked_until = 0;
  pending_count = 0;
  find_changed_entries();
  join_pending();
  expect(!pending_count && part_there("Show.ts") && size_of("Show-1.ts") == PACKETS * PACKET_BYTES,
    test, "are never joined");
}

static void test_looks_again_after_a_read_error(void) {
  const char *test = "a folder with a read error";
  setup(2, 60);
  looked_until = 0;
  pending_count = 0;
  folder_error = 1;
  expect(find_changed_entries() < 0, test, "the error is told, so the next look waits longer");
  expect(!looked_until, test, "nothing counts as looked at");
  folder_error = 0;
  expect(!find_changed_entries(), test, "a good look has no error");
  expect(looked_until && pending_count == 1, test, "the next look finds the recording");
  join_pending();
  expect(!pending_count && joined_right(2), test, "and joins it");
}

static void test_parts_over_the_32_bit_limits(void) {
  const char *test = "parts of over 2 GB";
  const long long middle = 188LL * 12000000;
  setup(2, 60);
  for (int i = 0; i < 2; i++) {
    char command[PATH_MAX * 3];
    char path[PATH_MAX];
    part_path(path, i ? "Show-1.ts" : "Show.ts");
    snprintf(command, sizeof command, "dd if='%s' of='%s' bs=188 seek=%lld count=%d 2> /dev/null",
      path, path, middle / 188, PACKETS);
    if (system(command)) failures++;
  }
  const struct split_recording split = split_of(2);
  int64_t added = 0;
  expect(split_recording_join(&split, root, &added) == SPLIT_JOINED, test, "joined");
  expect(size_of("Show-1.ts") == 2 * (middle + PACKETS * 188), test, "over 4 GB together");
  expect(!part_there("Show.ts"), test, "the first part is gone");
}

static void setup(int parts, int gap_seconds) {
  char command[PATH_MAX * 3];
  snprintf(command, sizeof command, "rm -rf '%s/alpine' '%s/proc' '%s'/*.txt* '%s'/*.joining; "
    "mkdir -p '%s/alpine/recordings' '%s" RECORDER_LOG "' '%s/proc/7/fd'", root, root, root, root,
    root, root, root);
  if (system(command)) failures++;
  cut_at = 0;
  finding = TVH_FOUND;
  shifted[0] = 0;
  spare_bytes = 0;
  int start = 1000;
  for (int i = 0; i < parts; i++) {
    char name[32];
    snprintf(name, sizeof name, i ? "Show-%d.ts" : "Show.ts", i);
    write_part(name, start, 100, (char)('a' + i), i < parts - 1 ? 104 : 0);
    snprintf(finished_path, sizeof finished_path, "/recordings/%s", name);
    start += 100 + gap_seconds;
  }
  char path[PATH_MAX];
  part_path(path, "Show.edl");
  fclose(fopen(path, "w"));
  part_path(path, "Show-1.edl");
  fclose(fopen(path, "w"));
  write_entry("0123", parts);
}

static void write_part(const char *name, int start_seconds, int seconds, char mark, int torn) {
  char path[PATH_MAX];
  part_path(path, name);
  FILE *file = fopen(path, "wb");
  for (int i = 0; i < PACKETS; i++) {
    unsigned char packet[PACKET_BYTES];
    write_packet(packet, (uint64_t)start_seconds + (uint64_t)seconds * (uint64_t)i / (PACKETS - 1),
      mark);
    fwrite(packet, 1, sizeof packet, file);
  }
  for (int i = 0; torn && i < 3 * PACKET_BYTES + torn; i++) fputc(0, file);
  fclose(file);
  const struct timeval times[2] = {{1700000000, 0}, {1700000000, 0}};
  utimes(path, times);
}

static void write_packet(unsigned char *packet, uint64_t seconds, char mark) {
  const uint64_t ticks = seconds * 90000;
  memset(packet, mark, PACKET_BYTES);
  packet[0] = PACKET_START;
  packet[1] = PID_WITH_CLOCK >> 8;
  packet[2] = PID_WITH_CLOCK & 0xff;
  packet[3] = 0x30;
  packet[4] = 7;
  packet[5] = 0x10;
  packet[6] = (unsigned char)(ticks >> 25);
  packet[7] = (unsigned char)(ticks >> 17);
  packet[8] = (unsigned char)(ticks >> 9);
  packet[9] = (unsigned char)(ticks >> 1);
  packet[10] = (unsigned char)((ticks & 1) << 7);
}

static void write_entry(const char *uuid, int parts) {
  char path[PATH_MAX];
  snprintf(path, sizeof path, "%s" RECORDER_LOG "/%s", root, uuid);
  FILE *file = fopen(path, "w");
  fputs("{\"files\":[", file);
  for (int i = 0; i < parts; i++) {
    fprintf(file, i ? ",{\"filename\":\"/recordings/Show-%d.ts\"}"
      : "{\"filename\":\"/recordings/Show.ts\"}", i);
  }
  fputs("]}", file);
  fclose(file);
}

static struct split_recording split_of(int parts) {
  struct split_recording split = {.count = parts};
  for (int i = 0; i < parts; i++) {
    char name[32];
    snprintf(name, sizeof name, i ? "Show-%d.ts" : "Show.ts", i);
    snprintf(split.parts[i], sizeof split.parts[i], "%s/alpine/recordings/%s", root, name);
  }
  return split;
}

static int joined_right(int parts) {
  char last[32];
  snprintf(last, sizeof last, "Show-%d.ts", parts - 1);
  if (part_there("Show.ts") || (parts > 2 && part_there("Show-1.ts"))) return 0;
  char path[PATH_MAX];
  snprintf(path, sizeof path, "%s/" SPLIT_JOINING_FILE, root);
  if (!access(path, F_OK)) return 0;
  snprintf(path, sizeof path, "%s/" SPLIT_JOURNAL_FILE, root);
  if (!access(path, F_OK)) return 0;
  static char marks[4 * PACKETS + 1];
  if (marks_in(last, marks) != parts * PACKETS) return 0;
  for (int i = 0; i < parts * PACKETS; i++) if (marks[i] != 'a' + i / PACKETS) return 0;
  return 1;
}

static int marks_in(const char *name, char *out) {
  char path[PATH_MAX];
  part_path(path, name);
  FILE *file = fopen(path, "rb");
  unsigned char packet[PACKET_BYTES];
  int count = 0;
  size_t got = 0;
  while (file && count < 4 * PACKETS && (got = fread(packet, 1, sizeof packet, file)) == sizeof packet) {
    out[count++] = packet[0] == PACKET_START ? (char)packet[PACKET_BYTES - 1] : '?';
  }
  if (file) fclose(file);
  return got ? -1 : count;
}

static int part_there(const char *name) {
  char path[PATH_MAX];
  part_path(path, name);
  return !access(path, F_OK);
}

static int64_t size_of(const char *name) {
  char path[PATH_MAX];
  part_path(path, name);
  const int file = large_file_open(path);
  const int64_t size = file < 0 ? -1 : (int64_t)large_file_size(file);
  if (file >= 0) close(file);
  return size;
}

static void part_path(char *out, const char *name) {
  snprintf(out, PATH_MAX, "%s/alpine/recordings/%s", root, name);
}

static int next_with_error(struct folder_reader *folder, struct folder_entry *entry) {
  const int found = folder_next(folder, entry);
  if (found || !folder_error) return found;
  errno = EOVERFLOW;
  return -1;
}

static void change(char what) {
  if (cut_at && ++changes == cut_at) _exit(CUT);
  const size_t used = strlen(order);
  if (used < sizeof order - 1 && (!used || order[used - 1] != what)) order[used] = what;
}

static int cut_rename(const char *from, const char *to) {
  change('r');
  return rename(from, to);
}

static int cut_unlink(const char *path) {
  change('u');
  return unlink(path);
}

static ssize_t cut_write(int file, const void *bytes, size_t size) {
  change('w');
  return write(file, bytes, size);
}

static int cut_flush(int file) {
  change('f');
  return disk_flush_open(file);
}

static int cut_utimes(const char *path, const struct timeval times[2]) {
  change('t');
  return utimes(path, times);
}

enum tvh_finding tvh_find_finished(const char *uuid, struct tvh_finished *out) {
  (void)uuid;
  snprintf(out->path, sizeof out->path, "%s", finished_path);
  return finding;
}

void recording_state_shift(const char *key, unsigned added_ms) {
  snprintf(shifted, sizeof shifted, "%s", key);
  shifted_by = added_ms;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL split_recordings_test: %s: %s\n", test, what);
  failures++;
}
