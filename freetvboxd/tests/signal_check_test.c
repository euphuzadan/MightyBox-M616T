#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "freetvboxd.h"
#include "signal_check.h"
#include "tvh.h"

#define SEVEN_HZ 177500000
#define SBS_HZ 184500000
#define ERRORS 19

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static int sensor_checks;
static int failures;
static uint32_t seven_bandwidth_mhz;
static uint32_t sbs_bandwidth_mhz;

static void test_names_after_a_switch(void);
static int tuner_free(void);
static void count_sensor_check(void);
static int checking(void);
static void expect(int condition, const char *what);

int main(void) {
  const struct signal_check_hooks hooks = {tuner_free, count_sensor_check};
  pthread_mutex_lock(&gate);
  expect(!signal_check_open(&hooks), "the check thread starts");
  expect(signal_check_start() && sensor_checks == 1, "a new check reads the sensors");
  expect(signal_check_start() && signal_check_start(), "a request during a check is accepted");
  expect(sensor_checks == 1, "and does not read the sensors again");
  pthread_mutex_unlock(&gate);
  while (checking()) usleep(1000);
  expect(seven_bandwidth_mhz == 7, "a group with no bandwidth in its address is read at 7 MHz");
  expect(sbs_bandwidth_mhz == 8, "a group with 8 MHz in its address is read at 8 MHz");
  expect(!signal_check_start(), "a check right after the last one is refused");
  expect(sensor_checks == 1, "a refused check does not read the sensors");
  test_names_after_a_switch();
  if (failures) return 1;
  printf("signal_check_test: ok\n");
  return 0;
}

static void note_two_more_bursts(uint32_t frequency_hz) {
  for (int i = 0; i < 2; i++) {
    usleep(1050000);
    signal_check_note_errors(frequency_hz, 1);
  }
}

static void test_names_after_a_switch(void) {
  const uint32_t switched_to[] = {SEVEN_HZ};
  char names[UI_TEXT];
  signal_check_note_reading(SEVEN_HZ, 1, 86);
  signal_check_note_reading(SBS_HZ, 1, 86);
  signal_check_note_errors(SEVEN_HZ, ERRORS);
  signal_check_note_errors(SEVEN_HZ, ERRORS);
  signal_check_name_errors(NULL, 0, names, sizeof names);
  expect(!names[0] && signal_check_errors_last_hour(SEVEN_HZ) == 2 * ERRORS,
    "one short burst is counted, but its channels are not named");
  note_two_more_bursts(SEVEN_HZ);
  signal_check_name_errors(NULL, 0, names, sizeof names);
  expect(!strcmp(names, "7 Brisbane"), "channels with many errors are named");
  signal_check_name_errors(switched_to, 1, names, sizeof names);
  expect(!names[0], "channels that just switched to this frequency are not named");
  signal_check_note_errors(SBS_HZ, ERRORS);
  note_two_more_bursts(SBS_HZ);
  signal_check_name_errors(switched_to, 1, names, sizeof names);
  expect(!strcmp(names, "SBS ONE"), "others with many errors still are");
}

cJSON *tvh_get_json(const char *path) {
  pthread_mutex_lock(&gate);
  pthread_mutex_unlock(&gate);
  if (strstr(path, "mux/grid")) {
    return cJSON_Parse("{\"entries\":["
      "{\"uuid\":\"m7\",\"iptv_url\":\"http://127.0.0.1:9990/mux/177500000\"},"
      "{\"uuid\":\"m3\",\"iptv_url\":\"http://127.0.0.1:9990/mux/184500000/8\"}]}");
  }
  if (strstr(path, "service/grid")) {
    return cJSON_Parse("{\"entries\":[{\"multiplex_uuid\":\"m7\",\"channel\":[\"c7\"]},"
      "{\"multiplex_uuid\":\"m3\",\"channel\":[\"c3\"]}]}");
  }
  return cJSON_Parse("{\"entries\":[{\"uuid\":\"c7\",\"name\":\"7 Brisbane\",\"number\":7},"
    "{\"uuid\":\"c3\",\"name\":\"SBS ONE\",\"number\":3}]}");
}

const char *tvh_string(const cJSON *object, const char *name) {
  const char *text = cJSON_GetStringValue(cJSON_GetObjectItem(object, name));
  return text ? text : "";
}

double tvh_number(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

struct freetvboxd_signal freetvboxd_check_signal(uint32_t frequency_hz, uint32_t bandwidth_mhz) {
  if (frequency_hz == SEVEN_HZ) seven_bandwidth_mhz = bandwidth_mhz;
  else sbs_bandwidth_mhz = bandwidth_mhz;
  return (struct freetvboxd_signal){FREETVBOXD_SIGNAL_NO_LOCK, 0, 0};
}

static int tuner_free(void) {
  return 1;
}

static void count_sensor_check(void) {
  sensor_checks++;
}

static int checking(void) {
  struct ui_signal signal;
  signal_check_copy(&signal);
  return signal.checking;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "signal_check_test: %s\n", what);
  failures++;
}
