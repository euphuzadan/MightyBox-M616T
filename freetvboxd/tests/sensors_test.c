#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "sensor_readings.h"
#include "temperature_history.h"
#include "ui.h"

#define SMART_FIXTURE "freetvboxd/tests/fixtures/smartctl-wd10eurx.txt"
#define NOW 1796916419.0

static int failures;

static void test_smart_report(void);
static void test_smart_missing(void);
static void test_recording_rate(void);
static void test_guide_days(void);
static void test_box_celsius(void);
static void test_picture_hertz(void);
static void test_tv_name(void);
static void test_healthy_rows(void);
static void test_status_json(void);
static void test_warning_rows(void);
static void test_signal_groups(void);
static void test_internet_speed(void);
static void test_unknown_rows(void);
static void test_no_tv_channels(void);
static void test_check_age(void);
static int64_t local_time(int year, int month, int day, int hour);
static void expect_check_age(int64_t now, int64_t then, const char *wanted);
static void test_json(void);
static void test_wifi_network(void);
static void test_freeze_restart_row(void);
static void test_history_ring(void);
static void test_history_wrap(void);
static void test_history_damaged(void);
static void test_history_summary(void);
static void test_history_trend(void);
static const char *history_path(void);
static struct ui_status healthy_status(void);
static char *read_file(const char *path);
static void expect(int condition, const char *test, const char *what);
static void expect_text(const char *actual, const char *wanted, const char *test);

int main(void) {
  setenv("TZ", "UTC", 1);
  tzset();
  test_smart_report();
  test_smart_missing();
  test_recording_rate();
  test_guide_days();
  test_box_celsius();
  test_picture_hertz();
  test_tv_name();
  test_healthy_rows();
  test_status_json();
  test_warning_rows();
  test_signal_groups();
  test_internet_speed();
  test_unknown_rows();
  test_no_tv_channels();
  test_check_age();
  test_json();
  test_wifi_network();
  test_freeze_restart_row();
  test_history_ring();
  test_history_wrap();
  test_history_damaged();
  test_history_summary();
  test_history_trend();
  if (failures) {
    printf("sensors_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("sensors_test: all passed\n");
  return 0;
}

static void test_smart_report(void) {
  char *text = read_file(SMART_FIXTURE);
  struct smart_report report;
  expect(text && smart_parse(text, &report) == 0, "smart report", "parses");
  free(text);
  expect(report.passed, "smart report", "passed");
  expect(report.hours == 74437, "smart report", "power-on hours");
  expect(report.power_cycles == 1407, "smart report", "power cycles");
  expect(report.reallocated == 0 && report.pending == 0, "smart report", "no worn sectors");
  expect(report.link_errors == 2672, "smart report", "link errors");
  expect(report.celsius > 30 && report.celsius < 60, "smart report", "temperature");
  expect_text(report.model, "Western Digital AV-GP · 1.00TB", "smart report model");
}

static void test_smart_missing(void) {
  struct smart_report report;
  expect(smart_parse(NULL, &report) != 0, "smart missing", "no output");
  expect(smart_parse("smartctl: command not found\n", &report) != 0, "smart missing", "no health");
  expect(smart_parse("SMART overall-health self-assessment test result: FAILED!\n", &report) == 0
    && !report.passed, "smart missing", "failed disk");
}

static void test_recording_rate(void) {
  cJSON *finished = cJSON_Parse("{\"total\":3,\"entries\":["
    "{\"channelname\":\"10 HD\",\"filesize\":4000000000,\"start_real\":0,\"stop_real\":7200},"
    "{\"channelname\":\"ABC TV\",\"filesize\":250000000,\"start_real\":0,\"stop_real\":3600},"
    "{\"channelname\":\"9HD\",\"filesize\":0,\"start_real\":0,\"stop_real\":3600}]}");
  const struct recording_rate rate = recording_rate_of(finished);
  cJSON_Delete(finished);
  expect(rate.count == 3, "recording rate", "count");
  expect(rate.gb_per_hour > 1.99 && rate.gb_per_hour < 2.01, "recording rate", "HD only");
  cJSON *short_sample = cJSON_Parse("{\"total\":1,\"entries\":["
    "{\"channelname\":\"10 HD\",\"filesize\":1000000000,\"start_real\":0,\"stop_real\":1800}]}");
  expect(recording_rate_of(short_sample).gb_per_hour == 0, "recording rate", "too short");
  cJSON_Delete(short_sample);
}

static void test_guide_days(void) {
  cJSON *latest = cJSON_Parse("{\"totalCount\":10607,\"entries\":[{\"stop\":1797591600}]}");
  const double days = guide_days_ahead(latest, NOW);
  cJSON_Delete(latest);
  expect(days > 7.8 && days < 7.9, "guide days", "about 7.8 days");
  cJSON *empty = cJSON_Parse("{\"totalCount\":0,\"entries\":[]}");
  expect(guide_days_ahead(empty, NOW) < 0, "guide days", "empty guide");
  cJSON_Delete(empty);
}

static void test_box_celsius(void) {
  expect(box_celsius_of(61) == 61, "box celsius", "degrees");
  expect(box_celsius_of(61234) == 61, "box celsius", "millidegrees");
  expect(box_celsius_of(-1) == 0 && box_celsius_of(400) == 0, "box celsius", "not sane");
  expect(box_celsius_of(1) == 0, "box celsius", "too cold to be real");
}

static void test_picture_hertz(void) {
  expect(picture_hertz_of(5) == 50, "picture hertz", "720p50");
  expect(picture_hertz_of(7) == 50, "picture hertz", "1080i50");
  expect(picture_hertz_of(13) == 50, "picture hertz", "1080p50");
  expect(picture_hertz_of(6) == 60, "picture hertz", "720p60");
  expect(picture_hertz_of(8) == 60, "picture hertz", "1080i60");
  expect(picture_hertz_of(9) == 60, "picture hertz", "1080p60");
  expect(picture_hertz_of(14) == 24, "picture hertz", "2160p24");
  expect(picture_hertz_of(17) == 50, "picture hertz", "2160p50");
  expect(picture_hertz_of(18) == 60, "picture hertz", "2160p60");
  expect(!picture_hertz_of(-1) && !picture_hertz_of(19), "picture hertz", "a format out of range");
}

static void test_tv_name(void) {
  char name[UI_TEXT];
  tv_name_of("MEI", "Panasonic-TV\n", name, sizeof name);
  expect_text(name, "Panasonic", "tv name maker");
  tv_name_of("ZZZ", "Lounge TV\n   ", name, sizeof name);
  expect_text(name, "Lounge TV", "tv name monitor");
  tv_name_of("", "", name, sizeof name);
  expect_text(name, "", "tv name blank");
  tv_model_of("MEI", "TH-50AB100\n", name, sizeof name);
  expect_text(name, "Panasonic TH-50AB100", "tv model joined");
  tv_model_of("MEI", "Panasonic-TV\n", name, sizeof name);
  expect_text(name, "Panasonic-TV", "tv model with maker");
  tv_model_of("MEI", "", name, sizeof name);
  expect_text(name, "Panasonic", "tv model maker only");
}

static void test_healthy_rows(void) {
  struct ui_status status = healthy_status();
  struct ui_health health;
  ui_health_describe(&status, 1, &health);
  expect(health.count == UI_HEALTH_ROWS, "healthy rows", "row count");
  expect_text(health.rows[0].value, "Strong on all channels", "healthy signal");
  expect_text(health.rows[1].value, "Room for about 460 hours of HD · 9% used", "healthy space");
  expect_text(health.rows[2].value, "Good · about 8½ years of use", "healthy disk");
  expect_text(health.rows[3].value, "Normal · disk 52°C", "healthy temperature");
  expect_text(health.rows[4].value, "Programmes for the next 7 days", "healthy guide");
  expect_text(health.rows[5].value, "Ethernet · 192.168.1.50", "healthy network");
  expect_text(health.rows[6].value, "Panasonic · HD 720p", "healthy tv");
  expect_text(health.rows[7].value, "Up 3 days · version 0.29.1", "healthy box");
  expect_text(health.details[2].rows[1].value, "74,431 hours, about 8½ years", "time in use");
  expect(health.details[2].rows[1].needs_attention, "old disk", "time in use marked");
  expect_text(health.details[2].rows[3].label, "To be safe", "old disk advice");
  expect_text(health.details[2].rows[0].value, "Good · old, no worn areas found", "old disk health");
  expect(health.details[2].disk_verdict == UI_DISK_GOOD, "old disk", "verdict stays good");
  for (int i = 0; i < health.count; i++) {
    expect(!health.rows[i].needs_attention, "healthy rows", health.rows[i].label);
    expect(!strstr(health.rows[i].value, "on for"), "healthy rows", "no on for");
  }
  for (int i = 0; i < health.details[2].count; i++) {
    expect(strcmp(health.details[2].rows[i].label, "Temperature") != 0, "disk detail",
      "temperature only in summary");
  }
  expect_text(health.details[1].rows[0].value, "907GB of 1000GB", "space free");
  expect_text(health.details[1].rows[1].label, "Room for", "space room label");
  expect_text(health.details[1].rows[1].value, "About 460 hours of HD", "space room");
  expect_text(health.details[1].rows[2].value, "About 2.0GB an hour", "space rate");
  expect_text(health.details[1].rows[3].value, "33", "space count");
  expect_text(health.details[7].rows[0].value, "0.29.1", "box version");
  expect_text(health.details[7].rows[1].value, "3 days", "box running for");
  expect_text(health.details[7].rows[2].value, "12:00pm, Tuesday 15 December", "box last restart");
  expect(health.details[5].count == 5, "network detail", "ethernet rows");
  expect_text(health.details[5].rows[2].value, "192.168.1.50", "network address");
  expect_text(health.details[5].rows[3].value, "192.168.1.50:9981", "network tvheadend");
  expect(health.details[5].rows[4].muted, "network detail", "web app muted");
  expect_text(health.details[6].rows[0].value, "Panasonic TH-55", "tv model");
  expect_text(health.details[6].rows[1].value, "HD 720p, 50 Hz", "tv picture");
  expect_text(health.details[6].rows[2].value, "On · Freetvbox turns the TV on and off",
    "tv power control");
  expect_text(health.details[6].rows[3].value, "Not checked yet", "cec not checked");
  expect(health.details[1].shows_space_chart, "space detail", "donut");
  expect(health.details[1].used_percent == 9, "space detail", "used percent");
  expect_text(health.details[3].rows[0].value, "Disk 52°C", "temperature now");
  expect(health.details[3].shows_temperature_chart, "temperature detail", "chart");
  expect(health.details[3].count == 1, "temperature detail", "no today rows without history");
  status.sensors.temperatures.disk_today = (struct ui_temperature_range){48, 54};
  status.sensors.temperatures.disk_week_change = -4;
  ui_health_describe(&status, 1, &health);
  expect_text(health.details[3].rows[1].value, "Disk 54°C", "highest today");
  expect_text(health.details[3].rows[2].value, "Disk 48°C", "lowest today");
  expect_text(health.details[3].rows[3].value, "About 4°C cooler than last week", "week trend");
  for (int i = 0; i < health.details[3].count; i++) {
    expect(strcmp(health.details[3].rows[i].label, "Last 7 days") != 0, "temperature detail",
      "no 7-day range");
  }
  status.sensors.temperatures = (struct ui_temperature_history){0};
  expect_text(health.details[4].rows[0].value, "Not yet", "guide never updated");
  expect(health.details[4].rows[1].muted, "guide detail", "schedule muted");
  expect_text(health.details[4].rows[2].value, "10,607", "guide programmes");
  expect_text(health.details[4].rows[3].value, "Saturday 26 December", "guide ends");
  status.guide = (struct ui_guide_status){status.now - 3 * 60, 1, 40, 37, {0}};
  ui_health_describe(&status, 1, &health);
  expect_text(health.details[4].rows[0].value, "Updating now", "guide updating");
  expect_text(health.details[4].rows[3].value, "37 of 40", "channels with a guide");
  status.guide.updating = 0;
  ui_health_describe(&status, 1, &health);
  expect_text(health.details[4].rows[0].value, "3 minutes ago", "guide updated");
  status.guide.gaps = (struct ui_guide_gaps){1, 14, {"SBS ONE"}};
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[4].value, "No guide for SBS ONE and 13 others", "network without a guide");
  expect(!health.rows[4].needs_attention, "network without a guide", "no warning");
  expect_text(health.details[4].rows[4].label, "No guide for", "guide gap label");
  expect_text(health.details[4].rows[4].value, "SBS ONE and 13 others", "guide gap channels");
  expect(health.details[4].footnote[0], "network without a guide", "footnote");
  status.guide.gaps = (struct ui_guide_gaps){3, 25, {"SBS ONE", "10"}};
  ui_health_describe(&status, 1, &health);
  expect_text(health.details[4].rows[4].value, "SBS ONE, 10 and 23 others", "three networks");
  status.guide.gaps = (struct ui_guide_gaps){2, 2, {"SBS ONE", "10"}};
  ui_health_describe(&status, 1, &health);
  expect_text(health.details[4].rows[4].value, "SBS ONE and 10", "two channels");
  status.guide = (struct ui_guide_status){0};
  expect(health.details[0].shows_signal, "every row", "Signal");
  for (int i = 1; i < health.count; i++) {
    expect(health.details[i].count > 0, "every row", health.rows[i].label);
  }
  ui_health_describe(&status, 0, &health);
  expect_text(health.details[6].rows[2].value, "Off · Freetvbox does not switch the TV",
    "tv power control off");
  status.sensors.cec_reply = UI_CEC_TV_STANDBY;
  snprintf(status.sensors.cec_name, sizeof status.sensors.cec_name, "VIERA");
  ui_health_describe(&status, 1, &health);
  expect_text(health.details[6].rows[3].value, "Reply received · TV in standby", "cec standby");
  expect_text(health.details[6].rows[4].value, "VIERA", "cec name");
  status.sensors.cec_reply = UI_CEC_NO_REPLY;
  ui_health_describe(&status, 1, &health);
  expect_text(health.details[6].rows[3].value, "No reply", "cec no reply");
  status.sensors.cec_down_seconds = 59;
  ui_health_describe(&status, 1, &health);
  expect_text(health.details[6].rows[3].value, "No reply", "a short time down is not shown");
  status.sensors.cec_down_seconds = 17 * 60;
  ui_health_describe(&status, 1, &health);
  expect_text(health.details[6].rows[3].value, "Not working for 17 minutes", "cec down");
  status.sensors.cec_down_seconds = 0;
  status.sensors.box_celsius = 61;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[3].value, "Normal · box 61°C · disk 52°C", "box temperature");
}

static void test_status_json(void) {
  struct ui_status status = healthy_status();
  status.sensors.disk_link_resets = 5;
  status.sensors.cec_down_seconds = 1020;
  char text[1400];
  sensors_json_of(&status.sensors, text, sizeof text);
  cJSON *json = cJSON_Parse(text);
  const cJSON *tv = cJSON_GetObjectItem(json, "tv");
  const cJSON *down = cJSON_GetObjectItem(tv, "hdmi_control_down_seconds");
  expect(cJSON_IsNumber(down) && down->valueint == 1020, "status json", "HDMI control down");
  const cJSON *disk = cJSON_GetObjectItem(json, "disk");
  const cJSON *resets = cJSON_GetObjectItem(disk, "link_resets");
  expect(cJSON_IsNumber(resets) && resets->valueint == 5, "status json", "link resets");
  cJSON_Delete(json);
}

static void test_warning_rows(void) {
  struct ui_status status = healthy_status();
  status.signal.groups[1].strength_percent = 41;
  status.disk_free_gb = 30;
  status.sensors.disk_worn_sectors = 8;
  status.sensors.disk_celsius = 61;
  status.sensors.guide_days = 0.5;
  status.network.kind = UI_NETWORK_NONE;
  struct ui_health health;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[0].value, "Weak on SBS · check the aerial", "weak signal");
  expect_text(health.rows[1].value, "Room for only about 15 hours of HD", "low space");
  expect_text(health.rows[2].value, "Worn areas found · copy recordings you want to keep",
    "worn disk");
  expect_text(health.rows[3].value, "Hot · disk 61°C · keep the vents clear", "hot disk");
  expect_text(health.rows[4].value, "Programmes for the next 12 hours only", "short guide");
  expect_text(health.rows[5].value, "Not connected", "offline");
  for (int i = 0; i < 6; i++) expect(health.rows[i].needs_attention, "warning rows", health.rows[i].label);
  status = healthy_status();
  status.sensors.disk_new_link_errors = 3;
  ui_health_describe(&status, 1, &health);
  expect(!health.rows[2].needs_attention, "warning rows", "few link errors stay quiet");
  status.sensors.disk_new_link_errors = 12;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[2].value, "Good · connection errors since start-up", "link errors");
  expect(health.rows[2].needs_attention, "warning rows", "link errors");
}

static void test_internet_speed(void) {
  struct ui_status status = healthy_status();
  struct ui_health health;
  const struct ui_health_detail *network = &health.details[5];
  ui_health_describe(&status, 1, &health);
  expect_text(network->rows[1].label, "Internet speed", "speed label");
  expect_text(network->rows[1].value, "Not tested", "speed not tested");
  status.speed = (struct ui_speed){UI_SPEED_TESTING, 1, 0, 0};
  ui_health_describe(&status, 1, &health);
  expect_text(network->rows[1].value, "Testing · 1 second left", "speed testing");
  expect(network->rows[1].busy, "speed testing", "spinner");
  status.speed = (struct ui_speed){UI_SPEED_DONE, 0, 4.2, status.now};
  status.clock_24_hour = 1;
  ui_health_describe(&status, 1, &health);
  expect(!strncmp(network->rows[1].value, "4.2 Mbps · tested ", 18), "speed result", "text");
  expect_text(network->footnote, "Enough for logos, updates and voice search.", "speed note");
  status.speed.megabits_per_second = 1.2;
  ui_health_describe(&status, 1, &health);
  expect_text(network->footnote, "", "a slow line has no note");
  status.speed.state = UI_SPEED_NO_INTERNET;
  ui_health_describe(&status, 1, &health);
  expect_text(network->rows[1].value, "No internet connection", "no internet");
  expect(network->rows[1].needs_attention && !health.rows[5].needs_attention, "no internet",
    "marked on the page only");
}

static void test_signal_groups(void) {
  struct ui_status status = healthy_status();
  struct ui_health health;
  status.signal.groups[1].checked = 0;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[0].value, "Strong on 2 of 3 channel groups", "one group not checked");
  expect(!health.rows[0].needs_attention, "unchecked group", "no warning");
  status.signal.groups[1].checked = 1;
  status.signal.groups[1].errors = 212;
  status.signal.groups[1].bursts = 1;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[0].value, "Strong on all channels", "one short burst of errors");
  status.signal.groups[1].bursts = 30;
  status.signal.groups[1].damaged_minutes = 1;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[0].value, "Unsteady on SBS · check the aerial",
    "one burst of errors is not weak");
  expect(!health.rows[0].needs_attention, "one burst of errors", "no warning");
  status.signal.groups[1].errors = UI_SIGNAL_MANY_ERRORS - 1;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[0].value, "Strong on all channels", "a few errors in an hour");
  status.signal.groups[1].errors = 212;
  status.signal.groups[1].damaged_minutes = 2;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[0].value, "Weak on SBS · check the aerial", "errors make a group weak");
  status.signal.groups[0].strength_percent = 49;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[0].value, "Weak on 7 and SBS · check the aerial", "two weak groups");
  status.signal.groups[2].locked = 0;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[0].value, "Weak on 3 channel groups · check the aerial",
    "no lock counts as weak");
  struct ui_signal_group strong = {.locked = 1, .strength_percent = 50};
  struct ui_signal_group low = {.locked = 1, .strength_percent = 49};
  expect(!ui_signal_weak(&strong) && ui_signal_weak(&low), "weak rule", "50% is strong");
  struct ui_signal_group reported = {.locked = 1, .strength_percent = 56, .errors = 20,
    .bursts = 3};
  expect(ui_signal_unsteady(&reported) && !ui_signal_weak(&reported), "unsteady rule",
    "56% with 20 errors in an hour is not strong");
  reported.damaged_minutes = UI_SIGNAL_WEAK_DAMAGED_MINUTES;
  expect(!ui_signal_unsteady(&reported), "unsteady rule", "weak comes first");
}

static void test_unknown_rows(void) {
  struct ui_status status = {0};
  snprintf(status.version, sizeof status.version, "0.29.1");
  struct ui_health health;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[0].value, "Not read yet", "unknown signal");
  expect_text(health.rows[2].value, "Not read yet", "unknown disk");
  expect_text(health.rows[3].value, "Not read yet", "unknown temperature");
  expect_text(health.rows[4].value, "Not read yet", "unknown guide");
  expect_text(health.rows[6].value, "Not read yet", "unknown tv");
  expect_text(health.rows[7].value, "Up 0 minutes · version 0.29.1", "unknown box");
  for (int i = 0; i < health.count; i++) {
    if (i != 5) expect(!health.rows[i].needs_attention, "unknown rows", health.rows[i].label);
  }
}

static void test_no_tv_channels(void) {
  struct ui_status status = {.no_tv_channels = 1, .sensors.guide_days = -1};
  struct ui_health health;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[0].value, "No TV channels", "signal with no channels");
  expect_text(health.rows[4].value, "No TV channels", "guide with no channels");
  expect(!health.rows[4].needs_attention, "no channels", "an empty guide is no fault");
  status.no_tv_channels = 0;
  ui_health_describe(&status, 1, &health);
  expect_text(health.rows[4].value, "No programmes yet", "guide with channels");
  expect(health.rows[4].needs_attention, "with channels", "an empty guide needs attention");
}

static void test_check_age(void) {
  setenv("TZ", "Australia/Sydney", 1);
  tzset();
  const int64_t now = local_time(2026, 12, 29, 15);
  expect_check_age(now, 0, "Not checked yet");
  expect_check_age(now, now + 1, "Not checked yet");
  expect_check_age(now, now, "Checked today");
  expect_check_age(now, now - 23 * 3600, "Checked today");
  expect_check_age(now, now - 24 * 3600 + 1, "Checked today");
  expect_check_age(now, now - 24 * 3600, "Checked 1 day ago");
  expect_check_age(now, now - 48 * 3600 + 1, "Checked 1 day ago");
  expect_check_age(now, local_time(2026, 12, 24, 15), "Checked 5 days ago");
  expect_check_age(now, local_time(2026, 11, 29, 15), "Checked 30 days ago");
  expect_check_age(now, local_time(2026, 11, 28, 15), "Checked 1 month ago");
  expect_check_age(now, local_time(2026, 10, 29, 16), "Checked 1 month ago");
  expect_check_age(now, local_time(2026, 10, 29, 15), "Checked 2 months ago");
  expect_check_age(now, local_time(2026, 1, 29, 15), "Checked 11 months ago");
  expect_check_age(now, local_time(2025, 12, 29, 16), "Checked 11 months ago");
  expect_check_age(now, local_time(2025, 12, 29, 15), "Checked 1 year ago");
  expect_check_age(now, local_time(2024, 12, 29, 16), "Checked 1 year ago");
  expect_check_age(now, local_time(2024, 12, 29, 15), "Checked 2 years ago");
  expect_check_age(local_time(2026, 3, 3, 12), local_time(2026, 1, 31, 12), "Checked 1 month ago");
  expect_check_age(local_time(2026, 10, 4, 12), local_time(2026, 10, 3, 12), "Checked 1 day ago");
  expect_check_age(local_time(2026, 10, 7, 12), local_time(2026, 10, 2, 12), "Checked 5 days ago");
  expect_check_age(local_time(2026, 4, 5, 11), local_time(2026, 4, 4, 12), "Checked today");
  expect_check_age(local_time(2026, 4, 5, 12), local_time(2026, 4, 4, 12), "Checked 1 day ago");
  setenv("TZ", "UTC", 1);
  tzset();
}

static int64_t local_time(int year, int month, int day, int hour) {
  struct tm local = {.tm_year = year - 1900, .tm_mon = month - 1, .tm_mday = day, .tm_hour = hour,
    .tm_isdst = -1};
  return (int64_t)mktime(&local);
}

static void expect_check_age(int64_t now, int64_t then, const char *wanted) {
  char text[UI_TEXT];
  ui_health_describe_check(now, then, text, sizeof text);
  expect_text(text, wanted, "check age");
}

static void test_json(void) {
  struct ui_status status = healthy_status();
  snprintf(status.sensors.tv_name, sizeof status.sensors.tv_name, "Lounge \"TV\"");
  snprintf(status.sensors.disk_model, sizeof status.sensors.disk_model, "WD · 1.00TB");
  status.sensors.temperatures.hours_with_data = 24;
  for (int i = 0; i < UI_TEMPERATURE_HOURS; i++) {
    status.sensors.temperatures.disk_hourly[i] = 100 + i;
    status.sensors.temperatures.box_hourly[i] = 100 + i;
  }
  char text[1400];
  sensors_json_of(&status.sensors, text, sizeof text);
  cJSON *json = cJSON_Parse(text);
  expect(json != NULL, "sensors json", "parses");
  const cJSON *disk = cJSON_GetObjectItemCaseSensitive(json, "disk");
  const cJSON *hours = cJSON_GetObjectItemCaseSensitive(disk, "hours");
  expect(cJSON_IsNumber(hours) && hours->valueint == 74431, "sensors json", "disk hours");
  const cJSON *tv = cJSON_GetObjectItemCaseSensitive(json, "tv");
  const cJSON *name = cJSON_GetObjectItemCaseSensitive(tv, "name");
  expect(cJSON_IsString(name) && !strchr(name->valuestring, '"'), "sensors json", "safe name");
  const cJSON *temperatures = cJSON_GetObjectItemCaseSensitive(json, "temperatures");
  const cJSON *disk_hourly = cJSON_GetObjectItemCaseSensitive(temperatures, "disk_hourly");
  const cJSON *box_hourly = cJSON_GetObjectItemCaseSensitive(temperatures, "box_hourly");
  expect(cJSON_GetArraySize(disk_hourly) == UI_TEMPERATURE_HOURS, "sensors json", "disk hourly");
  expect(cJSON_GetArrayItem(box_hourly, 23)->valueint == 123, "sensors json", "last box hour");
  const cJSON *froze = cJSON_GetObjectItemCaseSensitive(json, "restarted_after_freezing");
  expect(cJSON_IsNumber(froze) && froze->valueint == 0, "sensors json", "no freeze restart");
  expect(strlen(text) < 1100, "sensors json", "fits the status reply");
  cJSON_Delete(json);
}

static const char *box_detail_value(const struct ui_health *health, const char *label) {
  for (int row = 0; row < health->count; row++) {
    if (strcmp(health->rows[row].label, "Box")) continue;
    const struct ui_health_detail *detail = &health->details[row];
    for (int i = 0; i < detail->count; i++) {
      if (!strcmp(detail->rows[i].label, label)) return detail->rows[i].value;
    }
  }
  return NULL;
}

static void test_freeze_restart_row(void) {
  struct ui_status status = healthy_status();
  struct ui_health health;
  ui_health_describe(&status, 1, &health);
  expect(box_detail_value(&health, "Restart cause") == NULL, "freeze restart", "hidden normally");
  status.sensors.restarted_after_freezing = 1;
  ui_health_describe(&status, 1, &health);
  const char *cause = box_detail_value(&health, "Restart cause");
  expect(cause && !strcmp(cause, "Restarted after freezing"), "freeze restart", "shown after reset");
}

static void test_wifi_network(void) {
  struct ui_status status = healthy_status();
  status.network.kind = UI_NETWORK_WIFI;
  status.network.bars = 4;
  snprintf(status.network.ssid, sizeof status.network.ssid, "Home");
  struct ui_health health;
  ui_health_describe(&status, 1, &health);
  expect(health.details[5].count == 7, "wifi network", "row count");
  expect_text(health.details[5].rows[1].value, "Home", "wifi name");
  expect_text(health.details[5].rows[2].value, "Excellent", "wifi signal");
  expect_text(health.details[5].rows[6].value, "http://192.168.1.50", "web app");
}

static void test_history_ring(void) {
  unlink(history_path());
  for (int i = 0; i < 5; i++) {
    const struct temperature_sample sample = {1000 + i, TEMPERATURE_DISK, (int8_t)(50 + i), 0};
    expect(temperature_history_add(history_path(), sample) == 0, "history ring", "adds");
  }
  struct temperature_sample samples[10];
  const int count = temperature_history_read(history_path(), samples, 10);
  expect(count == 5, "history ring", "count");
  expect(samples[0].time == 1000 && samples[4].celsius == 54, "history ring", "order");
  unlink(history_path());
}

static void test_history_wrap(void) {
  unlink(history_path());
  const int extra = 10;
  for (int i = 0; i < TEMPERATURE_HISTORY_CAPACITY + extra; i++) {
    const struct temperature_sample sample = {(uint32_t)i, TEMPERATURE_BOX, 60, 0};
    temperature_history_add(history_path(), sample);
  }
  static struct temperature_sample samples[TEMPERATURE_HISTORY_CAPACITY];
  const int count = temperature_history_read(history_path(), samples, TEMPERATURE_HISTORY_CAPACITY);
  expect(count == TEMPERATURE_HISTORY_CAPACITY, "history wrap", "full");
  expect(samples[0].time == (uint32_t)extra, "history wrap", "oldest dropped");
  expect(samples[count - 1].time == TEMPERATURE_HISTORY_CAPACITY + extra - 1, "history wrap",
    "newest kept");
  FILE *file = fopen(history_path(), "rb");
  fseek(file, 0, SEEK_END);
  const long size = ftell(file);
  fclose(file);
  expect(size < 16384, "history wrap", "fixed size");
  unlink(history_path());
}

static void test_history_damaged(void) {
  FILE *file = fopen(history_path(), "wb");
  fputs("not a history file at all", file);
  fclose(file);
  struct temperature_sample samples[4];
  expect(temperature_history_read(history_path(), samples, 4) == 0, "history damaged", "ignored");
  const struct temperature_sample sample = {77, TEMPERATURE_DISK, 51, 0};
  expect(temperature_history_add(history_path(), sample) == 0, "history damaged", "restarts");
  expect(temperature_history_read(history_path(), samples, 4) == 1, "history damaged", "one sample");
  unlink(history_path());
}

static void test_history_summary(void) {
  const int64_t now = 1797595700;
  const int64_t today_start = now - 10 * 3600;
  const struct temperature_sample samples[] = {
    {(uint32_t)(now - 8 * 86400), TEMPERATURE_DISK, 70, 0},
    {(uint32_t)(now - 20 * 3600), TEMPERATURE_DISK, 47, 0},
    {(uint32_t)(now - 9 * 3600), TEMPERATURE_DISK, 49, 0},
    {(uint32_t)(now - 2 * 3600), TEMPERATURE_DISK, 53, 0},
    {(uint32_t)(now - 2 * 3600 + 600), TEMPERATURE_BOX, 62, 0},
    {(uint32_t)(now - 2 * 3600 + 1200), TEMPERATURE_BOX, 64, 0},
    {(uint32_t)(now - 60), TEMPERATURE_DISK, 52, 0},
  };
  struct ui_temperature_history history;
  temperature_history_summarise(samples, sizeof samples / sizeof samples[0], now, today_start,
    &history);
  expect(history.disk_hourly[UI_TEMPERATURE_HOURS - 1] == 52, "history summary", "current hour");
  expect(history.disk_hourly[UI_TEMPERATURE_HOURS - 2] == 53, "history summary", "two hours ago");
  expect(history.box_hourly[UI_TEMPERATURE_HOURS - 2] == 64, "history summary", "box hour maximum");
  expect(history.disk_hourly[4] == 47, "history summary", "twenty hours ago");
  expect(history.hours_with_data == 4, "history summary", "hours with data");
  expect(history.disk_today.high == 53 && history.disk_today.low == 49, "history summary",
    "today disk range");
  expect(history.box_today.high == 64 && history.box_today.low == 62, "history summary",
    "today box range");
}

static void test_history_trend(void) {
  const int64_t now = 1797595700;
  struct temperature_sample samples[16];
  int count = 0;
  for (int day = 2; day <= 6; day++) {
    samples[count++] = (struct temperature_sample){(uint32_t)(now - day * 86400), TEMPERATURE_DISK, 49, 0};
  }
  samples[count++] = (struct temperature_sample){(uint32_t)(now - 3600), TEMPERATURE_DISK, 53, 0};
  struct ui_temperature_history history;
  temperature_history_summarise(samples, count, now, now - 3600, &history);
  expect(history.disk_week_change == 4, "history trend", "warmer by 4");
  samples[count - 1].celsius = 51;
  temperature_history_summarise(samples, count, now, now - 3600, &history);
  expect(history.disk_week_change == 0, "history trend", "small change hidden");
  temperature_history_summarise(samples + 4, 2, now, now - 3600, &history);
  expect(history.disk_week_change == 0, "history trend", "too little history");
}

static const char *history_path(void) {
  static char path[64];
  if (!path[0]) snprintf(path, sizeof path, "build/tests/temperature-%d.history", (int)getpid());
  return path;
}

static struct ui_status healthy_status(void) {
  struct ui_status status = {0};
  snprintf(status.version, sizeof status.version, "0.29.1");
  snprintf(status.address, sizeof status.address, "192.168.1.50");
  status.network.kind = UI_NETWORK_ETHERNET;
  status.disk_free_gb = 907;
  status.disk_total_gb = 1000;
  status.signal.count = 3;
  const char *names[] = {"7", "SBS", "10"};
  for (int i = 0; i < 3; i++) {
    struct ui_signal_group *group = &status.signal.groups[i];
    group->checked = group->locked = 1;
    group->strength_percent = 94;
    snprintf(group->name, sizeof group->name, "%s", names[i]);
  }
  struct ui_sensors *sensors = &status.sensors;
  sensors->signal_read = 1;
  for (int i = 0; i < UI_TUNERS; i++) {
    sensors->signal_percent[i] = 94;
    sensors->quality_percent[i] = 100;
  }
  sensors->recording_gb_per_hour = 1.97;
  sensors->recording_count = 33;
  sensors->disk_checked = 1;
  sensors->disk_passed = 1;
  sensors->disk_hours = 74431;
  sensors->disk_starts = 1406;
  sensors->disk_celsius = 52;
  sensors->guide_programmes = 10607;
  sensors->guide_days = 7.8;
  sensors->tv_connected = 1;
  sensors->tv_lines = 720;
  snprintf(sensors->tv_name, sizeof sensors->tv_name, "Panasonic");
  snprintf(sensors->tv_model, sizeof sensors->tv_model, "Panasonic TH-55");
  sensors->tv_hertz = 50;
  sensors->uptime_seconds = 3 * 86400 + 500;
  status.now = 1797595700;
  return status;
}

static char *read_file(const char *path) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  char *text = calloc(1, 65536);
  if (text) fread(text, 1, 65535, file);
  fclose(file);
  return text;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static void expect_text(const char *actual, const char *wanted, const char *test) {
  if (!strcmp(actual, wanted)) return;
  failures++;
  printf("FAIL %s: got \"%s\", wanted \"%s\"\n", test, actual, wanted);
}
