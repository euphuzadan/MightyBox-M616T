#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "channel_scan_rules.h"

#define MHZ 1000000.0
#define UNKNOWN_ID 65535
#define OFFSET_7_MHZ_HZ 125000
#define OFFSET_8_MHZ_HZ 167000

static const double au_vhf_mhz[] = {177.5, 184.5, 191.5, 198.5, 205.625, 212.5, 219.5, 226.5};

static int add_tuning(struct channel_scan_tuning *out, int count, int limit, double mhz,
  int bandwidth);
static int australian_plan(struct channel_scan_tuning *out, int limit);
static int european_plan(struct channel_scan_tuning *out, int limit);
static int has_frequency(const struct channel_scan_mux *muxes, int count, uint32_t frequency);
static int first_with_channels(const struct channel_scan_mux *muxes, const int *copies,
  int count);
static int preferred(const struct channel_scan_mux *a, const struct channel_scan_mux *b);
static int unsound(const struct channel_scan_mux *mux);
static int strong(const struct channel_scan_mux *mux);
static int mostly_bad(const struct channel_scan_quality *quality);
static int breaks_up(const struct channel_scan_quality *quality);
static int proven_good(const struct channel_scan_quality *quality);
static int usable(const struct channel_scan_mux *mux);
static int doomed(const struct channel_scan_mux *muxes, int count,
  const struct channel_scan_mux *mux);

int channel_scan_plan(const char *zone, struct channel_scan_tuning *out, int limit) {
  if (zone && !strncmp(zone, "Europe/", 7)) return european_plan(out, limit);
  return australian_plan(out, limit);
}

int channel_scan_near(uint32_t one_hz, uint32_t other_hz) {
  const uint32_t apart = one_hz > other_hz ? one_hz - other_hz : other_hz - one_hz;
  return apart < CHANNEL_SCAN_NEAR_HZ;
}

int channel_scan_worth_offsets(const struct channel_scan_reading *reading) {
  return reading->tuner_found && !reading->locked && reading->half_locked;
}

void channel_scan_offsets(const struct channel_scan_tuning *centre,
  struct channel_scan_tuning out[CHANNEL_SCAN_OFFSETS]) {
  const uint32_t step = centre->bandwidth_mhz == 8 ? OFFSET_8_MHZ_HZ : OFFSET_7_MHZ_HZ;
  out[0] = (struct channel_scan_tuning){centre->frequency_hz + step, centre->bandwidth_mhz};
  out[1] = (struct channel_scan_tuning){centre->frequency_hz - step, centre->bandwidth_mhz};
}

int channel_scan_worst_case_seconds(enum ui_channel_scan_stage stage, int frequencies_left) {
  const int map = CHANNEL_SCAN_MOVE_SECONDS + CHANNEL_SCAN_MAP_SECONDS + CHANNEL_SCAN_TIDY_SECONDS;
  const int scans = 2 * CHANNEL_SCAN_SCAN_SECONDS + 2 * CHANNEL_SCAN_NUMBER_SECONDS +
    CHANNEL_SCAN_COMPARE_SECONDS + CHANNEL_SCAN_HOME_SECONDS + CHANNEL_SCAN_ARRIVAL_SECONDS +
    CHANNEL_SCAN_TUNER_WAIT_SECONDS;
  if (stage == UI_CHANNEL_SCAN_ADDING_CHANNELS) return map;
  if (stage == UI_CHANNEL_SCAN_SCANNING) return scans + map;
  const int offsets = CHANNEL_SCAN_OFFSET_LIMIT * CHANNEL_SCAN_OFFSETS;
  return (frequencies_left + offsets) * CHANNEL_SCAN_LOCK_SECONDS + scans + map;
}

enum channel_scan_finding channel_scan_finding(const struct channel_scan_reading *reading) {
  if (!reading->tuner_found) return CHANNEL_SCAN_UNCHECKED;
  return reading->locked ? CHANNEL_SCAN_SIGNAL : CHANNEL_SCAN_NO_SIGNAL;
}

int channel_scan_weak(const struct channel_scan_reading *reading) {
  if (!reading->tuner_found || !reading->locked) return 0;
  if (reading->errors > 0 || reading->errors == CHANNEL_SCAN_UNREADABLE) return 1;
  return reading->strength_percent < UI_SIGNAL_WEAK_PERCENT &&
    reading->clean_samples < CHANNEL_SCAN_CLEAN_SAMPLES;
}

int channel_scan_faint(const struct channel_scan_reading *reading) {
  return reading->tuner_found && reading->locked && !channel_scan_weak(reading) &&
    reading->strength_percent < UI_SIGNAL_WEAK_PERCENT;
}

struct channel_scan_reading channel_scan_better(const struct channel_scan_reading *first,
  const struct channel_scan_reading *second) {
  return channel_scan_takes_over(first, second) ? *second : *first;
}

int channel_scan_takes_over(const struct channel_scan_reading *first,
  const struct channel_scan_reading *second) {
  if (!second->tuner_found || !second->locked) return 0;
  if (!first->locked) return 1;
  if (channel_scan_weak(first) != channel_scan_weak(second)) return channel_scan_weak(first);
  if (second->errors == CHANNEL_SCAN_UNREADABLE) return 0;
  if (first->errors == CHANNEL_SCAN_UNREADABLE) return 1;
  return second->errors < first->errors;
}

int channel_scan_mapped(const struct channel_scan_mux *muxes, int count, int at) {
  const struct channel_scan_mux *mux = &muxes[at];
  if (mux->weak || mux->moved_away || mux->left_alone) return 0;
  if (!channel_scan_unsettled(mux)) return mux->scanned_ok;
  return mux->channels || channel_scan_rival(muxes, count, at) < 0;
}

int channel_scan_set_aside(const struct channel_scan_mux *muxes, int count, int *out) {
  int found = 0;
  for (int i = 0; i < count; i++) {
    const struct channel_scan_mux *mux = &muxes[i];
    if (mux->weak && !mux->channels && !mux->moved_away && !doomed(muxes, count, mux)) out[found++] = i;
  }
  return found;
}

int channel_scan_on_air(int64_t last_seen, int64_t now) {
  return last_seen <= 0 || now - last_seen < CHANNEL_SCAN_OFF_AIR_SECONDS;
}

int channel_scan_left_the_air(int64_t last_seen, const struct channel_scan_mux *mux) {
  return mux->scanned_ok && last_seen > 0 &&
    last_seen < mux->scanned_at - CHANNEL_SCAN_LEFT_THE_AIR_SECONDS;
}

int channel_scan_leftover(const struct channel_scan_service *service, int64_t last_seen,
  int others_have_numbers, int64_t scan_began, const struct channel_scan_mux *mux) {
  const int numbered = service->number > 0;
  if (mux->scan_failed || channel_scan_left_the_air(last_seen, mux)) return 1;
  if (!numbered && !service->name[0]) return 1;
  const int64_t since = scan_began ? scan_began : mux->scanned_at - CHANNEL_SCAN_WHOLE_SCAN_SECONDS;
  return !numbered && others_have_numbers && last_seen > 0 && last_seen < since;
}

int channel_scan_seen_together(int64_t last_seen, int64_t other_created) {
  return last_seen >= other_created - CHANNEL_SCAN_SEEN_TOGETHER_SECONDS;
}

int channel_scan_unsettled(const struct channel_scan_mux *mux) {
  return mux->added_now || mux->channels == 0;
}

enum channel_scan_pairing channel_scan_pair(const struct channel_scan_service *one,
  const struct channel_scan_service *other) {
  if (one->sid <= 0 || one->sid != other->sid) return CHANNEL_SCAN_DIFFERENT_SERVICE;
  if (!strcmp(one->name, other->name)) return CHANNEL_SCAN_SAME_SERVICE;
  if (one->number > 0 && one->number == other->number) return CHANNEL_SCAN_SAME_SERVICE;
  return (one->number > 0) != (other->number > 0) ? CHANNEL_SCAN_UNSURE_SERVICE
    : CHANNEL_SCAN_DIFFERENT_SERVICE;
}

int channel_scan_same_station(const struct channel_scan_service *one,
  const struct channel_scan_service *other) {
  if (one->number > 0 && one->number == other->number) return 1;
  return one->name[0] && !strcasecmp(one->name, other->name);
}

enum ui_channel_scan_refusal channel_scan_refusal(const struct channel_scan_booking *bookings,
  int count, int64_t now, int window_seconds) {
  enum ui_channel_scan_refusal refusal = UI_CHANNEL_SCAN_ALLOWED;
  for (int i = 0; i < count; i++) {
    const struct channel_scan_booking *booking = &bookings[i];
    if (booking->recording_now) return UI_CHANNEL_SCAN_RECORDING_NOW;
    const int starts_soon = booking->start < now + window_seconds &&
      booking->stop > now;
    if (starts_soon) refusal = UI_CHANNEL_SCAN_RECORDING_SOON;
  }
  return refusal;
}

uint32_t channel_scan_mux_frequency(const char *iptv_url) {
  const size_t prefix = strlen(CHANNEL_SCAN_MUX_URL);
  if (!iptv_url || strncmp(iptv_url, CHANNEL_SCAN_MUX_URL, prefix)) return 0;
  char *end = NULL;
  const unsigned long frequency = strtoul(iptv_url + prefix, &end, 10);
  if (end == iptv_url + prefix || (*end && *end != '/' && *end != '?')) return 0;
  return (uint32_t)frequency;
}

int channel_scan_mux_bandwidth(const char *iptv_url) {
  if (!channel_scan_mux_frequency(iptv_url)) return CHANNEL_SCAN_USUAL_BANDWIDTH_MHZ;
  const char *bandwidth = strchr(iptv_url + strlen(CHANNEL_SCAN_MUX_URL), '/');
  const int megahertz = bandwidth ? atoi(bandwidth + 1) : 0;
  return megahertz ? megahertz : CHANNEL_SCAN_USUAL_BANDWIDTH_MHZ;
}

void channel_scan_mux_url(const struct channel_scan_tuning *tuning, char *out, size_t size) {
  char bandwidth[8] = "";
  if (tuning->bandwidth_mhz != CHANNEL_SCAN_USUAL_BANDWIDTH_MHZ) {
    snprintf(bandwidth, sizeof bandwidth, "/%d", tuning->bandwidth_mhz);
  }
  snprintf(out, size, "%s%u%s", CHANNEL_SCAN_MUX_URL, tuning->frequency_hz, bandwidth);
}

int channel_scan_unknown(const struct channel_scan_tuning *plan, int plan_count,
  const struct channel_scan_mux *muxes, int mux_count, struct channel_scan_tuning *out) {
  int count = 0;
  for (int i = 0; i < plan_count; i++) {
    if (!has_frequency(muxes, mux_count, plan[i].frequency_hz)) out[count++] = plan[i];
  }
  return count;
}

void channel_scan_add_round(struct channel_scan_quality *quality,
  const struct channel_scan_reading *reading) {
  if (!reading->tuner_found) return;
  quality->rounds++;
  quality->bad_rounds += !reading->locked || reading->errors != 0;
  if (!reading->locked) return;
  quality->locked_rounds++;
  quality->strength_total += reading->strength_percent;
  if (reading->errors > 0) quality->errors += reading->errors;
}

int channel_scan_strength(const struct channel_scan_quality *quality) {
  return quality->locked_rounds ? quality->strength_total / quality->locked_rounds : 0;
}

int channel_scan_poor(const struct channel_scan_quality *quality) {
  if (mostly_bad(quality)) return 1;
  const int clean = !quality->bad_rounds && quality->rounds >= CHANNEL_SCAN_ROUNDS;
  return !clean && channel_scan_strength(quality) < UI_SIGNAL_WEAK_PERCENT;
}

int channel_scan_clearly_better(const struct channel_scan_quality *candidate,
  const struct channel_scan_quality *current) {
  if (!proven_good(candidate) || !current->rounds) return 0;
  const int gain = channel_scan_strength(candidate) - channel_scan_strength(current);
  if (mostly_bad(current)) return gain >= -CHANNEL_SCAN_SAME_POINTS;
  if (breaks_up(current)) return gain >= CHANNEL_SCAN_SAME_POINTS;
  return gain >= CHANNEL_SCAN_BETTER_POINTS;
}

int channel_scan_can_take_over(const struct channel_scan_mux *candidate,
  const struct channel_scan_mux *current) {
  if (channel_scan_clearly_better(&candidate->quality, &current->quality)) return 1;
  if (!candidate->channels || !current->channels || !current->quality.rounds) return 0;
  if (candidate->channels < current->channels) return 0;
  return proven_good(&candidate->quality) && channel_scan_strength(&candidate->quality) >=
    channel_scan_strength(&current->quality) - CHANNEL_SCAN_SAME_POINTS;
}

int channel_scan_more_rounds(const struct channel_scan_mux *candidate,
  const struct channel_scan_mux *current) {
  const struct channel_scan_quality *quality = &candidate->quality;
  if (!candidate->channels) return channel_scan_undecided(quality, &current->quality);
  return !breaks_up(quality) && quality->bad_rounds <= 1 &&
    quality->rounds < CHANNEL_SCAN_ROUND_LIMIT &&
    quality->rounds - quality->bad_rounds < CHANNEL_SCAN_ROUNDS;
}

int channel_scan_undecided(const struct channel_scan_quality *candidate,
  const struct channel_scan_quality *current) {
  if (breaks_up(candidate)) return 0;
  if (candidate->rounds >= CHANNEL_SCAN_ROUND_LIMIT || candidate->bad_rounds > 1) return 0;
  if (candidate->rounds - candidate->bad_rounds >= CHANNEL_SCAN_ROUNDS) return 0;
  if (!candidate->rounds || !current->rounds || current->bad_rounds) return 1;
  const int gain = channel_scan_strength(candidate) - channel_scan_strength(current);
  const int wanted = breaks_up(current)
    ? CHANNEL_SCAN_SAME_POINTS
    : CHANNEL_SCAN_BETTER_POINTS;
  return gain >= wanted / 2;
}

int channel_scan_copies_of(const struct channel_scan_mux *muxes, int count, int first, int *out) {
  int found = 0;
  if (!muxes[first].scanned_ok && !muxes[first].channels) return 0;
  for (int i = 0; i < count; i++) {
    const struct channel_scan_mux *mux = &muxes[i];
    if (usable(mux) && !mux->moved_away && channel_scan_same_stream(mux, &muxes[first])) out[found++] = i;
  }
  return found;
}

int channel_scan_best_copy(const struct channel_scan_mux *muxes, const int *copies, int count) {
  int sound = 0;
  int any_strong = 0;
  int strongest = 0;
  for (int i = 0; i < count; i++) {
    sound += !unsound(&muxes[copies[i]]);
    any_strong += strong(&muxes[copies[i]]);
  }
  for (int i = 0; i < count; i++) {
    if (sound && unsound(&muxes[copies[i]])) continue;
    const int strength = channel_scan_strength(&muxes[copies[i]].quality);
    if (strength > strongest) strongest = strength;
  }
  int best = -1;
  for (int i = 0; i < count; i++) {
    const struct channel_scan_mux *mux = &muxes[copies[i]];
    if ((sound && unsound(mux)) || (any_strong && !strong(mux))) continue;
    if (channel_scan_strength(&mux->quality) < strongest - CHANNEL_SCAN_SAME_POINTS) continue;
    if (best < 0 || preferred(mux, &muxes[best])) best = copies[i];
  }
  return best;
}

int channel_scan_rival(const struct channel_scan_mux *muxes, int count, int at) {
  int copies[CHANNEL_SCAN_MUX_LIMIT];
  const int found = channel_scan_copies_of(muxes, count, at, copies);
  if (!found || (found == 1 && copies[0] == at)) return -1;
  const int in_use = first_with_channels(muxes, copies, found);
  const int winner = in_use >= 0 ? in_use : channel_scan_best_copy(muxes, copies, found);
  return winner == at ? -1 : winner;
}

int channel_scan_duplicates(const struct channel_scan_mux *muxes, int count, int *out) {
  int found = 0;
  for (int i = 0; i < count; i++) {
    if (doomed(muxes, count, &muxes[i])) out[found++] = i;
  }
  return found;
}

static int australian_plan(struct channel_scan_tuning *out, int limit) {
  int count = 0;
  for (size_t i = 0; i < sizeof au_vhf_mhz / sizeof au_vhf_mhz[0]; i++) {
    count = add_tuning(out, count, limit, au_vhf_mhz[i], 7);
  }
  for (int number = 28; number <= 51; number++) {
    count = add_tuning(out, count, limit, 529.5 + 7 * (number - 28), 7);
  }
  return count;
}

static int european_plan(struct channel_scan_tuning *out, int limit) {
  int count = 0;
  for (int number = 5; number <= 12; number++) {
    count = add_tuning(out, count, limit, 177.5 + 7 * (number - 5), 7);
  }
  for (int number = 21; number <= 60; number++) {
    count = add_tuning(out, count, limit, 474 + 8 * (number - 21), 8);
  }
  return count;
}

static int add_tuning(struct channel_scan_tuning *out, int count, int limit, double mhz,
  int bandwidth) {
  if (count >= limit) return count;
  out[count].frequency_hz = (uint32_t)(mhz * MHZ + 0.5);
  out[count].bandwidth_mhz = bandwidth;
  return count + 1;
}

static int has_frequency(const struct channel_scan_mux *muxes, int count, uint32_t frequency) {
  for (int i = 0; i < count; i++) if (channel_scan_near(muxes[i].frequency_hz, frequency)) return 1;
  return 0;
}

int channel_scan_same_stream(const struct channel_scan_mux *a, const struct channel_scan_mux *b) {
  return channel_scan_has_ids(a) && a->onid == b->onid && a->tsid == b->tsid;
}

int channel_scan_has_ids(const struct channel_scan_mux *mux) {
  return (mux->onid || mux->tsid) && mux->tsid != UNKNOWN_ID;
}

int channel_scan_strong(const struct channel_scan_reading *reading) {
  return reading->tuner_found && reading->locked && !channel_scan_weak(reading) &&
    !channel_scan_faint(reading);
}

int channel_scan_moved_house(const struct channel_scan_mux *muxes,
  const struct channel_scan_reading *readings, int count) {
  int homes = 0;
  int arrivals = 0;
  for (int i = 0; i < count; i++) {
    const struct channel_scan_mux *mux = &muxes[i];
    const struct channel_scan_reading *reading = &readings[i];
    if (mux->moved_away) continue;
    if (!mux->channels) {
      arrivals += mux->scanned_ok && mux->services && !mux->weak && channel_scan_strong(reading);
      continue;
    }
    if (mux->scanned_ok || !reading->tuner_found || reading->locked || reading->half_locked) return 0;
    homes++;
  }
  return homes && arrivals;
}

static int doomed(const struct channel_scan_mux *muxes, int count,
  const struct channel_scan_mux *mux) {
  if (mux->channels || mux->moved_away || !channel_scan_unsettled(mux)) return 0;
  if (mux->weak && !mux->scanned_ok) return 0;
  if (!mux->weak && !usable(mux)) return 1;
  return channel_scan_rival(muxes, count, (int)(mux - muxes)) >= 0;
}

static int first_with_channels(const struct channel_scan_mux *muxes, const int *copies,
  int count) {
  for (int i = 0; i < count; i++) if (muxes[copies[i]].channels) return copies[i];
  return -1;
}

static int preferred(const struct channel_scan_mux *a, const struct channel_scan_mux *b) {
  if (a->quality.bad_rounds != b->quality.bad_rounds) {
    return a->quality.bad_rounds < b->quality.bad_rounds;
  }
  if (a->channels && b->channels && a->channels != b->channels) return a->channels > b->channels;
  if (a->services != b->services) return a->services > b->services;
  const int gain = channel_scan_strength(&a->quality) - channel_scan_strength(&b->quality);
  return gain ? gain > 0 : a->frequency_hz < b->frequency_hz;
}

static int unsound(const struct channel_scan_mux *mux) {
  return mux->quality.rounds ? mostly_bad(&mux->quality) : mux->weak;
}

static int strong(const struct channel_scan_mux *mux) {
  if (unsound(mux)) return 0;
  return mux->quality.rounds ? channel_scan_strength(&mux->quality) >= UI_SIGNAL_WEAK_PERCENT
    : !mux->faint;
}

static int breaks_up(const struct channel_scan_quality *quality) {
  return ui_signal_breaks_up(quality->errors_last_hour, quality->bursts_last_hour);
}

static int mostly_bad(const struct channel_scan_quality *quality) {
  return quality->bad_rounds * 2 > quality->rounds;
}

static int proven_good(const struct channel_scan_quality *quality) {
  return quality->rounds - quality->bad_rounds >= CHANNEL_SCAN_ROUNDS &&
    !breaks_up(quality) && !mostly_bad(quality) &&
    channel_scan_strength(quality) >= UI_SIGNAL_WEAK_PERCENT;
}

static int usable(const struct channel_scan_mux *mux) {
  return mux->channels || (mux->scanned_ok && mux->services);
}
