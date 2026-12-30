#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "link_resets.h"
#include "recording_state.h"
#include "saved_clock.h"
#include "sensor_readings.h"
#include "sensors.h"
#include "chip_watchdog.h"
#include "temperature_history.h"
#include "tv_cec.h"
#include "tvh.h"

#define SMARTCTL "/home/hybroad/bin/smartctl -i -H -A /dev/sda 2>/dev/null"
#define KERNEL_LOG "/dev/kmsg"
#define LINK_RESETS_FILE "/tmp/freetvbox-link-resets"
#define SMART_OUTPUT_LIMIT 16384
#define LOOP_SECONDS 10
#define LIBRARY_EVERY_LOOPS 6
#define SMART_EVERY_SECONDS 3600
#define SIGNAL_SCALE 10
#define FINISHED_PATH "/api/dvr/entry/grid_finished?limit=500"
#define LATEST_EVENT_PATH "/api/epg/events/grid?limit=1&sort=stop&dir=DESC"
#define EARLIEST_TRUSTED_TIME 1700000000
#define FIRST_SMART_UPTIME_SECONDS 60
#define BOX_TEMPERATURE_EVERY_LOOPS 60

int yhw_vout_getHdmiConnectStatus(int *connected, int *powered);
int yhw_vout_getHdmiVendorInfo(char *maker_code, char *monitor_name);
int yhw_vout_getTVSystem(int *hd_system, int *sd_system);
int yhw_vout_getDisplaySizeByTVSystem(int system, int *width, int *height);
int yhw_board_get_CPUTemperature(int *temperature);

static struct ui_sensors published;
static pthread_mutex_t sensors_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t temperature_lock = PTHREAD_MUTEX_INITIALIZER;
static sensors_read_signal_fn signal_reader;
static int display_present;
static int check_wanted;

static void *sensors_thread(void *argument);
static void finish_check(void);
static void wait_for_next_loop(void);
static void read_signal(struct ui_sensors *sensors);
static void read_library(struct ui_sensors *sensors);
static int deleted_in(const cJSON *finished);
static void read_disk_when_due(struct ui_sensors *sensors, long *next_smart, long *first_link_errors);
static void read_disk(struct ui_sensors *sensors, long *first_link_errors);
static void read_link_resets(struct ui_sensors *sensors);
static char *run_smartctl(void);
static void read_tv(struct ui_sensors *sensors);
static void read_tv_name(struct ui_sensors *sensors);
static void read_picture_lines(struct ui_sensors *sensors);
static void read_box_temperature(struct ui_sensors *sensors);
static int read_raw_temperature(int *raw);
static void record_temperature(struct ui_sensors *sensors, enum temperature_source source,
  int celsius);
static void summarise_temperatures(struct ui_sensors *sensors);
static int clock_trusted(void);
static void publish(const struct ui_sensors *sensors);
static long monotonic_seconds(void);
static int clamp_percent(int value);

int sensors_start(sensors_read_signal_fn read_signal_fn, int has_display) {
  signal_reader = read_signal_fn;
  display_present = has_display;
  pthread_t thread;
  if (pthread_create(&thread, NULL, sensors_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

void sensors_copy(struct ui_sensors *sensors) {
  pthread_mutex_lock(&sensors_lock);
  *sensors = published;
  pthread_mutex_unlock(&sensors_lock);
  sensors->uptime_seconds = monotonic_seconds();
  sensors->restarted_after_freezing = chip_watchdog_restarted_after_freezing();
}

int sensors_box_celsius_now(void) {
  int raw = 0;
  return read_raw_temperature(&raw) == 0 ? box_celsius_of(raw) : 0;
}

void sensors_check_now(void) {
  pthread_mutex_lock(&sensors_lock);
  check_wanted = 1;
  pthread_mutex_unlock(&sensors_lock);
}

int sensors_checking(void) {
  pthread_mutex_lock(&sensors_lock);
  const int checking = check_wanted;
  pthread_mutex_unlock(&sensors_lock);
  return checking;
}

void sensors_describe_json(char *out, size_t size) {
  struct ui_sensors sensors;
  sensors_copy(&sensors);
  sensors_json_of(&sensors, out, size);
}

static void *sensors_thread(void *argument) {
  (void)argument;
  struct ui_sensors sensors = {0};
  long next_smart = FIRST_SMART_UPTIME_SECONDS;
  long first_link_errors = -1;
  for (unsigned loop = 0;; loop++) {
    const int checking = sensors_checking();
    if (checking) next_smart = 0;
    read_signal(&sensors);
    if (checking || loop % LIBRARY_EVERY_LOOPS == 0) {
      read_library(&sensors);
      summarise_temperatures(&sensors);
    }
    read_disk_when_due(&sensors, &next_smart, &first_link_errors);
    read_link_resets(&sensors);
    if (display_present) {
      read_tv(&sensors);
      read_box_temperature(&sensors);
      if (loop % BOX_TEMPERATURE_EVERY_LOOPS == 0 && sensors.box_celsius > 0) {
        record_temperature(&sensors, TEMPERATURE_BOX, sensors.box_celsius);
      }
      tv_cec_copy_reply(&sensors.cec_reply, sensors.cec_name, sizeof sensors.cec_name);
      sensors.cec_down_seconds = tv_cec_down_seconds();
    }
    publish(&sensors);
    if (checking) finish_check();
    wait_for_next_loop();
  }
  return NULL;
}

static void finish_check(void) {
  pthread_mutex_lock(&sensors_lock);
  check_wanted = 0;
  pthread_mutex_unlock(&sensors_lock);
}

static void wait_for_next_loop(void) {
  for (int waited = 0; waited < LOOP_SECONDS && !sensors_checking(); waited++) sleep(1);
}

static void read_signal(struct ui_sensors *sensors) {
  if (!signal_reader) return;
  int strength[UI_TUNERS] = {0};
  int quality[UI_TUNERS] = {0};
  signal_reader(strength, quality, UI_TUNERS);
  for (int i = 0; i < UI_TUNERS; i++) {
    sensors->signal_percent[i] = clamp_percent(strength[i] / SIGNAL_SCALE);
    sensors->quality_percent[i] = clamp_percent(quality[i] / SIGNAL_SCALE);
  }
  sensors->signal_read = 1;
}

static void read_library(struct ui_sensors *sensors) {
  cJSON *finished = tvh_get_json(FINISHED_PATH);
  if (finished) {
    const struct recording_rate rate = recording_rate_of(finished);
    sensors->recording_gb_per_hour = rate.gb_per_hour;
    sensors->recording_count = rate.count - deleted_in(finished);
    cJSON_Delete(finished);
  }
  const time_t now = time(NULL);
  if (now < EARLIEST_TRUSTED_TIME || !saved_clock_set()) return;
  cJSON *latest = tvh_get_json(LATEST_EVENT_PATH);
  if (!latest) return;
  const cJSON *count = cJSON_GetObjectItemCaseSensitive(latest, "totalCount");
  sensors->guide_programmes = cJSON_IsNumber(count) ? count->valueint : 0;
  sensors->guide_days = guide_days_ahead(latest, (double)now);
  cJSON_Delete(latest);
}

static int deleted_in(const cJSON *finished) {
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, cJSON_GetObjectItem(finished, "entries")) {
    count += recording_state_gone(tvh_string(entry, "uuid"));
  }
  return count;
}

static void read_disk_when_due(struct ui_sensors *sensors, long *next_smart, long *first_link_errors) {
  const long now = monotonic_seconds();
  if (now < *next_smart) return;
  *next_smart = now + SMART_EVERY_SECONDS;
  read_disk(sensors, first_link_errors);
}

static void read_disk(struct ui_sensors *sensors, long *first_link_errors) {
  char *output = run_smartctl();
  struct smart_report report;
  const int problem = smart_parse(output, &report);
  free(output);
  if (problem) {
    if (!sensors->disk_checked) sensors->disk_checked = -1;
    printf("FREETVBOXD SENSORS SMART UNAVAILABLE\n");
    return;
  }
  if (*first_link_errors < 0) *first_link_errors = report.link_errors;
  sensors->disk_checked = 1;
  sensors->disk_passed = report.passed;
  sensors->disk_hours = report.hours;
  sensors->disk_starts = report.power_cycles;
  sensors->disk_worn_sectors = report.reallocated + report.pending;
  sensors->disk_new_link_errors = report.link_errors - *first_link_errors;
  sensors->disk_celsius = report.celsius;
  if (report.celsius > 0) record_temperature(sensors, TEMPERATURE_DISK, report.celsius);
  snprintf(sensors->disk_model, sizeof sensors->disk_model, "%s", report.model);
  printf("FREETVBOXD SENSORS SMART PASSED=%d HOURS=%ld CYCLES=%ld REALLOCATED=%ld PENDING=%ld "
    "LINK_ERRORS=%ld CELSIUS=%d\n", report.passed, report.hours, report.power_cycles,
    report.reallocated, report.pending, report.link_errors, report.celsius);
}

static void read_link_resets(struct ui_sensors *sensors) {
  static struct link_resets resets;
  static int kernel_log = -1;
  if (kernel_log < 0) {
    link_resets_load(&resets, LINK_RESETS_FILE);
    kernel_log = open(KERNEL_LOG, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  }
  if (kernel_log < 0) return;
  const int64_t read_before = resets.next_record;
  const int added = link_resets_read(&resets, kernel_log);
  sensors->disk_link_resets = resets.count;
  if (resets.next_record != read_before) link_resets_save(&resets, LINK_RESETS_FILE);
  if (added) {
    printf("FREETVBOXD SENSORS DISK LINK_RESETS ADDED=%d TOTAL=%ld UPTIME=%ld\n", added,
      resets.count, monotonic_seconds());
  }
}

static char *run_smartctl(void) {
  FILE *pipe = popen(SMARTCTL, "r");
  if (!pipe) return NULL;
  char *output = calloc(1, SMART_OUTPUT_LIMIT);
  size_t used = 0;
  while (output && used + 1 < SMART_OUTPUT_LIMIT) {
    const size_t got = fread(output + used, 1, SMART_OUTPUT_LIMIT - 1 - used, pipe);
    if (got == 0) break;
    used += got;
  }
  pclose(pipe);
  return output;
}

static void read_tv(struct ui_sensors *sensors) {
  int connected = 0;
  int powered = 0;
  if (yhw_vout_getHdmiConnectStatus(&connected, &powered) != 0) return;
  sensors->tv_connected = connected ? 1 : -1;
  if (connected) {
    read_tv_name(sensors);
    read_picture_lines(sensors);
    return;
  }
  sensors->tv_name[0] = 0;
  sensors->tv_model[0] = 0;
}

static void read_tv_name(struct ui_sensors *sensors) {
  static char logged_model[sizeof sensors->tv_model];
  static int logged_rc = -1;
  char maker_code[4] = {0};
  char monitor_name[16] = {0};
  const int rc = yhw_vout_getHdmiVendorInfo(maker_code, monitor_name);
  sensors->tv_name[0] = 0;
  sensors->tv_model[0] = 0;
  if (rc == 0) {
    tv_name_of(maker_code, monitor_name, sensors->tv_name, sizeof sensors->tv_name);
    tv_model_of(maker_code, monitor_name, sensors->tv_model, sizeof sensors->tv_model);
  }
  if (rc == logged_rc && !strcmp(sensors->tv_model, logged_model)) return;
  logged_rc = rc;
  snprintf(logged_model, sizeof logged_model, "%s", sensors->tv_model);
  printf("FREETVBOXD SENSORS TV RC=%d MAKER=%.3s NAME=%s MODEL=%s\n", rc, maker_code,
    sensors->tv_name, sensors->tv_model);
}

static void read_picture_lines(struct ui_sensors *sensors) {
  static int logged_system = -2;
  int hd_system = -1;
  int sd_system = -1;
  int width = 0;
  int height = 0;
  const int system_rc = yhw_vout_getTVSystem(&hd_system, &sd_system);
  const int size_rc = system_rc == 0
    ? yhw_vout_getDisplaySizeByTVSystem(hd_system, &width, &height)
    : -1;
  sensors->tv_lines = size_rc == 0 ? picture_lines_of(height) : 0;
  sensors->tv_hertz = system_rc == 0 ? picture_hertz_of(hd_system) : 0;
  if (hd_system == logged_system) return;
  logged_system = hd_system;
  printf("FREETVBOXD SENSORS TV SYSTEM_RC=%d HD_SYSTEM=%d SIZE_RC=%d WIDTH=%d HEIGHT=%d\n",
    system_rc, hd_system, size_rc, width, height);
}

static void read_box_temperature(struct ui_sensors *sensors) {
  static int logged_reading;
  static int logged_failure;
  int raw = 0;
  const int rc = read_raw_temperature(&raw);
  sensors->box_celsius = rc == 0 ? box_celsius_of(raw) : 0;
  if (rc == 0 ? logged_reading : logged_failure) return;
  if (rc == 0) logged_reading = 1;
  else logged_failure = 1;
  printf("FREETVBOXD SENSORS BOX_TEMPERATURE RC=%d RAW=%d CELSIUS=%d\n", rc, raw,
    sensors->box_celsius);
}

static int read_raw_temperature(int *raw) {
  pthread_mutex_lock(&temperature_lock);
  const int rc = yhw_board_get_CPUTemperature(raw);
  pthread_mutex_unlock(&temperature_lock);
  return rc;
}

static void record_temperature(struct ui_sensors *sensors, enum temperature_source source,
  int celsius) {
  if (!clock_trusted()) return;
  const struct temperature_sample sample = {(uint32_t)time(NULL), (uint8_t)source,
    (int8_t)celsius, 0};
  if (temperature_history_add(TEMPERATURE_HISTORY_FILE, sample)) {
    printf("FREETVBOXD SENSORS TEMPERATURE_HISTORY WRITE_FAILED\n");
  }
  summarise_temperatures(sensors);
}

static void summarise_temperatures(struct ui_sensors *sensors) {
  static struct temperature_sample samples[TEMPERATURE_HISTORY_CAPACITY];
  if (!clock_trusted()) return;
  const int count = temperature_history_read(TEMPERATURE_HISTORY_FILE, samples,
    TEMPERATURE_HISTORY_CAPACITY);
  const time_t now = time(NULL);
  struct tm local;
  localtime_r(&now, &local);
  local.tm_hour = 0;
  local.tm_min = 0;
  local.tm_sec = 0;
  temperature_history_summarise(samples, count, now, mktime(&local), &sensors->temperatures);
}

static int clock_trusted(void) {
  return time(NULL) >= EARLIEST_TRUSTED_TIME && saved_clock_set();
}

static void publish(const struct ui_sensors *sensors) {
  pthread_mutex_lock(&sensors_lock);
  published = *sensors;
  pthread_mutex_unlock(&sensors_lock);
}

static long monotonic_seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long)now.tv_sec;
}

static int clamp_percent(int value) {
  return value < 0 ? 0 : value > 100 ? 100 : value;
}

