#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "bt_command.h"
#include "bt_driver.h"

#define VERSION_PATH "/proc/driver/btusb/version"
#define KNOWN_VERSION "version : BSA0106_01.52.00"
#define COUNTERS_PATH "/proc/driver/btusb/btusb0/stats"
#define USERS_PATH "/sys/module/btusb/refcnt"
#define LOADED_PATH "/sys/module/btusb"
#define RMMOD "/sbin/rmmod"
#define INSMOD "/sbin/insmod"
#define DATA_BUFFERS 12
#define EVENT_BUFFERS 8
#define ENOUGH_DATA_BUFFERS 7
#define ENOUGH_EVENT_BUFFERS 5
#define COUNTER_COUNT 4
#define LINE_BYTES 128
#define ANSWER_BYTES 2048
#define ANSWERS_AT_ONCE 32
#define CHECK_MS 20
#define CHIP_RESET_MS 300
#define DEVICE_FILE_LIMIT_MS 2000
#define FREE_WAIT_MS 2000
#define COUNTERS_WAIT_MS 1000
#define COMMAND_LIMIT_MS 10000
#define LOAD_TRIES 2

static int version_is_known(void);
static int read_buffers(struct bt_driver_buffers *buffers);
static int is_full(const struct bt_driver_buffers *buffers);
static int is_enough(const struct bt_driver_buffers *buffers);
static enum bt_driver_result load_fresh(const struct bt_driver_paths *paths);
static enum bt_driver_result result_of_load(void);
static void wait_for_device_file(const char *path, int wanted);
static int is_free_soon(void);
static int read_users(void);
static int reset_chip(const char *device_path);
static void read_answers(int device);
static int unload(void);
static int load_again(const char *module_path);
static int is_full_soon(void);
static void put_mark(const char *path);
static int read_first_line(const char *path, char *line, int size);
static void wait_ms(int ms);

enum bt_driver_result bt_driver_renew(const struct bt_driver_paths *paths,
  struct bt_driver_buffers *before) {
  *before = (struct bt_driver_buffers){-1, -1};
  if (!version_is_known() || read_buffers(before)) {
    return bt_driver_is_away(paths->away_mark) && read_users() == 0 ? load_fresh(paths)
      : BT_DRIVER_UNKNOWN;
  }
  if (is_enough(before)) {
    unlink(paths->away_mark);
    return is_full(before) ? BT_DRIVER_READY : BT_DRIVER_ENOUGH;
  }
  if (access(paths->module, R_OK)) return BT_DRIVER_NO_FILE;
  if (!is_free_soon()) return BT_DRIVER_IN_USE;
  if (reset_chip(paths->device)) return BT_DRIVER_RESET_FAILED;
  put_mark(paths->away_mark);
  const enum bt_driver_result result = load_fresh(paths);
  if (result == BT_DRIVER_UNLOAD_FAILED) unlink(paths->away_mark);
  return result;
}

void bt_driver_describe(char *out, size_t size) {
  char line[LINE_BYTES];
  struct bt_driver_buffers now = {-1, -1};
  const int read = !read_first_line(VERSION_PATH, line, sizeof line);
  const char *version = read ? strrchr(line, ' ') : NULL;
  read_buffers(&now);
  snprintf(out, size, "version=%s data=%d events=%d", version ? version + 1 : "none", now.data,
    now.events);
}

int bt_driver_load(const char *module_path) {
  return bt_command_run((const char *const[]){INSMOD, module_path, NULL}, COMMAND_LIMIT_MS);
}

int bt_driver_is_away(const char *away_mark) {
  return !access(away_mark, F_OK);
}

const char *bt_driver_result_name(enum bt_driver_result result) {
  static const char *const names[] = {
    "ready", "enough", "renewed", "unknown", "no_file", "in_use", "reset_failed", "unload_failed",
    "unload_late", "load_failed", "still_short", "renewed_enough",
  };
  return names[result];
}

static int version_is_known(void) {
  char line[LINE_BYTES];
  return !read_first_line(VERSION_PATH, line, sizeof line) && !strcmp(line, KNOWN_VERSION);
}

static int read_buffers(struct bt_driver_buffers *buffers) {
  FILE *file = fopen(COUNTERS_PATH, "r");
  if (!file) return -1;
  static const char *const names[COUNTER_COUNT] = {
    "acl_rx_submit_ok", "acl_rx_complete", "event_submit_ok", "event_complete",
  };
  unsigned long values[COUNTER_COUNT] = {0};
  int found = 0;
  char line[LINE_BYTES];
  while (fgets(line, sizeof line, file)) {
    char name[LINE_BYTES];
    unsigned long value;
    if (sscanf(line, "%127s = %lu", name, &value) != 2) continue;
    for (int i = 0; i < COUNTER_COUNT; i++) {
      if (strcmp(name, names[i])) continue;
      values[i] = value;
      found |= 1 << i;
    }
  }
  fclose(file);
  if (found != (1 << COUNTER_COUNT) - 1) return -1;
  buffers->data = (int)(values[0] - values[1]);
  buffers->events = (int)(values[2] - values[3]);
  return 0;
}

static int is_full(const struct bt_driver_buffers *buffers) {
  return buffers->data >= DATA_BUFFERS && buffers->events >= EVENT_BUFFERS;
}

static int is_enough(const struct bt_driver_buffers *buffers) {
  return buffers->data >= ENOUGH_DATA_BUFFERS && buffers->events >= ENOUGH_EVENT_BUFFERS;
}

static enum bt_driver_result load_fresh(const struct bt_driver_paths *paths) {
  const int unloaded = unload();
  if (unloaded == BT_COMMAND_LATE) return BT_DRIVER_UNLOAD_LATE;
  if (unloaded) return BT_DRIVER_UNLOAD_FAILED;
  wait_for_device_file(paths->device, 0);
  if (load_again(paths->module)) return BT_DRIVER_LOAD_FAILED;
  const enum bt_driver_result result = result_of_load();
  if (result == BT_DRIVER_RENEWED) wait_for_device_file(paths->device, 1);
  return result;
}

static enum bt_driver_result result_of_load(void) {
  if (is_full_soon()) return BT_DRIVER_RENEWED;
  struct bt_driver_buffers now;
  return !read_buffers(&now) && is_enough(&now) ? BT_DRIVER_RENEWED_ENOUGH : BT_DRIVER_STILL_SHORT;
}

static void wait_for_device_file(const char *path, int wanted) {
  for (int waited = 0; waited < DEVICE_FILE_LIMIT_MS; waited += CHECK_MS) {
    if ((access(path, F_OK) == 0) == wanted) return;
    wait_ms(CHECK_MS);
  }
}

static int is_free_soon(void) {
  int users = read_users();
  for (int waited = 0; users > 0 && waited < FREE_WAIT_MS; waited += CHECK_MS) {
    wait_ms(CHECK_MS);
    users = read_users();
  }
  return users == 0;
}

static int read_users(void) {
  char line[LINE_BYTES];
  return read_first_line(USERS_PATH, line, sizeof line) ? -1 : atoi(line);
}

static int reset_chip(const char *device_path) {
  static const unsigned char reset[] = {0x01, 0x03, 0x0c, 0x00};
  const int device = open(device_path, O_RDWR | O_NONBLOCK);
  if (device < 0) return -1;
  const int sent = write(device, reset, sizeof reset) == (ssize_t)sizeof reset;
  if (sent) read_answers(device);
  close(device);
  return sent ? 0 : -1;
}

static void read_answers(int device) {
  unsigned char answer[ANSWER_BYTES];
  for (int waited = 0; waited < CHIP_RESET_MS; waited += CHECK_MS) {
    for (int i = 0; i < ANSWERS_AT_ONCE && read(device, answer, sizeof answer) > 0; i++) continue;
    wait_ms(CHECK_MS);
  }
}

static int unload(void) {
  return bt_command_run((const char *const[]){RMMOD, "btusb", NULL}, COMMAND_LIMIT_MS);
}

static int load_again(const char *module_path) {
  for (int tries = 0; tries < LOAD_TRIES; tries++) {
    if (!bt_driver_load(module_path) || !access(LOADED_PATH, F_OK)) return 0;
    wait_ms(CHIP_RESET_MS);
  }
  return -1;
}

static int is_full_soon(void) {
  struct bt_driver_buffers now;
  for (int waited = 0; waited < COUNTERS_WAIT_MS; waited += CHECK_MS) {
    if (!read_buffers(&now) && is_full(&now)) return 1;
    wait_ms(CHECK_MS);
  }
  return 0;
}

static void put_mark(const char *path) {
  const int mark = open(path, O_WRONLY | O_CREAT, 0644);
  if (mark >= 0) close(mark);
}

static int read_first_line(const char *path, char *line, int size) {
  FILE *file = fopen(path, "r");
  if (!file) return -1;
  const int read = fgets(line, size, file) != NULL;
  fclose(file);
  if (read) line[strcspn(line, "\n")] = 0;
  return read ? 0 : -1;
}

static void wait_ms(int ms) {
  const struct timespec time = {ms / 1000, (long)(ms % 1000) * 1000000};
  nanosleep(&time, NULL);
}
