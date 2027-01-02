#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "bt_bsa.h"
#include "bt_command.h"

static FILE *box_fopen(const char *path, const char *mode);
static int box_open(const char *path, int flags, ...);
static ssize_t box_write(int file, const void *bytes, size_t size);
static int box_access(const char *path, int mode);
static ssize_t box_read(int file, void *bytes, size_t size);
static int box_system(const char *command);
static int box_usleep(useconds_t time);
static int box_nanosleep(const struct timespec *time, struct timespec *left);
static pid_t box_fork(void);
static pid_t box_waitpid(pid_t pid, int *status, int options);
static int box_chmod(const char *path, mode_t mode);
static int box_kill(pid_t pid, int signal);
static ssize_t box_readlink(const char *path, char *out, size_t size);

#define fopen box_fopen
#define open(...) box_open(__VA_ARGS__)
#define write box_write
#define access box_access
#define read(...) box_read(__VA_ARGS__)
#define nanosleep box_nanosleep
#define usleep box_usleep
#define system box_system
#define fork box_fork
#define waitpid box_waitpid
#define chmod box_chmod
#define kill box_kill
#define readlink box_readlink
#include "../bt_driver.c"
#undef LINE_BYTES
#include "../bt_service.c"
#undef fopen
#undef open
#undef write
#undef access
#undef read
#undef nanosleep
#undef usleep
#undef system
#undef fork
#undef waitpid
#undef chmod
#undef kill
#undef readlink

int bsa_sizes_fit(enum bsa_part part) { return part >= BSA_PART_CORE; }
#include "fake_bsa.h"

#define DATA_TOTAL 12
#define EVENT_TOTAL 8
#define SERVER 4242
#define TEXT_BYTES 512

#define AWAY_MARK "build/tests/driver-away"

enum fault {
  NO_FAULT, NO_RESET, NO_UNLOAD, UNLOAD_HANGS, UNLOAD_ENDS_LATER, NO_LOAD, NO_LOAD_ONCE, LOAD_HANGS,
  LOADED_BY_ANOTHER, NO_FILE, NO_CHIP_ONCE, NO_CHIP,
};

static struct {
  int loaded;
  int server_runs;
  int links_send;
  int data_free;
  int data_waiting;
  int events_free;
  int events_waiting;
  int data_held_after_load;
  int unloads;
  int loads;
  int resets;
  int opened_by_us;
  int device_file;
  int answers;
  int busy_ms;
  int half_unloaded;
  int no_chip;
  int file_there;
  long long file_changes_at;
  int file_delay_ms;
  int made_by_hand;
  int loaded_over_old_file;
  int stopped;
  long long clock_ms;
  const char *version;
  const char *left_out;
  enum fault fault;
} box;
static int failures;
static uint8_t reset_seen[4];

static void test_first_start(void);
static void test_idle_restart(void);
static void test_pad_plays_during_the_restart(void);
static void test_lost_buffers_come_back(void);
static void test_enough_buffers_are_left_alone(void);
static void test_small_losses_add_up(void);
static void test_old_server_is_stopped_first(void);
static void test_driver_that_finds_no_chip(void);
static void test_device_file_that_changes_late(void);
static void test_lost_events_come_back(void);
static void test_result_of_a_load(void);
static void test_other_boxes_are_left_alone(void);
static void test_failures_change_nothing_more(void);
static void test_failed_reset_costs_no_buffers(void);
static void test_server_that_ends_slowly(void);
static void test_driver_away_starts_again(void);
static void test_program_ends_when_the_driver_is_away(void);
static void test_kill_while_the_driver_is_away(void);
static void test_two_starts_in_quick_succession(void);
static void test_other_failures_do_not_start_again(void);
static void begin(void);
static void server_dies(void);
static void traffic(int data, int events);
static int pad_is_heard(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_first_start();
  test_idle_restart();
  test_pad_plays_during_the_restart();
  test_lost_buffers_come_back();
  test_enough_buffers_are_left_alone();
  test_small_losses_add_up();
  test_old_server_is_stopped_first();
  test_driver_that_finds_no_chip();
  test_device_file_that_changes_late();
  test_lost_events_come_back();
  test_result_of_a_load();
  test_other_boxes_are_left_alone();
  test_failures_change_nothing_more();
  test_failed_reset_costs_no_buffers();
  test_server_that_ends_slowly();
  test_driver_away_starts_again();
  test_program_ends_when_the_driver_is_away();
  test_kill_while_the_driver_is_away();
  test_two_starts_in_quick_succession();
  test_other_failures_do_not_start_again();
  if (failures) {
    printf("bt_restart_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("bt_restart_test: all passed\n");
  return 0;
}

static void test_first_start(void) {
  const char *test = "first start";
  begin();
  expect(!start_bluetooth() && pad_is_heard(), test, "data arrives");
  expect(!box.unloads && !box.loads && !box.resets && !box.opened_by_us, test,
    "the driver is left alone");
  begin();
  box.loaded = 0;
  expect(!start_bluetooth() && box.loads == 1 && !box.unloads, test, "a missing driver is loaded");
}

static void test_idle_restart(void) {
  const char *test = "idle restart";
  begin();
  start_bluetooth();
  for (int i = 0; i < 5; i++) {
    server_dies();
    start_bluetooth();
  }
  expect(pad_is_heard() && !box.unloads && !box.resets, test, "nothing is renewed");
}

static void test_pad_plays_during_the_restart(void) {
  const char *test = "a pad plays during the restart";
  begin();
  start_bluetooth();
  for (int i = 0; i < 3; i++) {
    box.links_send = 1;
    server_dies();
    traffic(400, 0);
    expect(!box.data_free, test, "its reports fill every buffer");
    expect(!start_bluetooth(), test, "Bluetooth starts");
    expect(pad_is_heard(), test, "data arrives again");
    expect(box.data_free == DATA_TOTAL && box.events_free == EVENT_TOTAL, test, "all buffers back");
  }
}

static void test_lost_buffers_come_back(void) {
  const char *test = "buffers lost before this version";
  begin();
  box.data_free = 0;
  expect(!start_bluetooth() && pad_is_heard(), test, "data arrives");
  begin();
  box.data_free = 5;
  start_bluetooth();
  expect(box.data_free == DATA_TOTAL, test, "some lost buffers also come back");
}

static void test_enough_buffers_are_left_alone(void) {
  const char *test = "enough buffers";
  begin();
  box.data_free = 7;
  box.events_free = 5;
  expect(!start_bluetooth() && pad_is_heard() && !box.unloads && !box.resets && !box.opened_by_us,
    test, "a driver that still works is left alone");
  begin();
  box.data_free = 6;
  expect(!start_bluetooth() && box.unloads == 1, test, "half of the data buffers is too few");
  begin();
  box.events_free = 4;
  expect(!start_bluetooth() && box.unloads == 1, test, "half of the event buffers is too few");
}

static void test_small_losses_add_up(void) {
  const char *test = "a small loss at each restart";
  begin();
  start_bluetooth();
  for (int i = 0; i < 60; i++) {
    server_dies();
    traffic(i % 3, 1);
    expect(!start_bluetooth() && pad_is_heard(), test, "Bluetooth works after each restart");
    expect(box.data_free >= 7 && box.events_free >= 5, test, "buffers stay in reserve");
  }
  expect(box.unloads >= 10 && box.unloads <= 20, test, "most restarts leave the driver alone");
}

static void test_old_server_is_stopped_first(void) {
  const char *test = "a server that still runs";
  begin();
  box.data_free = 0;
  box.server_runs = 1;
  expect(!start_bluetooth() && box.stopped == 1, test, "it is stopped");
  expect(box.unloads == 1 && pad_is_heard(), test, "then the driver is loaded again");
}

static void test_driver_that_finds_no_chip(void) {
  const char *test = "a driver that finds no chip";
  begin();
  box.data_free = 0;
  box.fault = NO_CHIP_ONCE;
  expect(start_bluetooth() && box.loaded && driver_is_away(), test,
    "the program ends, so that the watchdog starts it again");
  expect(!start_bluetooth() && box.unloads == 2 && pad_is_heard(), test, "the next start works");
  begin();
  box.data_free = 0;
  box.fault = NO_CHIP;
  for (int i = 0; i < 4; i++) expect(start_bluetooth() && driver_is_away(), test, "it goes on");
  box.fault = NO_FAULT;
  expect(!start_bluetooth() && pad_is_heard(), test, "a late chip is found");
  begin();
  box.no_chip = 1;
  box.file_there = 0;
  expect(start_bluetooth() && !box.unloads && !driver_is_away(), test,
    "a box that never had a chip is left alone");
}

static void test_device_file_that_changes_late(void) {
  const char *test = "a device file that changes late";
  begin();
  box.data_free = 0;
  box.file_delay_ms = 800;
  expect(!start_bluetooth() && box.unloads == 1 && pad_is_heard(), test, "data arrives");
  expect(!box.loaded_over_old_file && !box.made_by_hand, test, "each change is waited for");
  begin();
  box.data_free = 0;
  box.file_delay_ms = 1000000;
  expect(!start_bluetooth() && box.clock_ms < 10000, test, "a file that never changes is no end");
}

static void test_lost_events_come_back(void) {
  begin();
  box.events_free = 4;
  start_bluetooth();
  expect(box.events_free == EVENT_TOTAL, "events", "their buffers come back");
}

static void test_result_of_a_load(void) {
  static const struct {
    int held;
    int counters_gone;
    const char *result;
  } loads[] = {
    {0, 0, "renewed"}, {2, 0, "renewed_enough"}, {5, 0, "renewed_enough"}, {6, 0, "still_short"},
    {0, 1, "still_short"},
  };
  const struct bt_driver_paths paths = {BT_SHARE "/btusb.ko", DEVICE_PATH, AWAY_MARK};
  for (size_t i = 0; i < sizeof loads / sizeof loads[0]; i++) {
    begin();
    box.data_free = 0;
    box.data_held_after_load = loads[i].held;
    if (loads[i].counters_gone) box.fault = NO_CHIP;
    struct bt_driver_buffers before;
    const char *result = bt_driver_result_name(bt_driver_renew(&paths, &before));
    expect(!strcmp(result, loads[i].result) && !before.data, "the word after a load",
      loads[i].result);
  }
}

static void test_other_boxes_are_left_alone(void) {
  const char *test = "other boxes";
  static const char *const left_out[] = {
    "version", "acl_rx_submit_ok", "acl_rx_complete", "event_submit_ok", "event_complete", "stats",
    "refcnt",
  };
  for (size_t i = 0; i < sizeof left_out / sizeof left_out[0]; i++) {
    begin();
    box.data_free = 0;
    box.left_out = left_out[i];
    expect(!start_bluetooth(), test, "Bluetooth starts as before");
    expect(!box.unloads && !box.resets && !box.opened_by_us, test, left_out[i]);
  }
  begin();
  box.data_free = 0;
  box.version = "version : BSA0107_00.00.00\n";
  expect(!start_bluetooth() && !box.unloads && !box.resets, test, "another driver version");
  begin();
  box.data_free = 0;
  box.server_runs = 1;
  struct bt_driver_buffers before;
  const struct bt_driver_paths paths = {BT_SHARE "/btusb.ko", DEVICE_PATH, AWAY_MARK};
  expect(bt_driver_renew(&paths, &before) == BT_DRIVER_IN_USE && !box.resets && !box.unloads &&
    box.clock_ms <= 3000, test, "a driver that another program uses");
}

static void test_failures_change_nothing_more(void) {
  const char *test = "failures";
  static const enum fault faults[] = {
    NO_FILE, NO_RESET, NO_UNLOAD, NO_LOAD_ONCE, LOADED_BY_ANOTHER,
  };
  for (size_t i = 0; i < sizeof faults / sizeof faults[0]; i++) {
    begin();
    box.data_free = 0;
    box.fault = faults[i];
    const int unloads = faults[i] == NO_LOAD_ONCE || faults[i] == LOADED_BY_ANOTHER;
    expect(!start_bluetooth() && box.loaded, test, "the driver is there and Bluetooth starts");
    expect(box.unloads == unloads, test, "no unload after a failed step");
    expect(pad_is_heard() == unloads, test, "data arrives if the driver was loaded again");
    expect(driver_is_away() == unloads, test, "only an unload leaves the mark for the good start");
  }
}

static void test_failed_reset_costs_no_buffers(void) {
  const char *test = "an unload that fails at each start";
  begin();
  box.data_free = 6;
  box.fault = NO_UNLOAD;
  for (int i = 0; i < 20; i++) {
    expect(!start_bluetooth(), test, "Bluetooth starts");
    server_dies();
  }
  expect(box.resets == 20 && box.data_free == 6 && box.events_free == EVENT_TOTAL, test,
    "the answer of the chip gives its buffer back");
}

static void test_server_that_ends_slowly(void) {
  const char *test = "a server that ends slowly";
  begin();
  box.data_free = 0;
  box.busy_ms = 1500;
  expect(!start_bluetooth() && box.unloads == 1 && pad_is_heard(), test, "the repair waits for it");
}

static void test_driver_away_starts_again(void) {
  const char *test = "a driver that is away";
  static const enum fault faults[] = {NO_LOAD, LOAD_HANGS, UNLOAD_HANGS, UNLOAD_ENDS_LATER};
  for (size_t i = 0; i < sizeof faults / sizeof faults[0]; i++) {
    begin();
    box.data_free = 0;
    box.fault = faults[i];
    expect(start_bluetooth(), test, "Bluetooth does not start");
    expect(box.clock_ms <= 60000, test, "the start ends in a minute");
    expect(driver_is_away(), test, "the program ends, so that the watchdog starts it again");
    expect(start_bluetooth() && driver_is_away(), test, "also at the next start");
    if (faults[i] == UNLOAD_ENDS_LATER) box.loaded = 0;
    if (faults[i] == UNLOAD_HANGS) continue;
    box.fault = NO_FAULT;
    expect(!start_bluetooth() && pad_is_heard(), test, "a later start loads it");
    forget_driver_was_away();
  }
}

static void test_program_ends_when_the_driver_is_away(void) {
  char *arguments[] = {"freetvbox-bt", NULL};
  begin();
  setenv("FREETVBOX_BT_RUN", "build/tests", 1);
  setenv("FREETVBOX_BT_DATA", "build/tests", 1);
  box.data_free = 0;
  box.fault = NO_LOAD;
  alarm(30);
  expect(bt_service_main(1, arguments) == 3, "a driver that is away", "the program ends with 3");
  alarm(0);
}

static void test_kill_while_the_driver_is_away(void) {
  const char *test = "a kill between the unload and the load";
  begin();
  box.loaded = 0;
  put_mark(AWAY_MARK);
  expect(!start_bluetooth() && box.loads == 1 && pad_is_heard(), test, "the next start loads it");
  server_dies();
  expect(!start_bluetooth() && !driver_is_away(), test, "the start after it removes the mark");
}

static void test_two_starts_in_quick_succession(void) {
  const char *test = "two starts in quick succession";
  begin();
  start_bluetooth();
  box.links_send = 1;
  server_dies();
  traffic(400, 0);
  expect(!start_bluetooth() && box.unloads == 1, test, "the first one loads the driver again");
  server_dies();
  expect(!start_bluetooth() && box.unloads == 1 && box.resets == 1, test,
    "the second one leaves it alone");
  expect(pad_is_heard(), test, "data arrives");
}

static void test_other_failures_do_not_start_again(void) {
  const char *test = "a box with no driver";
  begin();
  box.loaded = 0;
  box.file_there = 0;
  box.fault = NO_LOAD;
  expect(start_bluetooth() && !driver_is_away(), test, "the program stays and reports unavailable");
}

static void begin(void) {
  memset(&fake, 0, sizeof fake);
  memset(&box, 0, sizeof box);
  box.loaded = 1;
  box.data_free = DATA_TOTAL;
  box.events_free = EVENT_TOTAL;
  box.version = "version : BSA0106_01.52.00\n";
  box.device_file = -1;
  box.file_there = 1;
  unlink(AWAY_MARK);
  snprintf(run_directory, sizeof run_directory, "build/tests");
  snprintf(data_directory, sizeof data_directory, "build/tests");
}

static void server_dies(void) {
  box.server_runs = 0;
}

static int device_file_is_there(void) {
  if (box.file_changes_at && box.clock_ms >= box.file_changes_at) {
    box.file_there = box.loaded && !box.half_unloaded && !box.no_chip;
    box.file_changes_at = 0;
  }
  return box.file_there;
}

static void device_file_changes(void) {
  box.file_changes_at = box.clock_ms + box.file_delay_ms;
  if (!box.file_delay_ms) box.file_there = box.loaded && !box.half_unloaded && !box.no_chip;
}

static void traffic(int data, int events) {
  const int data_taken = data < box.data_free ? data : box.data_free;
  const int events_taken = events < box.events_free ? events : box.events_free;
  if (box.server_runs) return;
  box.data_free -= data_taken;
  box.data_waiting += data_taken;
  box.events_free -= events_taken;
  box.events_waiting += events_taken;
}

static int pad_is_heard(void) {
  static const uint8_t remote[BT_ADDRESS_BYTES] = {0xbc, 0x6d, 0x05, 0x2e, 0xdd, 0x52};
  bt.paired = 1;
  bt.connected = 0;
  memcpy(bt.bond.address, remote, sizeof remote);
  const int data_arrives = box.loaded && box.server_runs && box.data_free > 0;
  if (!data_arrives) return 0;
  const uint8_t handle = fake_link_opens(remote);
  const int heard = bt.connected;
  fake_link_closes(handle);
  return heard;
}

static void device_opens(void) {
  box.data_waiting = 0;
  box.events_waiting = 0;
}

static FILE *box_fopen(const char *path, const char *mode) {
  if (!strcmp(path, "/proc/4242/comm")) {
    if (!box.server_runs) return NULL;
    FILE *name = tmpfile();
    fputs("bsa_server\n", name);
    rewind(name);
    return name;
  }
  const int version = !strcmp(path, "/proc/driver/btusb/version");
  const int counters = !strcmp(path, "/proc/driver/btusb/btusb0/stats");
  const int users = !strcmp(path, "/sys/module/btusb/refcnt");
  if (!version && !counters && !users) return fopen(path, mode);
  const char *left_out = box.left_out ? box.left_out : "nothing";
  if (counters && (box.no_chip || box.half_unloaded)) return NULL;
  if (!box.loaded || !strcmp(strrchr(path, '/') + 1, left_out)) return NULL;
  FILE *file = tmpfile();
  if (version) fputs(box.version, file);
  if (users) fprintf(file, "%d\n", box.server_runs || box.clock_ms < box.busy_ms);
  if (counters) {
    const struct { const char *name; int value; } lines[] = {
      {"urb_submit_ok", 325482}, {"acl_rx_submit_ok", 321520},
      {"acl_rx_submit_err", 0}, {"acl_rx_complete", 321520 - box.data_free},
      {"acl_rx_complete_err", 0}, {"event_submit_ok", 2526},
      {"event_complete", 2526 - box.events_free}, {"event_complete_err", 0},
    };
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++) {
      if (strcmp(lines[i].name, left_out)) fprintf(file, "%s = %d\n", lines[i].name, lines[i].value);
    }
  }
  rewind(file);
  return file;
}

static int box_open(const char *path, int flags, ...) {
  if (strcmp(path, DEVICE_PATH)) return open(path, flags, 0644);
  if (!box.loaded || box.fault == NO_RESET || !(flags & O_NONBLOCK)) return -1;
  box.opened_by_us++;
  device_opens();
  return box.device_file = open("/dev/null", O_RDWR);
}

static ssize_t box_read(int file, void *bytes, size_t size) {
  if (file != box.device_file) return read(file, bytes, size);
  if (box.events_waiting) {
    box.events_waiting--;
    box.events_free++;
    return 7;
  }
  if (!box.data_waiting) return -1;
  box.data_waiting--;
  box.data_free++;
  return 9;
}

static int box_nanosleep(const struct timespec *time, struct timespec *left) {
  (void)left;
  box.clock_ms += time->tv_sec * 1000 + time->tv_nsec / 1000000;
  return 0;
}

static ssize_t box_write(int file, const void *bytes, size_t size) {
  static const uint8_t reset[] = {0x01, 0x03, 0x0c, 0x00};
  if (size == sizeof reset) {
    memcpy(reset_seen, bytes, size);
    if (!memcmp(reset_seen, reset, sizeof reset)) {
      box.resets++;
      box.links_send = 0;
      traffic(0, 1);
    }
  }
  return write(file, bytes, size);
}

static int box_access(const char *path, int mode) {
  if (!strcmp(path, "/sys/module/btusb")) return box.loaded ? 0 : -1;
  if (!strcmp(path, BT_SHARE "/btusb.ko")) return box.fault == NO_FILE ? -1 : 0;
  if (!strcmp(path, "/sys/module/bthid")) return 0;
  if (!strcmp(path, DEVICE_PATH)) return device_file_is_there() ? 0 : -1;
  return access(path, mode);
}

static int box_usleep(useconds_t time) {
  box.clock_ms += time / 1000;
  return 0;
}

static int box_system(const char *command) {
  if (strcmp(command, "mknod /dev/btusb0 c 180 194")) return 1;
  box.made_by_hand++;
  if (!box.loaded || box.half_unloaded || box.no_chip) return 1;
  box.file_there = 1;
  return 0;
}

int bt_command_run(const char *const arguments[], int limit_ms) {
  if (!strcmp(arguments[0], "/sbin/rmmod")) {
    if (box.server_runs || box.fault == NO_UNLOAD || strcmp(arguments[1], "btusb")) return 1;
    box.unloads++;
    if (box.fault == UNLOAD_HANGS || box.fault == UNLOAD_ENDS_LATER) {
      box.half_unloaded = 1;
      device_file_changes();
      box.clock_ms += limit_ms;
      return BT_COMMAND_LATE;
    }
    box.loaded = 0;
    box.no_chip = 0;
    device_file_changes();
    return 0;
  }
  if (strcmp(arguments[0], "/sbin/insmod") || strcmp(arguments[1], BT_SHARE "/btusb.ko")) return 1;
  box.loads++;
  if (box.fault == LOAD_HANGS) {
    box.clock_ms += limit_ms;
    return BT_COMMAND_LATE;
  }
  if (box.fault == NO_LOAD || (box.fault == NO_LOAD_ONCE && box.loads == 1)) return 1;
  box.loaded_over_old_file |= device_file_is_there();
  box.no_chip = box.fault == NO_CHIP || (box.fault == NO_CHIP_ONCE && box.loads == 1);
  box.loaded = 1;
  box.half_unloaded = 0;
  device_file_changes();
  box.data_free = DATA_TOTAL;
  box.events_free = EVENT_TOTAL;
  if (box.links_send) traffic(400, 0);
  traffic(box.data_held_after_load, 0);
  return box.fault == LOADED_BY_ANOTHER;
}

static pid_t box_fork(void) {
  if (box.links_send) traffic(400, 0);
  device_opens();
  box.server_runs = 1;
  box.links_send = 0;
  return SERVER;
}

static pid_t box_waitpid(pid_t pid, int *status, int options) {
  (void)pid;
  (void)status;
  (void)options;
  return 0;
}

static int box_kill(pid_t pid, int signal) {
  if (pid != SERVER || !box.server_runs) return -1;
  if (signal) {
    box.server_runs = 0;
    box.stopped++;
  }
  return 0;
}

static ssize_t box_readlink(const char *path, char *out, size_t size) {
  char own[PATH_MAX];
  if (strcmp(path, "/proc/4242/cwd") || !realpath("build/tests", own)) return -1;
  snprintf(out, size, "%s", own);
  return (ssize_t)strlen(out);
}

static int box_chmod(const char *path, mode_t mode) {
  (void)path;
  (void)mode;
  return 0;
}

void bt_audio_init(const char *run, const char *data) {
  (void)run;
  (void)data;
}

int bt_audio_is_command(const char *command) {
  return !strncmp(command, "audio-", 6);
}

void bt_audio_command(const char *command, int ready) {
  (void)command;
  (void)ready;
}

int bt_audio_owns_address(const uint8_t address[BT_ADDRESS_BYTES]) {
  return !address;
}

uint8_t UIPC_Open(uint8_t channel, bsa_report_fn *callback) {
  (void)channel;
  return callback != NULL;
}

void GKI_freebuf(void *buffer) {
  (void)buffer;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL bt_restart_test %s: %s\n", test, what);
  failures++;
}
