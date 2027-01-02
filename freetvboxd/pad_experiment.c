#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "bluetooth.h"
#include "bt_service.h"
#include "pad_experiment.h"

#define STEP_BYTES 16
#define WORD_BYTES 24
#define COMMAND_BYTES 80
#define SETTLE_MS 500
#define POLL_MS 250
#define SCAN_WAIT_MS 35000
#define PAIR_WAIT_MS 45000
#define STEPS_WAIT_MS 8000
#define FORGET_WAIT_MS 1500
#define WINDOW_SLACK_MS 3000
#define DEFAULT_REPORT_SECONDS 20
#define DEFAULT_COEXIST_SECONDS 60
#define DEFAULT_RECONNECT_SECONDS 60
#define LONGEST_SECONDS 300
#define STATUS_BYTES 4096
#define LOG_PATH "/tmp/sda1/freetvbox/freetvbox-bt.log"
#define LOG_TAIL_BYTES 24576
#define LOG_LINES 40
#define LINE_BYTES 400
#define USAGE "Use /experiment/bt-pad?step=status|scan[&mode=classic|ble|both]|" \
  "pair&address=AA:BB:CC:DD:EE:FF|reports[&seconds=N]|init[&pad=N][&via=set][&kind=switch]|" \
  "swap|lights[&pad=N][&player=N][&via=set][&kind=switch]|reconnect[&seconds=N]|coexist[&seconds=N]|" \
  "forget[&address=AA:BB:CC:DD:EE:FF]\n" \
  "Every step needs the file " BT_DATA_DIRECTORY "/" BT_PAD_FLAG_FILE ". Settings › Games › " \
  "Game pad pairs a pad without it.\n"

static int developer_file_present(void);
static void run_step(const char *command, int wait_ms, const char *busy_prefix, char *out,
  size_t size);
static void wait_while_result(const char *busy_prefix, int wait_ms);
static void read_status(char *out, size_t size);
static void append_log_tail(char *out, size_t size);
static int keep_line(const char *line);
static int read_number(const char *path, const char *name, int fallback);
static void read_text(const char *path, const char *name, char *out, size_t size);
static void sleep_ms(int ms);

void pad_experiment_run(const char *path, char *out, size_t size) {
  if (!developer_file_present()) {
    snprintf(out, size, "switch_off\n" USAGE);
    return;
  }
  char step[STEP_BYTES] = "";
  sscanf(path, "/experiment/bt-pad?step=%15[a-z]", step);
  char word[WORD_BYTES] = "";
  char command[COMMAND_BYTES];
  if (!strcmp(step, "status")) {
    run_step("pad-status", SETTLE_MS, "", out, size);
  } else if (!strcmp(step, "scan")) {
    read_text(path, "mode=", word, sizeof word);
    snprintf(command, sizeof command, "pad-scan %s", word);
    run_step(command, SCAN_WAIT_MS, "scanning", out, size);
  } else if (!strcmp(step, "pair")) {
    read_text(path, "address=", word, sizeof word);
    snprintf(command, sizeof command, "pad-pair %s", word);
    run_step(command, PAIR_WAIT_MS, "pairing", out, size);
  } else if (!strcmp(step, "reports")) {
    const int seconds = read_number(path, "seconds=", DEFAULT_REPORT_SECONDS);
    snprintf(command, sizeof command, "pad-reports %d", seconds);
    run_step(command, seconds * 1000 + WINDOW_SLACK_MS, "reports_running", out, size);
  } else if (!strcmp(step, "init")) {
    char kind[WORD_BYTES] = "";
    read_text(path, "via=", word, sizeof word);
    read_text(path, "kind=", kind, sizeof kind);
    snprintf(command, sizeof command, "pad-init pad=%d via=%s kind=%s",
      read_number(path, "pad=", 1), word, kind);
    run_step(command, STEPS_WAIT_MS, "init_running", out, size);
  } else if (!strcmp(step, "lights")) {
    const int player = read_number(path, "player=", 1);
    char kind[WORD_BYTES] = "";
    read_text(path, "via=", word, sizeof word);
    read_text(path, "kind=", kind, sizeof kind);
    snprintf(command, sizeof command, "pad-lights pad=%d player=%d via=%s kind=%s",
      read_number(path, "pad=", 1), player, word, kind);
    run_step(command, STEPS_WAIT_MS, "lights_running", out, size);
  } else if (!strcmp(step, "reconnect")) {
    const int seconds = read_number(path, "seconds=", DEFAULT_RECONNECT_SECONDS);
    snprintf(command, sizeof command, "pad-reconnect %d", seconds);
    run_step(command, seconds * 1000 + WINDOW_SLACK_MS, "waiting_for_pad", out, size);
  } else if (!strcmp(step, "coexist")) {
    const int seconds = read_number(path, "seconds=", DEFAULT_COEXIST_SECONDS);
    snprintf(command, sizeof command, "pad-coexist %d", seconds);
    run_step(command, seconds * 1000 + WINDOW_SLACK_MS, "coexist_running", out, size);
  } else if (!strcmp(step, "swap")) {
    run_step("pad-swap", SETTLE_MS, "", out, size);
  } else if (!strcmp(step, "forget")) {
    read_text(path, "address=", word, sizeof word);
    snprintf(command, sizeof command, "pad-forget %s", word);
    run_step(command, FORGET_WAIT_MS, "", out, size);
  } else {
    snprintf(out, size, USAGE);
  }
}

static int developer_file_present(void) {
  return access(BT_DATA_DIRECTORY "/" BT_PAD_FLAG_FILE, F_OK) == 0;
}

static void run_step(const char *command, int wait_ms, const char *busy_prefix, char *out,
  size_t size) {
  bluetooth_send_pad_command(command);
  sleep_ms(SETTLE_MS);
  if (*busy_prefix) wait_while_result(busy_prefix, wait_ms - SETTLE_MS);
  else sleep_ms(wait_ms - SETTLE_MS);
  read_status(out, size);
  append_log_tail(out, size);
}

static void wait_while_result(const char *busy_prefix, int wait_ms) {
  char status[STATUS_BYTES];
  const size_t prefix_length = strlen(busy_prefix);
  for (int waited = 0; waited < wait_ms; waited += POLL_MS) {
    read_status(status, sizeof status);
    const int busy = !strncmp(status, "result=", 7) &&
      !strncmp(status + 7, busy_prefix, prefix_length);
    if (!busy) return;
    sleep_ms(POLL_MS);
  }
}

static void read_status(char *out, size_t size) {
  char path[256];
  snprintf(path, sizeof path, "%s/%s", BT_RUN_DIRECTORY, BT_PAD_STATUS_FILE);
  FILE *file = fopen(path, "r");
  if (!file) {
    snprintf(out, size, "result=no_status_file errno=%d (freetvbox-bt is older than this "
      "freetvboxd, or not running)\n", errno);
    return;
  }
  const size_t got = fread(out, 1, size - 1, file);
  out[got] = 0;
  fclose(file);
}

static void append_log_tail(char *out, size_t size) {
  FILE *file = fopen(LOG_PATH, "r");
  if (!file) return;
  static char tail[LOG_TAIL_BYTES + 1];
  fseek(file, 0, SEEK_END);
  const long end = ftell(file);
  fseek(file, end > LOG_TAIL_BYTES ? end - LOG_TAIL_BYTES : 0, SEEK_SET);
  const size_t got = fread(tail, 1, LOG_TAIL_BYTES, file);
  fclose(file);
  tail[got] = 0;
  const char *lines[LOG_LINES];
  int count = 0;
  char *saved = NULL;
  for (char *line = strtok_r(tail, "\n", &saved); line; line = strtok_r(NULL, "\n", &saved)) {
    if (!keep_line(line)) continue;
    if (count == LOG_LINES) {
      memmove(lines, lines + 1, sizeof lines[0] * (LOG_LINES - 1));
      count--;
    }
    lines[count++] = line;
  }
  size_t used = strlen(out);
  used += (size_t)snprintf(out + used, used < size ? size - used : 0, "log (last %d lines):\n",
    count);
  for (int i = 0; i < count && used < size; i++) {
    used += (size_t)snprintf(out + used, size - used, "%.*s\n", LINE_BYTES, lines[i]);
  }
}

static int keep_line(const char *line) {
  if (strstr(line, " PAD_RATE ")) return 0;
  return strstr(line, " PAD_") || strstr(line, "COEXIST_") || strstr(line, "OTHER_LINK") ||
    strstr(line, "REPORT_DROPPED") || strstr(line, " VOICE_START") || strstr(line, " LINK_");
}

static int read_number(const char *path, const char *name, int fallback) {
  char text[16] = "";
  read_text(path, name, text, sizeof text);
  const int value = text[0] ? atoi(text) : fallback;
  return value < 1 || value > LONGEST_SECONDS ? fallback : value;
}

static void read_text(const char *path, const char *name, char *out, size_t size) {
  const char *start = strstr(path, name);
  if (!start) return;
  start += strlen(name);
  size_t length = strcspn(start, "& \r\n");
  if (length >= size) length = size - 1;
  memcpy(out, start, length);
  out[length] = 0;
}

static void sleep_ms(int ms) {
  if (ms <= 0) return;
  struct timespec wait = {ms / 1000, (long)(ms % 1000) * 1000000};
  while (nanosleep(&wait, &wait) && errno == EINTR) {}
}
