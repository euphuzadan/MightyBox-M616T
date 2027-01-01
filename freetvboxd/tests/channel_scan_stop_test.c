#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../channel_scan.c"

#define NETWORK "network-1"
#define MUX_LIMIT 80
#define SERVICE_ROWS 200
#define SERVICES_PER_MUX 3
#define SIGNALS 3
#define OLD_CHANNELS 4
#define PLAN_READINGS 31

enum moment { NEVER, FIRST_READING, SECOND_SIGNAL, MUX_SCAN, COMPARING, HOME_SIGNALS, MAPPING };

struct fake_mux {
  char uuid[40];
  uint32_t frequency_hz;
  int scan_state;
  int polls_left;
  int tsid;
  int channels;
  int gone;
};

struct fake_service {
  char uuid[40];
  char mux[40];
  char name[40];
  int sid;
  int mapped;
};

static struct fake_mux muxes[MUX_LIMIT];
static int mux_total;
static struct fake_service services[SERVICE_ROWS];
static int service_total;
static uint32_t signal_hz[SIGNALS];
static enum moment stop_at;
static int stop_answers[2];
static int stop_tries;
static int readings;
static int signals_read;
static int cut;
static int booked;
static int failures;

static void test_stop_at(enum moment moment, int with_channels, const char *test);
static void test_last_step(void);
static void test_scan_after_stop(void);
static void test_recording_and_stop(void);
static void test_nothing_to_stop(void);
static void test_weak_check(void);
static void set_up(int with_channels, enum moment moment);
static void scan_to_the_end(void);
static void wait_for_the_end(void);
static void reach(enum moment moment);
static void add_fake_mux(uint32_t frequency_hz, int channels, int tsid);
static struct fake_mux *mux_named(const char *uuid);
static int channel_total(void);
static int live_muxes(void);
static int waiting_muxes(void);
static cJSON *mux_grid(void);
static cJSON *service_grid(void);
static cJSON *grid_of(cJSON *entries);
static void expect(int passed, const char *test, const char *what);

int main(void) {
  mkdir(CHANNEL_SCAN_FOLDER, 0755);
  test_nothing_to_stop();
  for (int with_channels = 0; with_channels < 2; with_channels++) {
    test_stop_at(FIRST_READING, with_channels, "at the first reading");
    test_stop_at(SECOND_SIGNAL, with_channels, "after a new frequency");
    test_stop_at(MUX_SCAN, with_channels, "while the frequencies are scanned");
  }
  test_stop_at(COMPARING, 1, "while two copies are compared");
  test_stop_at(HOME_SIGNALS, 1, "while the frequencies with channels are read");
  test_last_step();
  test_scan_after_stop();
  test_recording_and_stop();
  test_weak_check();
  if (failures) return 1;
  printf("channel_scan_stop_test: ok\n");
  return 0;
}

static void test_nothing_to_stop(void) {
  set_up(0, NEVER);
  expect(!channel_scan_stop(), "no scan", "a stop does nothing");
}

static void test_stop_at(enum moment moment, int with_channels, const char *test) {
  set_up(with_channels, moment);
  const int channels = channel_total();
  const int before = live_muxes();
  scan_to_the_end();
  struct ui_channel_scan_status status;
  channel_scan_copy(&status);
  expect(stop_answers[0], test, "the stop is accepted");
  expect(status.stage == UI_CHANNEL_SCAN_IDLE && status.stopped, test, "the scan is stopped");
  expect(!status.stopping, test, "nothing is stopping any more");
  expect(channel_total() == channels, test, "the channels stay as they were");
  expect(live_muxes() == before, test, "new frequencies are gone");
  expect(!waiting_muxes(), test, "no frequency waits for a tuner");
  expect(access(RUNNING_FILE, F_OK) != 0, test, "the next start has nothing to finish");
  expect(!cut, test, "signal checks work again");
}

static void test_last_step(void) {
  const char *test = "the last step";
  set_up(0, MAPPING);
  scan_to_the_end();
  struct ui_channel_scan_status status;
  channel_scan_copy(&status);
  expect(!stop_answers[0], test, "a stop is refused");
  expect(status.stage == UI_CHANNEL_SCAN_DONE && !status.stopped, test, "the scan ends by itself");
  expect(channel_total() == SIGNALS * SERVICES_PER_MUX, test, "every channel is added");
}

static void test_scan_after_stop(void) {
  const char *test = "a scan after a stop";
  set_up(0, MUX_SCAN);
  scan_to_the_end();
  expect(!channel_total(), test, "the stopped scan adds nothing");
  stop_at = NEVER;
  scan_to_the_end();
  struct ui_channel_scan_status status;
  channel_scan_copy(&status);
  expect(status.stage == UI_CHANNEL_SCAN_DONE && !status.stopped, test, "the next scan ends");
  expect(channel_total() == SIGNALS * SERVICES_PER_MUX, test, "the next scan adds every channel");
}

static void test_recording_and_stop(void) {
  const char *test = "a recording that is due";
  set_up(0, NEVER);
  booked = 1;
  scan_to_the_end();
  struct ui_channel_scan_status status;
  channel_scan_copy(&status);
  expect(status.stage == UI_CHANNEL_SCAN_FAILED, test, "the scan does not start");
  expect(status.refusal == UI_CHANNEL_SCAN_RECORDING_SOON, test, "the reason is known");
  expect(!channel_scan_stop(), test, "there is nothing to stop");
}

static void test_weak_check(void) {
  const char *test = "a check of a weak channel group";
  set_up(0, FIRST_READING);
  const struct channel_scan_reading weak = {.tuner_found = 1, .locked = 1, .strength_percent = 20,
    .errors = 50};
  weak_groups_note(signal_hz[0], &weak, 0, 1);
  expect(channel_scan_check_again(signal_hz[0]) == UI_CHANNEL_SCAN_ALLOWED, test, "it starts");
  wait_for_the_end();
  expect(!stop_answers[0], test, "a scan stop does not touch it");
  weak_groups_remove(signal_hz[0]);
}

static void set_up(int with_channels, enum moment moment) {
  struct channel_scan_tuning plan[CHANNEL_SCAN_PLAN_LIMIT];
  read_plan(plan);
  mux_total = service_total = stop_tries = readings = signals_read = booked = 0;
  memset(stop_answers, 0, sizeof stop_answers);
  stop_at = moment;
  for (int i = 0; i < SIGNALS; i++) signal_hz[i] = plan[2 + 3 * i].frequency_hz;
  if (!with_channels) return;
  add_fake_mux(plan[0].frequency_hz, OLD_CHANNELS, 100);
}

static void scan_to_the_end(void) {
  stop_tries = readings = signals_read = 0;
  expect(channel_scan_start() == UI_CHANNEL_SCAN_ALLOWED, "scan", "it starts");
  expect(channel_scan_start() == UI_CHANNEL_SCAN_ALREADY_RUNNING, "scan", "a second start waits");
  wait_for_the_end();
}

static void wait_for_the_end(void) {
  const struct timespec moment = {0, 1000000};
  for (;;) {
    pthread_mutex_lock(&view_lock);
    const int busy = running;
    pthread_mutex_unlock(&view_lock);
    if (!busy) return;
    nanosleep(&moment, NULL);
  }
}

static void reach(enum moment moment) {
  if (moment != stop_at || stop_tries == 2) return;
  stop_answers[stop_tries++] = channel_scan_stop();
}

unsigned test_sleep(unsigned seconds) {
  (void)seconds;
  sched_yield();
  return 0;
}

struct channel_scan_reading channel_scan_read_signal(const struct channel_scan_tuning *tuning) {
  readings++;
  if (readings == 1) reach(FIRST_READING);
  if (readings > PLAN_READINGS) reach(HOME_SIGNALS);
  if (cut) return (struct channel_scan_reading){0};
  for (int i = 0; i < SIGNALS; i++) {
    if (signal_hz[i] != tuning->frequency_hz) continue;
    if (++signals_read == 2) reach(SECOND_SIGNAL);
    if (cut) return (struct channel_scan_reading){0};
    return (struct channel_scan_reading){.tuner_found = 1, .locked = 1, .strength_percent = 90,
      .clean_samples = 1};
  }
  return (struct channel_scan_reading){.tuner_found = 1};
}

struct channel_scan_reading channel_scan_read_sample(const struct channel_scan_tuning *tuning) {
  (void)tuning;
  reach(COMPARING);
  if (cut) return (struct channel_scan_reading){0};
  return (struct channel_scan_reading){.tuner_found = 1, .locked = 1, .strength_percent = 90,
    .clean_samples = 1};
}

void channel_scan_cut_readings(int value) {
  cut = value;
}

cJSON *tvh_get_json(const char *path) {
  if (strstr(path, "network/grid")) {
    cJSON *entries = cJSON_CreateArray();
    cJSON *network = cJSON_CreateObject();
    cJSON_AddStringToObject(network, "uuid", NETWORK);
    cJSON_AddStringToObject(network, "networkname", NETWORK_NAME);
    cJSON_AddItemToArray(entries, network);
    return grid_of(entries);
  }
  if (strstr(path, "mux/grid")) return mux_grid();
  if (strstr(path, "service/grid")) return service_grid();
  if (strstr(path, "mapper/status")) {
    cJSON *status = cJSON_CreateObject();
    cJSON_AddNumberToObject(status, "total", 1);
    cJSON_AddNumberToObject(status, "ok", 1);
    return status;
  }
  if (strstr(path, "grid_upcoming")) {
    cJSON *entries = cJSON_CreateArray();
    if (booked) {
      cJSON *entry = cJSON_CreateObject();
      cJSON_AddNumberToObject(entry, "start_real", (double)time(NULL) + 60);
      cJSON_AddNumberToObject(entry, "stop_real", (double)time(NULL) + 3600);
      cJSON_AddItemToArray(entries, entry);
    }
    return grid_of(entries);
  }
  cJSON *grid = grid_of(cJSON_CreateArray());
  cJSON_AddNumberToObject(grid, "total", channel_total());
  return grid;
}

int tvh_post_form(const char *path, const char *form) {
  char uuid[40] = "";
  if (strstr(path, "network/scan")) {
    for (int i = 0; i < mux_total; i++) {
      muxes[i].scan_state = !muxes[i].gone;
      muxes[i].polls_left = 2;
    }
  } else if (strstr(path, "idnode/delete")) {
    sscanf(form, "uuid=%39s", uuid);
    if (mux_named(uuid)) mux_named(uuid)->gone = 1;
  } else if (strstr(path, "idnode/save")) {
    const char *start = strstr(form, "%3A%22") + 6;
    snprintf(uuid, sizeof uuid, "%.*s", (int)strcspn(start, "%"), start);
    struct fake_mux *mux = mux_named(uuid);
    if (mux && strstr(form, "scan_state")) {
      mux->scan_state = atoi(form + strlen(form) - strcspn(strrchr(form, 'A') + 1, "%") - 3);
      mux->polls_left = 2;
    }
  }
  return 0;
}

int tvh_post_node(const char *path, const char *field, const cJSON *node) {
  (void)field;
  if (strstr(path, "mux_create")) {
    const uint32_t frequency = channel_scan_mux_frequency(tvh_string(node, "iptv_url"));
    add_fake_mux(frequency, 0, stop_at == COMPARING && mux_total == 1 ? 100 : 200 + mux_total);
    return 0;
  }
  if (!strstr(path, "mapper/save")) return 0;
  reach(MAPPING);
  const cJSON *uuid;
  cJSON_ArrayForEach(uuid, cJSON_GetObjectItem(node, "services")) {
    for (int i = 0; i < service_total; i++) {
      if (strcmp(services[i].uuid, uuid->valuestring) || services[i].mapped) continue;
      services[i].mapped = 1;
      mux_named(services[i].mux)->channels++;
    }
  }
  return 0;
}

const char *tvh_string(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

double tvh_number(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

int tvh_answering(void) {
  return 1;
}

int channel_scan_move(const char *from_mux, const char *to_mux) {
  (void)from_mux;
  (void)to_mux;
  expect(0, "move", "a stopped scan moves no channel");
  return 0;
}

void channel_scan_remember_channels(const struct channel_scan_mux *listed, int count) {
  (void)listed;
  (void)count;
}

int channel_scan_needs_home_signals(const struct channel_scan_mux *listed, int count) {
  (void)listed;
  (void)count;
  return stop_at == HOME_SIGNALS;
}

int parental_read_again(void) {
  return 0;
}

int channel_scan_finish_move(const struct channel_scan_mux *listed, int count, const char *plan) {
  (void)listed;
  (void)count;
  (void)plan;
  return 0;
}

int channel_scan_follow_transmitter(const struct channel_scan_mux *listed, int count,
  const char *plan) {
  (void)plan;
  (void)listed;
  (void)count;
  expect(0, "follow", "a stopped scan moves no channel to another transmitter");
  return 0;
}

int channel_scan_follow_new_ids(const struct channel_scan_mux *listed, int count) {
  (void)listed;
  (void)count;
  expect(!stop_asked, "new ids", "a stopped scan replaces no broadcast");
  return 0;
}

int channel_scan_add_blocked(const struct channel_scan_mux *listed, int count, cJSON *added) {
  (void)listed;
  (void)count;
  (void)added;
  return 0;
}

int channel_scan_new_id_waits(const char *service) {
  (void)service;
  return 0;
}

int channel_scan_split_joined(const struct channel_scan_mux *listed, int count,
  struct channel_scan_split_result *result) {
  (void)listed;
  (void)count;
  expect(!stop_asked, "split", "a stopped scan splits no channel");
  *result = (struct channel_scan_split_result){0};
  return 0;
}

int channel_scan_number_channels(const struct channel_scan_mux *listed, int count, int moved,
  struct channel_scan_number_result *result) {
  (void)listed;
  (void)count;
  (void)moved;
  expect(!stop_asked, "numbers", "a stopped scan changes no number");
  *result = (struct channel_scan_number_result){0};
  return 0;
}

enum channel_scan_pairing channel_scan_pair_listed(const cJSON *old, const cJSON *service) {
  return strcmp(tvh_string(old, "svcname"), tvh_string(service, "svcname"))
    ? CHANNEL_SCAN_DIFFERENT_SERVICE : CHANNEL_SCAN_SAME_SERVICE;
}

int freetvboxd_frequency_in_use(uint32_t frequency_hz) {
  (void)frequency_hz;
  return 0;
}

int freetvboxd_frequency_streams(uint32_t frequency_hz) {
  (void)frequency_hz;
  return 0;
}

int signal_check_errors_last_hour(uint32_t frequency_hz) {
  (void)frequency_hz;
  return 0;
}

int signal_check_bursts_last_hour(uint32_t frequency_hz) {
  (void)frequency_hz;
  return 0;
}

void signal_check_name_errors(const uint32_t *except_hz, int except_count, char *out,
  size_t size) {
  (void)except_hz;
  (void)except_count;
  if (size) out[0] = 0;
}

int signal_groups_of(struct signal_channel *channels, int count, struct ui_signal_group *groups,
  int limit) {
  (void)channels;
  (void)count;
  (void)groups;
  (void)limit;
  return 0;
}

static void add_fake_mux(uint32_t frequency_hz, int channels, int tsid) {
  struct fake_mux *mux = &muxes[mux_total++];
  *mux = (struct fake_mux){.frequency_hz = frequency_hz, .tsid = tsid, .channels = channels};
  snprintf(mux->uuid, sizeof mux->uuid, "mux-%d", mux_total);
  const int count = channels ? channels : SERVICES_PER_MUX;
  for (int i = 0; i < count; i++) {
    struct fake_service *service = &services[service_total++];
    snprintf(service->uuid, sizeof service->uuid, "service-%d", service_total);
    snprintf(service->mux, sizeof service->mux, "%s", mux->uuid);
    snprintf(service->name, sizeof service->name, "Channel %d-%d", tsid, i);
    service->sid = tsid * 10 + i;
    service->mapped = channels > 0;
  }
}

static struct fake_mux *mux_named(const char *uuid) {
  for (int i = 0; i < mux_total; i++) if (!strcmp(muxes[i].uuid, uuid)) return &muxes[i];
  return NULL;
}

static int channel_total(void) {
  int total = 0;
  for (int i = 0; i < mux_total; i++) if (!muxes[i].gone) total += muxes[i].channels;
  return total;
}

static int live_muxes(void) {
  int total = 0;
  for (int i = 0; i < mux_total; i++) total += !muxes[i].gone;
  return total;
}

static int waiting_muxes(void) {
  int total = 0;
  for (int i = 0; i < mux_total; i++) total += !muxes[i].gone && muxes[i].scan_state;
  return total;
}

static cJSON *mux_grid(void) {
  cJSON *entries = cJSON_CreateArray();
  int scanning = 0;
  for (int i = 0; i < mux_total; i++) {
    struct fake_mux *mux = &muxes[i];
    if (mux->gone) continue;
    scanning |= mux->scan_state;
    char url[96];
    channel_scan_mux_url(&(struct channel_scan_tuning){mux->frequency_hz, 7}, url, sizeof url);
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddStringToObject(entry, "uuid", mux->uuid);
    cJSON_AddStringToObject(entry, "network_uuid", NETWORK);
    cJSON_AddStringToObject(entry, "iptv_url", url);
    cJSON_AddNumberToObject(entry, "scan_state", mux->scan_state);
    cJSON_AddNumberToObject(entry, "scan_result", 1);
    cJSON_AddNumberToObject(entry, "num_svc", mux->channels ? mux->channels : SERVICES_PER_MUX);
    cJSON_AddNumberToObject(entry, "num_chn", mux->channels);
    cJSON_AddNumberToObject(entry, "onid", 1);
    cJSON_AddNumberToObject(entry, "tsid", mux->tsid);
    cJSON_AddItemToArray(entries, entry);
    if (mux->scan_state && !cut && --mux->polls_left <= 0) mux->scan_state = 0;
  }
  pthread_mutex_lock(&view_lock);
  const int scans_muxes = view.stage == UI_CHANNEL_SCAN_SCANNING;
  pthread_mutex_unlock(&view_lock);
  if (scanning && scans_muxes) reach(MUX_SCAN);
  return grid_of(entries);
}

static cJSON *service_grid(void) {
  cJSON *entries = cJSON_CreateArray();
  for (int i = 0; i < service_total; i++) {
    if (mux_named(services[i].mux)->gone) continue;
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddStringToObject(entry, "uuid", services[i].uuid);
    cJSON_AddStringToObject(entry, "multiplex_uuid", services[i].mux);
    cJSON_AddStringToObject(entry, "svcname", services[i].name);
    cJSON_AddNumberToObject(entry, "sid", services[i].sid);
    cJSON_AddNumberToObject(entry, "last_seen", (double)time(NULL));
    cJSON_AddNumberToObject(entry, "created", (double)time(NULL));
    cJSON *channel = cJSON_AddArrayToObject(entry, "channel");
    if (services[i].mapped) cJSON_AddItemToArray(channel, cJSON_CreateString("channel"));
    cJSON_AddItemToArray(entries, entry);
  }
  return grid_of(entries);
}

static cJSON *grid_of(cJSON *entries) {
  cJSON *grid = cJSON_CreateObject();
  cJSON_AddItemToObject(grid, "entries", entries);
  return grid;
}

static void expect(int passed, const char *test, const char *what) {
  if (passed) return;
  printf("FAIL channel_scan_stop_test, %s: %s\n", test, what);
  failures++;
}
