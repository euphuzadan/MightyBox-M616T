#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "sensor_readings.h"

#define BYTES_PER_GB 1e9
#define SECONDS_PER_HOUR 3600.0
#define SECONDS_PER_DAY 86400.0
#define MINIMUM_SAMPLE_SECONDS 3600.0
#define ATTRIBUTE_HOURS 9
#define ATTRIBUTE_POWER_CYCLES 12
#define ATTRIBUTE_REALLOCATED 5
#define ATTRIBUTE_PENDING 197
#define ATTRIBUTE_TEMPERATURE 194
#define ATTRIBUTE_LINK_ERRORS 199
#define SANE_LOWEST_CELSIUS 20
#define SANE_HIGHEST_CELSIUS 150
#define MONITOR_NAME_LIMIT 13
#define HD_SYSTEM_720P_50HZ 5
#define HD_SYSTEM_720P_60HZ 6
#define HD_SYSTEM_1080I_50HZ 7
#define HD_SYSTEM_1080P_50HZ 13
#define HD_SYSTEM_2160P_50HZ 17
#define HD_SYSTEM_2160P_60HZ 18
#define HEALTH_LINE "self-assessment test result:"

struct maker {
  const char *code;
  const char *name;
};

static const struct maker makers[] = {
  {"MEI", "Panasonic"}, {"SNY", "Sony"}, {"SAM", "Samsung"}, {"SEC", "Samsung"},
  {"GSM", "LG"}, {"LGE", "LG"}, {"PHL", "Philips"}, {"TCL", "TCL"}, {"HEC", "Hisense"},
  {"HSE", "Hisense"}, {"SHP", "Sharp"}, {"TSB", "Toshiba"}, {"VIZ", "Vizio"},
  {"SKW", "Skyworth"}, {"HRE", "Haier"}, {"JVC", "JVC"}, {"PIO", "Pioneer"},
  {"DEL", "Dell"}, {"ACR", "Acer"}, {"AOC", "AOC"}, {"BNQ", "BenQ"}, {"HWP", "HP"},
  {"ENC", "Eizo"}, {"NEC", "NEC"}, {"AUS", "Asus"}, {"APP", "Apple"},
};

static const char *maker_name_of(const char *maker_code);
static void clean_monitor_name(const char *monitor_name, char *out, size_t size);
static void read_attribute(const char *line, struct smart_report *report);
static void read_model(const char *line, const char *field, char *model, size_t size,
  int replace);
static void read_capacity(const char *line, char *amount, size_t size);
static const char *field_value(const char *line, const char *field);
static void trim_copy(const char *start, size_t length, char *out, size_t size);
static double entry_seconds(const cJSON *entry);
static void json_safe_copy(const char *text, char *out, size_t size);
static void temperatures_json_of(const struct ui_temperature_history *history, char *out,
  size_t size);
static void hourly_json_of(const int *hourly, char *out, size_t size);
static int is_hd_channel(const char *name);

int smart_parse(const char *text, struct smart_report *report) {
  memset(report, 0, sizeof *report);
  if (!text || !strstr(text, HEALTH_LINE)) return 1;
  report->passed = strstr(strstr(text, HEALTH_LINE), "PASSED") != NULL;
  char capacity[24] = {0};
  const char *line = text;
  while (*line) {
    read_model(line, "Model Family:", report->model, sizeof report->model, 1);
    read_model(line, "Device Model:", report->model, sizeof report->model, 0);
    read_capacity(line, capacity, sizeof capacity);
    read_attribute(line, report);
    const char *next = strchr(line, '\n');
    if (!next) break;
    line = next + 1;
  }
  const size_t length = strlen(report->model);
  if (length && capacity[0]) {
    snprintf(report->model + length, sizeof report->model - length, " · %s", capacity);
  }
  return 0;
}

struct recording_rate recording_rate_of(const cJSON *finished) {
  struct recording_rate rate = {0};
  const cJSON *entries = cJSON_GetObjectItemCaseSensitive(finished, "entries");
  const cJSON *total = cJSON_GetObjectItemCaseSensitive(finished, "total");
  rate.count = cJSON_IsNumber(total) ? total->valueint : cJSON_GetArraySize(entries);
  double hd_bytes = 0, hd_seconds = 0, all_bytes = 0, all_seconds = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    const cJSON *size = cJSON_GetObjectItemCaseSensitive(entry, "filesize");
    const double seconds = entry_seconds(entry);
    if (!cJSON_IsNumber(size) || size->valuedouble <= 0 || seconds <= 0) continue;
    all_bytes += size->valuedouble;
    all_seconds += seconds;
    const cJSON *channel = cJSON_GetObjectItemCaseSensitive(entry, "channelname");
    if (!cJSON_IsString(channel) || !is_hd_channel(channel->valuestring)) continue;
    hd_bytes += size->valuedouble;
    hd_seconds += seconds;
  }
  if (hd_seconds >= MINIMUM_SAMPLE_SECONDS) {
    rate.gb_per_hour = hd_bytes / BYTES_PER_GB / (hd_seconds / SECONDS_PER_HOUR);
  } else if (all_seconds >= MINIMUM_SAMPLE_SECONDS) {
    rate.gb_per_hour = all_bytes / BYTES_PER_GB / (all_seconds / SECONDS_PER_HOUR);
  }
  return rate;
}

double guide_days_ahead(const cJSON *latest_event, double now) {
  const cJSON *count = cJSON_GetObjectItemCaseSensitive(latest_event, "totalCount");
  if (!cJSON_IsNumber(count)) return 0;
  if (count->valueint <= 0) return -1;
  const cJSON *entries = cJSON_GetObjectItemCaseSensitive(latest_event, "entries");
  const cJSON *stop = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(entries, 0), "stop");
  if (!cJSON_IsNumber(stop)) return 0;
  const double days = (stop->valuedouble - now) / SECONDS_PER_DAY;
  return days > 0 ? days : -1;
}

int box_celsius_of(int raw) {
  if (raw >= SANE_LOWEST_CELSIUS && raw <= SANE_HIGHEST_CELSIUS) return raw;
  const int celsius = (int)lround(raw / 1000.0);
  const int millidegrees = raw >= 1000 * SANE_LOWEST_CELSIUS && raw <= 1000 * SANE_HIGHEST_CELSIUS;
  return millidegrees ? celsius : 0;
}

void tv_name_of(const char *maker_code, const char *monitor_name, char *out, size_t size) {
  const char *maker = maker_name_of(maker_code);
  if (maker) {
    snprintf(out, size, "%s", maker);
    return;
  }
  clean_monitor_name(monitor_name, out, size);
}

void tv_model_of(const char *maker_code, const char *monitor_name, char *out, size_t size) {
  const char *maker = maker_name_of(maker_code);
  char model[UI_TEXT];
  clean_monitor_name(monitor_name, model, sizeof model);
  if (!maker) snprintf(out, size, "%s", model);
  else if (!model[0] || !strncasecmp(model, maker, strlen(maker))) {
    snprintf(out, size, "%s", model[0] ? model : maker);
  } else snprintf(out, size, "%s %s", maker, model);
}

int picture_hertz_of(int hd_system) {
  if (hd_system == HD_SYSTEM_720P_50HZ) return 50;
  if (hd_system == HD_SYSTEM_1080I_50HZ) return 50;
  if (hd_system == HD_SYSTEM_1080P_50HZ) return 50;
  if (hd_system == HD_SYSTEM_2160P_50HZ) return 50;
  if (hd_system == HD_SYSTEM_720P_60HZ) return 60;
  if (hd_system == HD_SYSTEM_2160P_60HZ) return 60;
  return 0;
}

int picture_lines_of(int height) {
  const int known[] = {480, 576, 720, 1080, 2160};
  for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) {
    if (height == known[i]) return height;
  }
  return 0;
}

void sensors_json_of(const struct ui_sensors *s, char *out, size_t size) {
  char model[UI_TEXT];
  char tv_name[UI_TEXT];
  char tv_model[UI_TEXT];
  json_safe_copy(s->disk_model, model, sizeof model);
  json_safe_copy(s->tv_name, tv_name, sizeof tv_name);
  json_safe_copy(s->tv_model, tv_model, sizeof tv_model);
  snprintf(out, size,
    "{\"signal_percent\":[%d,%d,%d,%d],\"quality_percent\":[%d,%d,%d,%d],"
    "\"recording_gb_per_hour\":%.2f,\"recordings\":%d,"
    "\"disk\":{\"checked\":%d,\"passed\":%d,\"hours\":%ld,\"power_cycles\":%ld,"
    "\"worn_sectors\":%ld,\"new_link_errors\":%ld,\"link_resets\":%ld,\"celsius\":%d,\"model\":\"%s\"},"
    "\"box_celsius\":%d,\"guide_programmes\":%d,\"guide_days\":%.2f,"
    "\"tv\":{\"connected\":%d,\"lines\":%d,\"hertz\":%d,\"name\":\"%s\",\"model\":\"%s\","
    "\"hdmi_control_down_seconds\":%ld},"
    "\"uptime_seconds\":%ld,\"restarted_after_freezing\":%d,",
    s->signal_percent[0], s->signal_percent[1], s->signal_percent[2], s->signal_percent[3],
    s->quality_percent[0], s->quality_percent[1], s->quality_percent[2], s->quality_percent[3],
    s->recording_gb_per_hour, s->recording_count, s->disk_checked, s->disk_passed, s->disk_hours,
    s->disk_starts, s->disk_worn_sectors, s->disk_new_link_errors, s->disk_link_resets,
    s->disk_celsius, model,
    s->box_celsius, s->guide_programmes, s->guide_days, s->tv_connected, s->tv_lines, s->tv_hertz, tv_name, tv_model,
    s->cec_down_seconds,
    s->uptime_seconds, s->restarted_after_freezing);
  const size_t used = strlen(out);
  if (used < size) temperatures_json_of(&s->temperatures, out + used, size - used);
}

static const char *maker_name_of(const char *maker_code) {
  for (size_t i = 0; i < sizeof makers / sizeof makers[0]; i++) {
    if (!strncmp(maker_code, makers[i].code, 3)) return makers[i].name;
  }
  return NULL;
}

static void clean_monitor_name(const char *monitor_name, char *out, size_t size) {
  size_t length = 0;
  while (length < MONITOR_NAME_LIMIT && monitor_name[length] && monitor_name[length] != '\n') {
    length++;
  }
  trim_copy(monitor_name, length, out, size);
  for (char *at = out; *at; at++) {
    if (!isprint((unsigned char)*at)) *at = ' ';
  }
}

static void read_attribute(const char *line, struct smart_report *report) {
  int id = 0;
  char raw[32] = {0};
  if (sscanf(line, " %d %*s %*s %*s %*s %*s %*s %*s %*s %31s", &id, raw) != 2) return;
  const long value = strtol(raw, NULL, 10);
  if (id == ATTRIBUTE_HOURS) report->hours = value;
  if (id == ATTRIBUTE_POWER_CYCLES) report->power_cycles = value;
  if (id == ATTRIBUTE_REALLOCATED) report->reallocated = value;
  if (id == ATTRIBUTE_PENDING) report->pending = value;
  if (id == ATTRIBUTE_LINK_ERRORS) report->link_errors = value;
  if (id == ATTRIBUTE_TEMPERATURE) report->celsius = (int)value;
}

static void read_model(const char *line, const char *field, char *model, size_t size,
  int replace) {
  const char *value = field_value(line, field);
  if (!value || (model[0] && !replace)) return;
  size_t length = strcspn(value, "\n(");
  trim_copy(value, length, model, size);
}

static void read_capacity(const char *line, char *amount, size_t size) {
  const char *value = field_value(line, "User Capacity:");
  const char *open = value ? strchr(value, '[') : NULL;
  const char *close = open ? strchr(open, ']') : NULL;
  const char *line_end = strchr(line, '\n');
  if (!close || (line_end && close > line_end)) return;
  size_t used = 0;
  for (const char *at = open + 1; at < close && used + 1 < size; at++) {
    if (*at != ' ') amount[used++] = *at;
  }
  amount[used] = 0;
}

static const char *field_value(const char *line, const char *field) {
  const size_t length = strlen(field);
  if (strncmp(line, field, length)) return NULL;
  const char *value = line + length;
  while (*value == ' ' || *value == '\t') value++;
  return value;
}

static void trim_copy(const char *start, size_t length, char *out, size_t size) {
  while (length > 0 && isspace((unsigned char)start[length - 1])) length--;
  while (length > 0 && isspace((unsigned char)*start)) {
    start++;
    length--;
  }
  if (length >= size) length = size - 1;
  memcpy(out, start, length);
  out[length] = 0;
}

static double entry_seconds(const cJSON *entry) {
  const cJSON *start = cJSON_GetObjectItemCaseSensitive(entry, "start_real");
  const cJSON *stop = cJSON_GetObjectItemCaseSensitive(entry, "stop_real");
  if (!cJSON_IsNumber(start) || !cJSON_IsNumber(stop)) return 0;
  return stop->valuedouble - start->valuedouble;
}

static int is_hd_channel(const char *name) {
  const char *found = strstr(name, "HD");
  if (!found) return 0;
  const int starts_word = found == name || found[-1] == ' ' || isdigit((unsigned char)found[-1]);
  return starts_word && (found[2] == 0 || found[2] == ' ');
}

static void json_safe_copy(const char *text, char *out, size_t size) {
  snprintf(out, size, "%s", text);
  for (char *at = out; *at; at++) {
    if (*at == '"' || *at == '\\' || (unsigned char)*at < ' ') *at = ' ';
  }
}

static void temperatures_json_of(const struct ui_temperature_history *history, char *out,
  size_t size) {
  char disk[UI_TEMPERATURE_HOURS * 5];
  char box[UI_TEMPERATURE_HOURS * 5];
  hourly_json_of(history->disk_hourly, disk, sizeof disk);
  hourly_json_of(history->box_hourly, box, sizeof box);
  snprintf(out, size,
    "\"temperatures\":{\"hours_with_data\":%d,\"disk_hourly\":[%s],\"box_hourly\":[%s]}}",
    history->hours_with_data, disk, box);
}

static void hourly_json_of(const int *hourly, char *out, size_t size) {
  size_t used = 0;
  out[0] = 0;
  for (int i = 0; i < UI_TEMPERATURE_HOURS && used < size; i++) {
    used += (size_t)snprintf(out + used, size - used, "%s%d", i ? "," : "", hourly[i]);
  }
}
