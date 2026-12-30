#include <string.h>
#include "channel_scan_compare.h"
#include "channel_scan_signal.h"
#include "monotonic.h"

struct contest {
  const struct channel_scan_compare_hooks *hooks;
  struct channel_scan_mux *muxes;
  int copies[CHANNEL_SCAN_MUX_LIMIT];
  int count;
  int64_t deadline_ms;
};

static int copies_first_seen_at(const struct channel_scan_mux *muxes, int count, int at, int *out);
static int measure(struct contest *contest);
static int read_round(struct contest *contest);
static int settled(const struct contest *contest, int round);
static int needs_another_round(const struct contest *contest, const struct channel_scan_mux *current);
static void forget(struct contest *contest);
static void judge(struct contest *contest);

void channel_scan_compare(const struct channel_scan_compare_hooks *hooks,
  struct channel_scan_mux *muxes, int count) {
  static struct contest contest;
  contest.hooks = hooks;
  contest.muxes = muxes;
  contest.deadline_ms = monotonic_ms() + CHANNEL_SCAN_COMPARE_SECONDS * 1000;
  int total = 0;
  int done = 0;
  for (int i = 0; i < count; i++) {
    total += copies_first_seen_at(muxes, count, i, contest.copies) > 0;
  }
  for (int i = 0; i < count; i++) {
    contest.count = copies_first_seen_at(muxes, count, i, contest.copies);
    if (!contest.count) continue;
    hooks->progress(done++, total);
    if (measure(&contest)) forget(&contest);
    judge(&contest);
  }
  if (total) hooks->progress(total, total);
}

static int copies_first_seen_at(const struct channel_scan_mux *muxes, int count, int at, int *out) {
  const int found = channel_scan_copies_of(muxes, count, at, out);
  return found > 1 && out[0] == at ? found : 0;
}

static int measure(struct contest *contest) {
  for (int i = 0; i < contest->count; i++) {
    struct channel_scan_mux *mux = &contest->muxes[contest->copies[i]];
    memset(&mux->quality, 0, sizeof mux->quality);
    mux->quality.errors_last_hour = contest->hooks->errors_last_hour(mux->frequency_hz);
    mux->quality.bursts_last_hour = contest->hooks->bursts_last_hour(mux->frequency_hz);
  }
  for (int round = 0; round < CHANNEL_SCAN_ROUND_LIMIT && !settled(contest, round); round++) {
    if (read_round(contest)) return 1;
  }
  return 0;
}

static int read_round(struct contest *contest) {
  for (int i = 0; i < contest->count; i++) {
    struct channel_scan_mux *mux = &contest->muxes[contest->copies[i]];
    if (monotonic_ms() >= contest->deadline_ms || contest->hooks->stopped()) return 1;
    const struct channel_scan_tuning tuning = {mux->frequency_hz,
      contest->hooks->bandwidth_of(mux->frequency_hz)};
    const struct channel_scan_reading reading = channel_scan_read_sample(&tuning);
    if (!reading.tuner_found) return 1;
    channel_scan_add_round(&mux->quality, &reading);
  }
  return 0;
}

static int settled(const struct contest *contest, int round) {
  int in_use = 0;
  for (int i = 0; i < contest->count; i++) {
    const struct channel_scan_mux *mux = &contest->muxes[contest->copies[i]];
    if (!mux->channels) continue;
    in_use = 1;
    if (needs_another_round(contest, mux)) return 0;
  }
  return in_use || round >= CHANNEL_SCAN_ROUNDS;
}

static int needs_another_round(const struct contest *contest,
  const struct channel_scan_mux *current) {
  for (int i = 0; i < contest->count; i++) {
    const struct channel_scan_mux *other = &contest->muxes[contest->copies[i]];
    if (other != current && channel_scan_more_rounds(other, current)) return 1;
  }
  return 0;
}

static void forget(struct contest *contest) {
  for (int i = 0; i < contest->count; i++) {
    struct channel_scan_mux *mux = &contest->muxes[contest->copies[i]];
    memset(&mux->quality, 0, sizeof mux->quality);
    mux->not_compared = 1;
  }
}

static void judge(struct contest *contest) {
  for (int i = 0; i < contest->count; i++) {
    struct channel_scan_mux *mux = &contest->muxes[contest->copies[i]];
    if (mux->quality.rounds && !mux->channels) mux->weak = channel_scan_poor(&mux->quality);
  }
}
