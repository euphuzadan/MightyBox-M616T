#define _GNU_SOURCE
#define main freetvboxd_main
#include "display.h"
#include "sensors.h"
#include "signal_check.h"
#define display_start(version, tuners) ((void)(tuners), note("display"))
#define signal_check_open(hooks) ((void)(hooks), note("signal check"))
#define sensors_start(reader, display) ((void)(reader), (void)(display), note("sensors"))
static int note(const char *step);
static int freetvboxd_main(int argc, char **argv) __attribute__((unused));
#include "freetvboxd.c"
#undef main
#undef display_start
#undef signal_check_open
#undef sensors_start

#define STEPS_TEXT 256

static char steps[STEPS_TEXT];
static int failing_tuner;
static int frontend_result;
static int failures;
static word modules[TUNERS];

static void test_wifi_waits_for_every_tuner(void);
static void test_no_wifi_after_a_failed_tuner(void);
static void test_no_wifi_after_a_failed_frontend(void);
static void test_no_wifi_without_the_display(void);
static int start(int tuner, int frontend);
static void expect(int condition, const char *what);

int main(void) {
  setenv("FREETVBOX_DISPLAY", "1", 1);
  test_wifi_waits_for_every_tuner();
  test_no_wifi_after_a_failed_tuner();
  test_no_wifi_after_a_failed_frontend();
  test_no_wifi_without_the_display();
  if (failures) return 1;
  printf("START ORDER TEST OK\n");
  return 0;
}

static void test_wifi_waits_for_every_tuner(void) {
  expect(start(0, 0) == 0, "a good start");
  const char *last_tuner = strstr(steps, "tuner 4,");
  const char *wifi = strstr(steps, "wifi,");
  expect(last_tuner && wifi && wifi > last_tuner, "Wi-Fi loads after tuner 4 is open");
  expect(wifi && !strstr(wifi + 1, "wifi,"), "Wi-Fi loads once");
}

static void test_no_wifi_after_a_failed_tuner(void) {
  for (int tag = 1; tag <= TUNERS; tag++) {
    expect(start(tag, 0) == 12, "a tuner that does not open exits with 12");
    expect(!strstr(steps, "wifi,"), "no Wi-Fi load before the restart after a failed tuner");
  }
}

static void test_no_wifi_after_a_failed_frontend(void) {
  expect(start(0, 1) == 11, "a failed frontend exits with 11");
  expect(!strstr(steps, "wifi,"), "no Wi-Fi load before the restart after a failed frontend");
}

static void test_no_wifi_without_the_display(void) {
  setenv("FREETVBOX_DISPLAY", "0", 1);
  expect(start(0, 0) == 0, "a good start without the display");
  expect(!strstr(steps, "wifi,"), "no Wi-Fi load without the display");
}

static int start(int tuner, int frontend) {
  steps[0] = '\0';
  failing_tuner = tuner;
  frontend_result = frontend;
  platform_result = 0;
  return initialise_hardware();
}

static int note(const char *step) {
  const size_t used = strlen(steps);
  snprintf(steps + used, sizeof steps - used, "%s,", step);
  return 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", what, steps);
}

int DTV_frontend_init(void) {
  note("frontend");
  return frontend_result;
}

word *DTV_frontend_GetTunerModule(int tag) {
  char step[16];
  snprintf(step, sizeof step, "tuner %d", tag);
  note(step);
  return tag == failing_tuner ? NULL : &modules[tag - 1];
}

static int start_board(void) { return 0; }
void *maker_function(const char *name) { return (void)name, (void *)(uintptr_t)start_board; }
const struct maker_library_facts *maker_library_read(void) { return NULL; }
void chip_watchdog_note_nexus_opened(void) {}
int display_board_init(void) { return 0; }
int display_hdcp_disabled(void) { return 1; }
int player_start(void) { return 0; }
void wifi_start(const struct wifi_hooks *hooks) { (void)hooks, note("wifi"); }
int network_start(void) { return note("network"); }
void fixed_address_start(void) {}
uint32_t tuner_layout_parser_band(const uint32_t *module) { return (void)module, 0; }
void tuner_layout_use(uint32_t *const used[TUNER_LAYOUT_TUNERS], const char *config_path,
  uint32_t lock_call) {
  (void)used;
  (void)config_path;
  (void)lock_call;
}
