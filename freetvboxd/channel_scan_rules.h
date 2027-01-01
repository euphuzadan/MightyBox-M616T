#ifndef FREETVBOX_CHANNEL_SCAN_RULES_H
#define FREETVBOX_CHANNEL_SCAN_RULES_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"

#define CHANNEL_SCAN_PLAN_LIMIT 64
#define CHANNEL_SCAN_MUX_LIMIT 128
#define CHANNEL_SCAN_LOCK_SECONDS 20
#ifndef CHANNEL_SCAN_TUNER_WAIT_SECONDS
#define CHANNEL_SCAN_TUNER_WAIT_SECONDS 60
#endif
#define CHANNEL_SCAN_OFFSETS 2
#define CHANNEL_SCAN_OFFSET_LIMIT 6
#define CHANNEL_SCAN_NEAR_HZ 500000
#define CHANNEL_SCAN_SCAN_SECONDS (15 * 60)
#define CHANNEL_SCAN_MAP_SECONDS (5 * 60)
#define CHANNEL_SCAN_GROUP_SECONDS (5 * 60)
#define CHANNEL_SCAN_COMPARE_SECONDS (4 * 60)
#define CHANNEL_SCAN_MOVE_SECONDS (3 * 60)
#define CHANNEL_SCAN_NUMBER_SECONDS 60
#define CHANNEL_SCAN_HOME_SECONDS (4 * 60)
#define CHANNEL_SCAN_ARRIVAL_SECONDS (2 * 60)
#define CHANNEL_SCAN_SPLIT_SECONDS (2 * 60)
#define CHANNEL_SCAN_RENUMBER_SECONDS 60
#define CHANNEL_SCAN_TIDY_SECONDS (CHANNEL_SCAN_SPLIT_SECONDS + CHANNEL_SCAN_RENUMBER_SECONDS)
#define CHANNEL_SCAN_CHANNEL_LIMIT 1000
#define CHANNEL_SCAN_OFF_AIR_SECONDS (24 * 60 * 60)
#define CHANNEL_SCAN_LEFT_THE_AIR_SECONDS (3 * 60 * 60)
#define CHANNEL_SCAN_SEEN_TOGETHER_SECONDS 5
#define CHANNEL_SCAN_WHOLE_SCAN_SECONDS (15 * 60)
#define CHANNEL_SCAN_ROUNDS 3
#define CHANNEL_SCAN_ROUND_LIMIT 4
#define CHANNEL_SCAN_CLEAN_SAMPLES 3
#define CHANNEL_SCAN_SAME_POINTS 10
#define CHANNEL_SCAN_BETTER_POINTS 20
#define CHANNEL_SCAN_STALL_SECONDS (2 * 60)
#define CHANNEL_SCAN_UNREADABLE UI_WEAK_UNREADABLE
#define CHANNEL_SCAN_USUAL_BANDWIDTH_MHZ 7
#define CHANNEL_SCAN_MUX_URL "http://127.0.0.1:9990/mux/"

struct channel_scan_tuning {
  uint32_t frequency_hz;
  int bandwidth_mhz;
};

struct channel_scan_reading {
  int tuner_found;
  int locked;
  int strength_percent;
  int errors;
  int clean_samples;
  int half_locked;
};

struct channel_scan_quality {
  int rounds;
  int bad_rounds;
  int locked_rounds;
  int strength_total;
  int errors;
  int errors_last_hour;
  int bursts_last_hour;
};

enum channel_scan_finding {
  CHANNEL_SCAN_UNCHECKED,
  CHANNEL_SCAN_NO_SIGNAL,
  CHANNEL_SCAN_SIGNAL,
};

struct channel_scan_booking {
  int64_t start;
  int64_t stop;
  int recording_now;
};

enum channel_scan_pairing {
  CHANNEL_SCAN_DIFFERENT_SERVICE,
  CHANNEL_SCAN_UNSURE_SERVICE,
  CHANNEL_SCAN_SAME_SERVICE,
};

struct channel_scan_service {
  int sid;
  int number;
  const char *name;
};

struct channel_scan_mux {
  char uuid[40];
  uint32_t frequency_hz;
  int scanned_ok;
  int scan_failed;
  int services;
  int onid;
  int tsid;
  int64_t scanned_at;
  int channels;
  int added_now;
  int weak;
  int faint;
  int moved_away;
  int left_alone;
  int not_compared;
  uint32_t moved_to_hz;
  struct channel_scan_quality quality;
};

int channel_scan_plan(const char *zone, struct channel_scan_tuning *out, int limit);
int channel_scan_near(uint32_t one_hz, uint32_t other_hz);
int channel_scan_worth_offsets(const struct channel_scan_reading *reading);
void channel_scan_offsets(const struct channel_scan_tuning *centre,
  struct channel_scan_tuning out[CHANNEL_SCAN_OFFSETS]);
int channel_scan_worst_case_seconds(enum ui_channel_scan_stage stage, int frequencies_left);
enum ui_channel_scan_refusal channel_scan_refusal(const struct channel_scan_booking *bookings,
  int count, int64_t now, int window_seconds);
enum channel_scan_finding channel_scan_finding(const struct channel_scan_reading *reading);
int channel_scan_weak(const struct channel_scan_reading *reading);
int channel_scan_faint(const struct channel_scan_reading *reading);
struct channel_scan_reading channel_scan_better(const struct channel_scan_reading *first,
  const struct channel_scan_reading *second);
int channel_scan_mapped(const struct channel_scan_mux *muxes, int count, int at);
int channel_scan_set_aside(const struct channel_scan_mux *muxes, int count, int *out);
int channel_scan_on_air(int64_t last_seen, int64_t now);
int channel_scan_left_the_air(int64_t last_seen, const struct channel_scan_mux *mux);
int channel_scan_leftover(const struct channel_scan_service *service, int64_t last_seen,
  int others_have_numbers, int64_t scan_began, const struct channel_scan_mux *mux);
int channel_scan_seen_together(int64_t last_seen, int64_t other_created);
int channel_scan_unsettled(const struct channel_scan_mux *mux);
enum channel_scan_pairing channel_scan_pair(const struct channel_scan_service *one,
  const struct channel_scan_service *other);
int channel_scan_same_station(const struct channel_scan_service *one,
  const struct channel_scan_service *other);
int channel_scan_same_stream(const struct channel_scan_mux *a, const struct channel_scan_mux *b);
int channel_scan_has_ids(const struct channel_scan_mux *mux);
int channel_scan_strong(const struct channel_scan_reading *reading);
int channel_scan_moved_house(const struct channel_scan_mux *muxes,
  const struct channel_scan_reading *readings, int count);
int channel_scan_takes_over(const struct channel_scan_reading *first,
  const struct channel_scan_reading *second);
uint32_t channel_scan_mux_frequency(const char *iptv_url);
int channel_scan_mux_bandwidth(const char *iptv_url);
void channel_scan_mux_url(const struct channel_scan_tuning *tuning, char *out, size_t size);
int channel_scan_unknown(const struct channel_scan_tuning *plan, int plan_count,
  const struct channel_scan_mux *muxes, int mux_count, struct channel_scan_tuning *out);
void channel_scan_add_round(struct channel_scan_quality *quality,
  const struct channel_scan_reading *reading);
int channel_scan_strength(const struct channel_scan_quality *quality);
int channel_scan_poor(const struct channel_scan_quality *quality);
int channel_scan_clearly_better(const struct channel_scan_quality *candidate,
  const struct channel_scan_quality *current);
int channel_scan_can_take_over(const struct channel_scan_mux *candidate,
  const struct channel_scan_mux *current);
int channel_scan_more_rounds(const struct channel_scan_mux *candidate,
  const struct channel_scan_mux *current);
int channel_scan_undecided(const struct channel_scan_quality *candidate,
  const struct channel_scan_quality *current);
int channel_scan_copies_of(const struct channel_scan_mux *muxes, int count, int first, int *out);
int channel_scan_best_copy(const struct channel_scan_mux *muxes, const int *copies, int count);
int channel_scan_rival(const struct channel_scan_mux *muxes, int count, int at);
int channel_scan_duplicates(const struct channel_scan_mux *muxes, int count, int *out);

#endif
