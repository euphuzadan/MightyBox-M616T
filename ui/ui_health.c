#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ui.h"

#define TYPICAL_HD_GB_PER_HOUR 2.0
#define HOT_DISK_CELSIUS 60
#define HOT_BOX_CELSIUS 90
#define SHORT_GUIDE_DAYS 2
#define LINK_ERRORS_WORTH_A_WARNING 10
#define HOURS_PER_YEAR 8766.0
#define DAY_SECONDS 86400
#define DAYS_SHOWN_AS_DAYS 30
#define ENOUGH_MEGABITS 2
#define HOURS_PER_MONTH 730.5
#define TVHEADEND_PORT 9981
#define GUIDE_GAPS_NOTE "You can still watch and record these channels."
#define GUIDE_SCHEDULE_NOTE "Updates from the TV signal at 2am and 2pm"
#define COPY_ADVICE "copy recordings you want to keep"

static void describe_signal(const struct ui_status *status, struct ui_health *health);
static void name_groups(const char *word, const struct ui_signal_group *const *groups, int count,
  struct ui_health_row *row);
static void describe_space(const struct ui_status *status, struct ui_health *health);
static void describe_disk(const struct ui_status *status, struct ui_health *health);
static void describe_temperature(const struct ui_status *status, struct ui_health *health);
static void describe_guide(const struct ui_status *status, struct ui_health *health);
static void describe_network(const struct ui_status *status, struct ui_health *health);
static void describe_network_detail(const struct ui_status *status,
  struct ui_health_detail *detail);
static void describe_tv(const struct ui_status *status, int tv_power_control,
  struct ui_health *health);
static void describe_tv_detail(const struct ui_sensors *sensors, int tv_power_control,
  struct ui_health_detail *detail);
static void describe_temperature_detail(const struct ui_sensors *sensors,
  struct ui_health_detail *detail);
static void describe_guide_detail(const struct ui_status *status, struct ui_health_detail *detail);
static void describe_guide_gaps_detail(const struct ui_guide_gaps *gaps,
  struct ui_health_detail *detail);
static void name_guide_gaps(const struct ui_guide_gaps *gaps, char *out, size_t size);
static void describe_unread(struct ui_health_detail *detail, const char *label, const char *value);
static void describe_picture(const struct ui_sensors *sensors, char *out, size_t size);
static void describe_current_temperatures(const struct ui_sensors *sensors, char *out, size_t size);
static void describe_range_end(const struct ui_temperature_history *history, int highest,
  char *out, size_t size);
static const char *cec_reply_text(enum ui_cec_reply reply);
static void describe_box(const struct ui_status *status, struct ui_health *health);
static void describe_space_detail(const struct ui_status *status, double hours_left, int used,
  struct ui_health_detail *detail);
static void describe_disk_detail(const struct ui_sensors *sensors, const char *health_text,
  struct ui_health_detail *detail);
static enum ui_disk_verdict disk_verdict(const struct ui_sensors *sensors, int needs_attention);
static struct ui_health_row *add_row(struct ui_health *health, const char *label);
static void describe_speed_result(const struct ui_status *status, struct ui_health_row *row);
static struct ui_health_detail *start_detail(struct ui_health *health, const char *title);
static struct ui_health_row *add_detail_row(struct ui_health_detail *detail, const char *label);
static const char *wifi_word(int bars);
static void describe_speed(const struct ui_status *status, struct ui_health_detail *detail);
static void format_time(const struct tm *local, int clock_24_hour, char *out, size_t size);
static const char *picture_format(int lines);
static long rounded_hours(double hours);
static void describe_use(long hours, char *out, size_t size);
static void describe_halves(double value, const char *unit, char *out, size_t size);
static void describe_duration(long seconds, char *out, size_t size);
static void describe_last_restart(const struct ui_status *status, char *out, size_t size);
static void group_thousands(long value, char *out, size_t size);
static const char *plural(long count);
static long whole_months(const struct tm *from, const struct tm *to);

void ui_health_describe(const struct ui_status *status, int tv_power_control,
  struct ui_health *health) {
  memset(health, 0, sizeof *health);
  describe_signal(status, health);
  describe_space(status, health);
  describe_disk(status, health);
  describe_temperature(status, health);
  describe_guide(status, health);
  describe_network(status, health);
  describe_tv(status, tv_power_control, health);
  describe_box(status, health);
}

int ui_signal_weak(const struct ui_signal_group *group) {
  return !group->locked || group->strength_percent < UI_SIGNAL_WEAK_PERCENT ||
    group->damaged_minutes >= UI_SIGNAL_WEAK_DAMAGED_MINUTES;
}

int ui_signal_unsteady(const struct ui_signal_group *group) {
  return !ui_signal_weak(group) && ui_signal_breaks_up(group->errors, group->bursts);
}

int ui_signal_breaks_up(int errors, int bursts) {
  return errors >= UI_SIGNAL_MANY_ERRORS && bursts >= UI_SIGNAL_MANY_BURSTS;
}

const char *ui_signal_unread_words(const struct ui_status *status) {
  return status->no_tv_channels ? UI_NO_TV_CHANNELS : "Not read yet";
}

static void describe_signal(const struct ui_status *status, struct ui_health *health) {
  const struct ui_signal *signal = &status->signal;
  struct ui_health_row *row = add_row(health, "Signal");
  start_detail(health, "Signal")->shows_signal = 1;
  const struct ui_signal_group *weak[UI_SIGNAL_GROUPS];
  const struct ui_signal_group *unsteady[UI_SIGNAL_GROUPS];
  int weak_count = 0;
  int unsteady_count = 0;
  int checked = 0;
  for (int i = 0; i < signal->count; i++) {
    const struct ui_signal_group *group = &signal->groups[i];
    if (!group->checked) continue;
    checked++;
    if (ui_signal_weak(group)) {
      weak[weak_count++] = group;
    }
    if (ui_signal_unsteady(group)) unsteady[unsteady_count++] = group;
  }
  row->needs_attention = weak_count > 0;
  if (!checked) {
    snprintf(row->value, sizeof row->value, "%s", ui_signal_unread_words(status));
  } else if (weak_count) {
    name_groups("Weak", weak, weak_count, row);
  } else if (unsteady_count) {
    name_groups("Unsteady", unsteady, unsteady_count, row);
  } else if (checked == signal->count) {
    snprintf(row->value, sizeof row->value, "Strong on all channels");
  } else {
    snprintf(row->value, sizeof row->value, "Strong on %d of %d channel groups", checked,
      signal->count);
  }
}

static void name_groups(const char *word, const struct ui_signal_group *const *groups, int count,
  struct ui_health_row *row) {
  if (count == 1) {
    snprintf(row->value, sizeof row->value, "%s on %.40s · check the aerial", word,
      groups[0]->name);
  } else if (count == 2) {
    snprintf(row->value, sizeof row->value, "%s on %.24s and %.24s · check the aerial", word,
      groups[0]->name, groups[1]->name);
  } else {
    snprintf(row->value, sizeof row->value, "%s on %d channel groups · check the aerial", word,
      count);
  }
}

static void describe_space(const struct ui_status *status, struct ui_health *health) {
  struct ui_health_row *row = add_row(health, "Disk space");
  struct ui_health_detail *detail = start_detail(health, "Disk space");
  if (status->disk_total_gb <= 0) {
    snprintf(row->value, sizeof row->value, "Not read yet");
    describe_unread(detail, "Free", "Not read yet");
    return;
  }
  const int used = (int)lround(100 * (1 - status->disk_free_gb / status->disk_total_gb));
  const double hours_left = status->disk_free_gb / ui_hd_gb_per_hour(&status->sensors);
  row->meter_percent = used;
  row->needs_attention = hours_left < UI_LOW_SPACE_HOURS;
  if (row->needs_attention) {
    snprintf(row->value, sizeof row->value, "Room for only about %ld hours of HD",
      rounded_hours(hours_left));
  } else {
    snprintf(row->value, sizeof row->value, "Room for about %ld hours of HD · %d%% used",
      rounded_hours(hours_left), used);
  }
  describe_space_detail(status, hours_left, used, detail);
}

static void describe_space_detail(const struct ui_status *status, double hours_left, int used,
  struct ui_health_detail *detail) {
  const struct ui_sensors *sensors = &status->sensors;
  detail->shows_space_chart = 1;
  detail->used_percent = used;
  detail->space_low = hours_left < UI_LOW_SPACE_HOURS;
  struct ui_health_row *free_space = add_detail_row(detail, "Free");
  snprintf(free_space->value, sizeof free_space->value, "%.0fGB of %.0fGB", status->disk_free_gb,
    status->disk_total_gb);
  struct ui_health_row *left = add_detail_row(detail, "Room for");
  snprintf(left->value, sizeof left->value, "%s %ld hours of HD",
    hours_left < UI_LOW_SPACE_HOURS ? "Only about" : "About", rounded_hours(hours_left));
  left->needs_attention = hours_left < UI_LOW_SPACE_HOURS;
  struct ui_health_row *rate = add_detail_row(detail, "HD uses");
  snprintf(rate->value, sizeof rate->value, "About %.1fGB an hour%s", ui_hd_gb_per_hour(sensors),
    sensors->recording_gb_per_hour > 0 ? "" : " (typical)");
  struct ui_health_row *count = add_detail_row(detail, "Recordings");
  snprintf(count->value, sizeof count->value, "%d", sensors->recording_count);
  if (left->needs_attention) {
    struct ui_health_row *advice = add_detail_row(detail, "To free space");
    snprintf(advice->value, sizeof advice->value, "Delete old recordings");
  }
}

static void describe_disk(const struct ui_status *status, struct ui_health *health) {
  const struct ui_sensors *sensors = &status->sensors;
  struct ui_health_row *row = add_row(health, "Disk health");
  struct ui_health_detail *detail = start_detail(health, "Disk health");
  if (sensors->disk_checked <= 0) {
    const char *state = sensors->disk_checked < 0 ? "Not available" : "Not read yet";
    snprintf(row->value, sizeof row->value, "%s", state);
    describe_unread(detail, "Health", state);
    return;
  }
  char use[UI_TEXT];
  describe_use(sensors->disk_hours, use, sizeof use);
  row->needs_attention = 1;
  const char *health_text = "Good · no worn areas found";
  if (!sensors->disk_passed) {
    health_text = "Failing";
    snprintf(row->value, sizeof row->value, "Failing · " COPY_ADVICE);
  } else if (sensors->disk_worn_sectors > 0) {
    health_text = "Worn areas found";
    snprintf(row->value, sizeof row->value, "Worn areas found · " COPY_ADVICE);
  } else if (sensors->disk_new_link_errors >= LINK_ERRORS_WORTH_A_WARNING) {
    health_text = "Good · connection errors found";
    snprintf(row->value, sizeof row->value, "Good · connection errors since start-up");
  } else {
    row->needs_attention = 0;
    if (sensors->disk_hours >= UI_OLD_DISK_HOURS) health_text = "Good · old, no worn areas found";
    snprintf(row->value, sizeof row->value, "Good · %s", use);
  }
  describe_disk_detail(sensors, health_text, detail);
  detail->rows[0].needs_attention = row->needs_attention;
  detail->rows[0].failing = !sensors->disk_passed;
  detail->disk_verdict = disk_verdict(sensors, row->needs_attention);
}

enum ui_disk_concern ui_disk_concern(const struct ui_sensors *sensors) {
  if (sensors->disk_checked <= 0) return UI_DISK_CONCERN_NONE;
  if (!sensors->disk_passed) return UI_DISK_CONCERN_FAILING;
  if (sensors->disk_worn_sectors > 0) return UI_DISK_CONCERN_WORN;
  if (sensors->disk_hours >= UI_OLD_DISK_HOURS) return UI_DISK_CONCERN_OLD;
  return UI_DISK_CONCERN_NONE;
}

static enum ui_disk_verdict disk_verdict(const struct ui_sensors *sensors, int needs_attention) {
  if (!sensors->disk_passed) return UI_DISK_FAILING;
  if (needs_attention || sensors->disk_celsius >= HOT_DISK_CELSIUS) return UI_DISK_WATCH;
  return UI_DISK_GOOD;
}

static void describe_disk_detail(const struct ui_sensors *sensors, const char *health_text,
  struct ui_health_detail *detail) {
  struct ui_health_row *verdict = add_detail_row(detail, "Health");
  snprintf(verdict->value, sizeof verdict->value, "%s", health_text);
  struct ui_health_row *time_in_use = add_detail_row(detail, "Time in use");
  char hours[UI_TEXT];
  char years[UI_TEXT];
  group_thousands(sensors->disk_hours, hours, sizeof hours);
  describe_halves(sensors->disk_hours / HOURS_PER_YEAR, "year", years, sizeof years);
  snprintf(time_in_use->value, sizeof time_in_use->value, "%s hours, about %s", hours, years);
  time_in_use->needs_attention = sensors->disk_hours >= UI_OLD_DISK_HOURS;
  struct ui_health_row *starts = add_detail_row(detail, "Switched on");
  char count[UI_TEXT];
  group_thousands(sensors->disk_starts, count, sizeof count);
  snprintf(starts->value, sizeof starts->value, "%s time%s", count, plural(sensors->disk_starts));
  if (sensors->disk_worn_sectors > 0) {
    struct ui_health_row *worn = add_detail_row(detail, "Worn areas");
    snprintf(worn->value, sizeof worn->value, "%ld", sensors->disk_worn_sectors);
    worn->needs_attention = 1;
  }
  if (sensors->disk_new_link_errors >= LINK_ERRORS_WORTH_A_WARNING) {
    struct ui_health_row *link = add_detail_row(detail, "Connection errors");
    snprintf(link->value, sizeof link->value, "%ld since start-up", sensors->disk_new_link_errors);
    link->needs_attention = 1;
  }
  if (ui_disk_concern(sensors) != UI_DISK_CONCERN_NONE) {
    struct ui_health_row *advice = add_detail_row(detail, "To be safe");
    snprintf(advice->value, sizeof advice->value, "Copy recordings you need");
  }
  if (sensors->disk_model[0] && detail->count < UI_HEALTH_DETAIL_ROWS) {
    struct ui_health_row *model = add_detail_row(detail, "Drive");
    snprintf(model->value, sizeof model->value, "%s", sensors->disk_model);
  }
}

static void describe_temperature(const struct ui_status *status, struct ui_health *health) {
  const struct ui_sensors *sensors = &status->sensors;
  struct ui_health_row *row = add_row(health, "Temperature");
  describe_temperature_detail(sensors, start_detail(health, "Temperature"));
  const int box_known = sensors->box_celsius > 0;
  const int disk_known = sensors->disk_celsius > 0;
  if (!box_known && !disk_known) {
    snprintf(row->value, sizeof row->value, "Not read yet");
    return;
  }
  const int hot = (disk_known && sensors->disk_celsius >= HOT_DISK_CELSIUS) ||
    (box_known && sensors->box_celsius >= HOT_BOX_CELSIUS);
  char readings[UI_TEXT];
  if (box_known && disk_known) {
    snprintf(readings, sizeof readings, "box %d°C · disk %d°C", sensors->box_celsius,
      sensors->disk_celsius);
  } else if (box_known) {
    snprintf(readings, sizeof readings, "box %d°C", sensors->box_celsius);
  } else {
    snprintf(readings, sizeof readings, "disk %d°C", sensors->disk_celsius);
  }
  row->needs_attention = hot;
  snprintf(row->value, sizeof row->value, "%s · %s%s", hot ? "Hot" : "Normal", readings,
    hot ? " · keep the vents clear" : "");
}

static void describe_guide(const struct ui_status *status, struct ui_health *health) {
  const struct ui_sensors *sensors = &status->sensors;
  struct ui_health_row *row = add_row(health, "Guide");
  describe_guide_detail(status, start_detail(health, "Guide"));
  if (sensors->guide_days < 0) {
    snprintf(row->value, sizeof row->value, "%s",
      status->no_tv_channels ? UI_NO_TV_CHANNELS : "No programmes yet");
    row->needs_attention = !status->no_tv_channels;
    return;
  }
  if (sensors->guide_programmes <= 0) {
    snprintf(row->value, sizeof row->value, "Not read yet");
    return;
  }
  row->needs_attention = sensors->guide_days < SHORT_GUIDE_DAYS;
  if (!row->needs_attention &&
    ui_health_describe_guide_gaps(&status->guide.gaps, row->value, sizeof row->value)) return;
  if (sensors->guide_days >= 2) {
    snprintf(row->value, sizeof row->value, "Programmes for the next %d days",
      (int)sensors->guide_days);
    return;
  }
  const long hours = (long)(sensors->guide_days * 24);
  snprintf(row->value, sizeof row->value, "Programmes for the next %ld hour%s only", hours,
    plural(hours));
}

static void describe_network(const struct ui_status *status, struct ui_health *health) {
  const struct ui_network *network = &status->network;
  struct ui_health_row *row = add_row(health, "Network");
  describe_network_detail(status, start_detail(health, "Network"));
  if (network->kind == UI_NETWORK_ETHERNET) {
    snprintf(row->value, sizeof row->value, "Ethernet · %s", status->address);
    return;
  }
  if (network->kind == UI_NETWORK_WIFI) {
    snprintf(row->value, sizeof row->value, "Wi-Fi · %s · %s",
      network->ssid[0] ? network->ssid : "Hidden network", wifi_word(network->bars));
    row->needs_attention = network->bars <= 1;
    return;
  }
  snprintf(row->value, sizeof row->value, "Not connected");
  row->needs_attention = 1;
}

static void describe_network_detail(const struct ui_status *status,
  struct ui_health_detail *detail) {
  const struct ui_network *network = &status->network;
  struct ui_health_row *kind = add_detail_row(detail, "Connection");
  if (network->kind == UI_NETWORK_NONE) {
    snprintf(kind->value, sizeof kind->value, "Not connected");
    kind->needs_attention = 1;
    return;
  }
  snprintf(kind->value, sizeof kind->value, "%s",
    network->kind == UI_NETWORK_WIFI ? "Wi-Fi" : "Ethernet");
  if (network->kind == UI_NETWORK_WIFI) {
    struct ui_health_row *name = add_detail_row(detail, "Wi-Fi name");
    snprintf(name->value, sizeof name->value, "%s",
      network->ssid[0] ? network->ssid : "Hidden network");
    struct ui_health_row *strength = add_detail_row(detail, "Wi-Fi signal");
    snprintf(strength->value, sizeof strength->value, "%s", wifi_word(network->bars));
    strength->needs_attention = network->bars <= 1;
  }
  describe_speed(status, detail);
  struct ui_health_row *address = add_detail_row(detail, "Box address");
  snprintf(address->value, sizeof address->value, "%s", status->address);
  struct ui_health_row *tvheadend = add_detail_row(detail, "TV service");
  snprintf(tvheadend->value, sizeof tvheadend->value, "%s:%d", status->address, TVHEADEND_PORT);
  tvheadend->muted = 1;
  struct ui_health_row *web_app = add_detail_row(detail, "Web app");
  snprintf(web_app->value, sizeof web_app->value, "http://%s", status->address);
  web_app->muted = 1;
}

static void describe_speed(const struct ui_status *status, struct ui_health_detail *detail) {
  const struct ui_speed *speed = &status->speed;
  struct ui_health_row *row = add_detail_row(detail, "Internet speed");
  detail->shows_speed = 1;
  if (speed->state == UI_SPEED_TESTING) {
    row->busy = 1;
    snprintf(row->value, sizeof row->value, "Testing · %d second%s left", speed->seconds_left,
      plural(speed->seconds_left));
  } else if (speed->state == UI_SPEED_DONE) {
    describe_speed_result(status, row);
    if (speed->megabits_per_second < ENOUGH_MEGABITS) return;
    snprintf(detail->footnote, sizeof detail->footnote,
      "Enough for logos, updates and voice search.");
  } else if (speed->state == UI_SPEED_NO_INTERNET) {
    row->needs_attention = 1;
    snprintf(row->value, sizeof row->value, "No internet connection");
    snprintf(detail->footnote, sizeof detail->footnote,
      "Live TV and recordings work without the internet.");
  } else {
    row->muted = 1;
    snprintf(row->value, sizeof row->value, "Not tested");
  }
}

static void describe_speed_result(const struct ui_status *status, struct ui_health_row *row) {
  const struct ui_speed *speed = &status->speed;
  const int length = snprintf(row->value, sizeof row->value, "%g Mbps",
    speed->megabits_per_second);
  if (speed->tested_at <= 0) return;
  const time_t tested = (time_t)speed->tested_at;
  struct tm local;
  localtime_r(&tested, &local);
  char at[24];
  format_time(&local, status->clock_24_hour, at, sizeof at);
  snprintf(row->value + length, sizeof row->value - (size_t)length, " · tested %s", at);
}

static void describe_tv(const struct ui_status *status, int tv_power_control,
  struct ui_health *health) {
  const struct ui_sensors *sensors = &status->sensors;
  struct ui_health_row *row = add_row(health, "TV");
  describe_tv_detail(sensors, tv_power_control, start_detail(health, "TV"));
  if (sensors->tv_connected < 0) {
    snprintf(row->value, sizeof row->value, "Not connected");
    return;
  }
  const char *format = picture_format(sensors->tv_lines);
  if (sensors->tv_name[0] && format[0]) {
    snprintf(row->value, sizeof row->value, "%s · %s", sensors->tv_name, format);
  } else if (sensors->tv_name[0] || format[0]) {
    snprintf(row->value, sizeof row->value, "%s", sensors->tv_name[0] ? sensors->tv_name : format);
  } else {
    snprintf(row->value, sizeof row->value, sensors->tv_connected ? "Connected" : "Not read yet");
  }
}

static void describe_temperature_detail(const struct ui_sensors *sensors,
  struct ui_health_detail *detail) {
  const struct ui_temperature_history *history = &sensors->temperatures;
  detail->shows_temperature_chart = 1;
  struct ui_health_row *now = add_detail_row(detail, "Now");
  describe_current_temperatures(sensors, now->value, sizeof now->value);
  now->needs_attention = sensors->disk_celsius >= HOT_DISK_CELSIUS ||
    sensors->box_celsius >= HOT_BOX_CELSIUS;
  if (history->disk_today.high || history->box_today.high) {
    struct ui_health_row *high = add_detail_row(detail, "Highest today");
    describe_range_end(history, 1, high->value, sizeof high->value);
    struct ui_health_row *low = add_detail_row(detail, "Lowest today");
    describe_range_end(history, 0, low->value, sizeof low->value);
  }
  if (!history->disk_week_change) return;
  struct ui_health_row *trend = add_detail_row(detail, "This week");
  const int change = history->disk_week_change;
  snprintf(trend->value, sizeof trend->value, "About %d°C %s than last week",
    change > 0 ? change : -change, change > 0 ? "warmer" : "cooler");
}

static void describe_current_temperatures(const struct ui_sensors *sensors, char *out, size_t size) {
  if (sensors->disk_celsius <= 0 && sensors->box_celsius <= 0) {
    snprintf(out, size, "Not read yet");
    return;
  }
  if (sensors->box_celsius > 0 && sensors->disk_celsius > 0) {
    snprintf(out, size, "Box %d°C · disk %d°C", sensors->box_celsius, sensors->disk_celsius);
  } else if (sensors->box_celsius > 0) {
    snprintf(out, size, "Box %d°C", sensors->box_celsius);
  } else {
    snprintf(out, size, "Disk %d°C", sensors->disk_celsius);
  }}

static void describe_range_end(const struct ui_temperature_history *history, int highest,
  char *out, size_t size) {
  const int disk = highest ? history->disk_today.high : history->disk_today.low;
  const int box = highest ? history->box_today.high : history->box_today.low;
  if (disk && box) snprintf(out, size, "Box %d°C · disk %d°C", box, disk);
  else if (box) snprintf(out, size, "Box %d°C", box);
  else snprintf(out, size, "Disk %d°C", disk);
}

static void describe_guide_detail(const struct ui_status *status, struct ui_health_detail *detail) {
  const struct ui_sensors *sensors = &status->sensors;
  struct ui_health_row *updated = add_detail_row(detail, "Last updated");
  if (status->guide.updating) snprintf(updated->value, sizeof updated->value, "Updating now");
  else ui_health_describe_since(status->now, status->guide.updated_at, updated->value, sizeof updated->value);
  updated->value[0] = (char)toupper((unsigned char)updated->value[0]);
  struct ui_health_row *schedule = add_detail_row(detail, "");
  snprintf(schedule->value, sizeof schedule->value, GUIDE_SCHEDULE_NOTE);
  schedule->muted = 1;
  if (sensors->guide_days < 0) {
    describe_unread(detail, "Programmes", "None yet");
    detail->rows[detail->count - 1].needs_attention = !status->no_tv_channels;
    return;
  }
  if (sensors->guide_programmes <= 0) {
    describe_unread(detail, "Programmes", "Not read yet");
    return;
  }
  struct ui_health_row *count = add_detail_row(detail, "Programmes");
  group_thousands(sensors->guide_programmes, count->value, sizeof count->value);
  if (status->guide.channels > 0) {
    struct ui_health_row *covered = add_detail_row(detail, "Channels with guides");
    snprintf(covered->value, sizeof covered->value, "%d of %d",
      status->guide.channels_with_programmes, status->guide.channels);
  }
  describe_guide_gaps_detail(&status->guide.gaps, detail);
  if (status->now <= 0) return;
  struct ui_health_row *until = add_detail_row(detail, "Guide ends");
  const time_t last = (time_t)(status->now + sensors->guide_days * 86400);
  struct tm local;
  localtime_r(&last, &local);
  strftime(until->value, sizeof until->value, "%A %-d %B", &local);
  until->needs_attention = sensors->guide_days < SHORT_GUIDE_DAYS;
}

static void describe_guide_gaps_detail(const struct ui_guide_gaps *gaps,
  struct ui_health_detail *detail) {
  if (!gaps->networks) return;
  name_guide_gaps(gaps, add_detail_row(detail, "No guide for")->value, UI_LONG_TEXT);
  snprintf(detail->footnote, sizeof detail->footnote, GUIDE_GAPS_NOTE);
}

int ui_health_describe_guide_gaps(const struct ui_guide_gaps *gaps, char *out, size_t size) {
  if (!gaps->networks) return 0;
  const int length = snprintf(out, size, "No guide for ");
  name_guide_gaps(gaps, out + length, size - (size_t)length);
  return 1;
}

static void name_guide_gaps(const struct ui_guide_gaps *gaps, char *out, size_t size) {
  const int named = gaps->networks < UI_GUIDE_GAP_NAMES ? gaps->networks : UI_GUIDE_GAP_NAMES;
  const int others = gaps->channels - named;
  size_t used = 0;
  for (int i = 0; i < named && used < size; i++) {
    const int is_last = i > 0 && i == named - 1 && !others;
    used += (size_t)snprintf(out + used, size - used, "%s%.24s", !i ? "" : is_last ? " and " : ", ",
      gaps->names[i]);
  }
  if (others > 0 && used < size) {
    snprintf(out + used, size - used, " and %d other%s", others, plural(others));
  }
}

void ui_health_describe_check(int64_t now, int64_t then, char *out, size_t size) {
  if (then <= 0 || then > now) {
    snprintf(out, size, "Not checked yet");
    return;
  }
  const time_t moments[2] = {(time_t)then, (time_t)now};
  struct tm from;
  struct tm to;
  localtime_r(&moments[0], &from);
  localtime_r(&moments[1], &to);
  const long months = whole_months(&from, &to);
  const long years = months / 12;
  const long days = (long)((timegm(&to) - timegm(&from)) / DAY_SECONDS);
  if (days < 1) snprintf(out, size, "Checked today");
  else if (days <= DAYS_SHOWN_AS_DAYS) {
    snprintf(out, size, "Checked %ld day%s ago", days, plural(days));
  }
  else if (years < 1) snprintf(out, size, "Checked %ld month%s ago", months, plural(months));
  else snprintf(out, size, "Checked %ld year%s ago", years, plural(years));
}

static long whole_months(const struct tm *from, const struct tm *to) {
  const long months = (to->tm_year - from->tm_year) * 12L + to->tm_mon - from->tm_mon;
  const long from_second = from->tm_mday * (long)DAY_SECONDS + from->tm_hour * 3600L +
    from->tm_min * 60L + from->tm_sec;
  const long to_second = to->tm_mday * (long)DAY_SECONDS + to->tm_hour * 3600L +
    to->tm_min * 60L + to->tm_sec;
  return to_second < from_second ? months - 1 : months;
}

int ui_health_describe_tv_control_down(const struct ui_sensors *sensors, char *out, size_t size) {
  if (sensors->cec_down_seconds < UI_CEC_DOWN_SHOWN_SECONDS) return 0;
  describe_duration(sensors->cec_down_seconds, out, size);
  return 1;
}

void ui_health_describe_since(int64_t now, int64_t then, char *out, size_t size) {
  if (then <= 0 || now <= 0) {
    snprintf(out, size, "Not yet");
    return;
  }
  const long minutes = (long)((now > then ? now - then : 0) / 60);
  const long hours = minutes / 60;
  if (minutes < 1) snprintf(out, size, "just now");
  else if (hours < 1) snprintf(out, size, "%ld minute%s ago", minutes, plural(minutes));
  else if (hours < 48) snprintf(out, size, "%ld hour%s ago", hours, plural(hours));
  else snprintf(out, size, "%ld days ago", hours / 24);
}

static void describe_tv_detail(const struct ui_sensors *sensors, int tv_power_control,
  struct ui_health_detail *detail) {
  struct ui_health_row *tv = add_detail_row(detail, "TV");
  const char *name = sensors->tv_model[0] ? sensors->tv_model : sensors->tv_name;
  snprintf(tv->value, sizeof tv->value, "%s", sensors->tv_connected < 0 ? "Not connected"
    : name[0] ? name : "Not read yet");
  struct ui_health_row *picture = add_detail_row(detail, "Picture");
  describe_picture(sensors, picture->value, sizeof picture->value);
  struct ui_health_row *power = add_detail_row(detail, "TV power");
  snprintf(power->value, sizeof power->value, "%s", tv_power_control
    ? "On · Freetvbox turns the TV on and off" : "Off · Freetvbox does not switch the TV");
  struct ui_health_row *cec = add_detail_row(detail, "HDMI-CEC");
  char down[UI_TEXT];
  if (ui_health_describe_tv_control_down(sensors, down, sizeof down)) {
    snprintf(cec->value, sizeof cec->value, "Not working for %s", down);
  } else snprintf(cec->value, sizeof cec->value, "%s", cec_reply_text(sensors->cec_reply));
  if (!sensors->cec_name[0]) return;
  struct ui_health_row *cec_name = add_detail_row(detail, "CEC name");
  snprintf(cec_name->value, sizeof cec_name->value, "%s", sensors->cec_name);
}

static const char *cec_reply_text(enum ui_cec_reply reply) {
  if (reply == UI_CEC_TV_ON) return "Reply received · TV on";
  if (reply == UI_CEC_TV_STANDBY) return "Reply received · TV in standby";
  if (reply == UI_CEC_TV_TURNING_ON) return "Reply received · TV turning on";
  if (reply == UI_CEC_TV_TURNING_OFF) return "Reply received · TV going to standby";
  if (reply == UI_CEC_NO_REPLY) return "No reply";
  if (reply == UI_CEC_OFF) return "Off in Settings";
  return "Not checked yet";
}

static void describe_picture(const struct ui_sensors *sensors, char *out, size_t size) {
  const char *format = picture_format(sensors->tv_lines);
  if (!format[0]) snprintf(out, size, "Not read yet");
  else if (sensors->tv_hertz > 0) snprintf(out, size, "%s, %d Hz", format, sensors->tv_hertz);
  else snprintf(out, size, "%s", format);
}

static void describe_unread(struct ui_health_detail *detail, const char *label, const char *value) {
  struct ui_health_row *row = add_detail_row(detail, label);
  snprintf(row->value, sizeof row->value, "%s", value);
}

static void describe_box(const struct ui_status *status, struct ui_health *health) {
  struct ui_health_row *row = add_row(health, "Box");
  struct ui_health_detail *detail = start_detail(health, "Box");
  char running[UI_TEXT];
  describe_duration(status->sensors.uptime_seconds, running, sizeof running);
  snprintf(row->value, sizeof row->value, "Up %s · version %s", running, status->version);
  struct ui_health_row *version = add_detail_row(detail, "Version");
  snprintf(version->value, sizeof version->value, "%s", status->version);
  struct ui_health_row *running_for = add_detail_row(detail, "Running for");
  snprintf(running_for->value, sizeof running_for->value, "%s", running);
  struct ui_health_row *restart = add_detail_row(detail, "Last restart");
  describe_last_restart(status, restart->value, sizeof restart->value);
  if (status->sensors.restarted_after_freezing) describe_unread(detail, "Restart cause",
    "Restarted after freezing");
}

static struct ui_health_row *add_row(struct ui_health *health, const char *label) {
  struct ui_health_row *row = &health->rows[health->count++];
  snprintf(row->label, sizeof row->label, "%s", label);
  row->meter_percent = UI_HEALTH_NO_METER;
  return row;
}

static struct ui_health_detail *start_detail(struct ui_health *health, const char *title) {
  struct ui_health_detail *detail = &health->details[health->count - 1];
  snprintf(detail->title, sizeof detail->title, "%s", title);
  return detail;
}

static struct ui_health_row *add_detail_row(struct ui_health_detail *detail, const char *label) {
  const int index = detail->count < UI_HEALTH_DETAIL_ROWS ? detail->count++ : UI_HEALTH_DETAIL_ROWS - 1;
  struct ui_health_row *row = &detail->rows[index];
  memset(row, 0, sizeof *row);
  snprintf(row->label, sizeof row->label, "%s", label);
  row->meter_percent = UI_HEALTH_NO_METER;
  return row;
}

static const char *wifi_word(int bars) {
  if (bars >= 4) return "Excellent";
  if (bars == 3) return "Good";
  if (bars == 2) return "Fair";
  return "Weak";
}

static const char *picture_format(int lines) {
  if (lines >= 2160) return "4K";
  if (lines >= 1080) return "Full HD";
  if (lines >= 720) return "HD 720p";
  if (lines > 0) return "Standard definition";
  return "";
}

double ui_hd_gb_per_hour(const struct ui_sensors *sensors) {
  return sensors->recording_gb_per_hour > 0 ? sensors->recording_gb_per_hour
    : TYPICAL_HD_GB_PER_HOUR;
}

static long rounded_hours(double hours) {
  if (hours < 100) return lround(hours);
  return lround(hours / 10) * 10;
}

static void describe_use(long hours, char *out, size_t size) {
  if (hours < HOURS_PER_MONTH) {
    snprintf(out, size, "less than a month of use");
    return;
  }
  if (hours < HOURS_PER_YEAR) {
    const long months = lround(hours / HOURS_PER_MONTH);
    snprintf(out, size, "about %ld month%s of use", months, plural(months));
    return;
  }
  char years[UI_TEXT];
  describe_halves(hours / HOURS_PER_YEAR, "year", years, sizeof years);
  snprintf(out, size, "about %s of use", years);
}

static void describe_halves(double value, const char *unit, char *out, size_t size) {
  const long halves = lround(value * 2);
  const long whole = halves / 2;
  const int half = halves % 2;
  if (whole == 0) {
    snprintf(out, size, "½ %s", unit);
    return;
  }
  snprintf(out, size, "%ld%s %s%s", whole, half ? "½" : "", unit, whole == 1 && !half ? "" : "s");
}

static void describe_duration(long seconds, char *out, size_t size) {
  const long minutes = seconds / 60;
  const long hours = minutes / 60;
  const long days = hours / 24;
  if (days >= 2) snprintf(out, size, "%ld days", days);
  else if (hours >= 1) snprintf(out, size, "%ld hour%s", hours, plural(hours));
  else snprintf(out, size, "%ld minute%s", minutes, plural(minutes));
}

static void describe_last_restart(const struct ui_status *status, char *out, size_t size) {
  if (status->now <= 0) {
    snprintf(out, size, "Not known yet");
    return;
  }
  const time_t started = (time_t)(status->now - status->sensors.uptime_seconds);
  struct tm local;
  localtime_r(&started, &local);
  char day[UI_TEXT];
  strftime(day, sizeof day, "%A %-d %B", &local);
  char at[24];
  format_time(&local, status->clock_24_hour, at, sizeof at);
  snprintf(out, size, "%s, %s", at, day);
}

static void format_time(const struct tm *local, int clock_24_hour, char *out, size_t size) {
  if (clock_24_hour) {
    snprintf(out, size, "%02d:%02d", local->tm_hour, local->tm_min);
    return;
  }
  const int hour = local->tm_hour % 12 ? local->tm_hour % 12 : 12;
  snprintf(out, size, "%d:%02d%s", hour, local->tm_min, local->tm_hour < 12 ? "am" : "pm");
}

static void group_thousands(long value, char *out, size_t size) {
  char digits[32];
  snprintf(digits, sizeof digits, "%ld", value);
  const size_t length = strlen(digits);
  size_t written = 0;
  for (size_t i = 0; i < length && written + 2 < size; i++) {
    if (i > 0 && (length - i) % 3 == 0 && digits[0] != '-') out[written++] = ',';
    out[written++] = digits[i];
  }
  out[written] = 0;
}

static const char *plural(long count) {
  return count == 1 ? "" : "s";
}
