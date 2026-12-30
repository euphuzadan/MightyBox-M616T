#include <unistd.h>
#include "channel_scan_signal.h"
#include "freetvboxd.h"

#ifndef CHANNEL_SCAN_TUNER_WAIT_SECONDS
#define CHANNEL_SCAN_TUNER_WAIT_SECONDS CHANNEL_SCAN_LOCK_SECONDS
#endif

static volatile int readings_cut;

static struct channel_scan_reading read_once(const struct channel_scan_tuning *tuning);
static struct channel_scan_reading read_third(const struct channel_scan_tuning *tuning,
  const struct channel_scan_reading *second);

void channel_scan_cut_readings(int cut) {
  readings_cut = cut;
  freetvboxd_cut_signal_checks(cut);
}

struct channel_scan_reading channel_scan_read_signal(const struct channel_scan_tuning *tuning) {
  const struct channel_scan_reading first = channel_scan_read_sample(tuning);
  if (!channel_scan_weak(&first)) return first;
  const struct channel_scan_reading second = channel_scan_read_sample(tuning);
  if (!second.tuner_found) return second;
  const int clean_twice = first.clean_samples && second.clean_samples;
  if (clean_twice && channel_scan_weak(&second)) return read_third(tuning, &second);
  return channel_scan_better(&first, &second);
}

static struct channel_scan_reading read_third(const struct channel_scan_tuning *tuning,
  const struct channel_scan_reading *second) {
  struct channel_scan_reading third = channel_scan_read_sample(tuning);
  if (third.tuner_found && !third.locked) return *second;
  if (third.clean_samples) third.clean_samples = CHANNEL_SCAN_CLEAN_SAMPLES;
  return third;
}

struct channel_scan_reading channel_scan_read_sample(const struct channel_scan_tuning *tuning) {
  struct channel_scan_reading reading = read_once(tuning);
  for (int waited = 0; !reading.tuner_found && waited < CHANNEL_SCAN_TUNER_WAIT_SECONDS; waited++) {
    if (readings_cut) break;
    sleep(1);
    reading = read_once(tuning);
  }
  return reading;
}

static struct channel_scan_reading read_once(const struct channel_scan_tuning *tuning) {
  const struct freetvboxd_signal signal = freetvboxd_check_signal(tuning->frequency_hz,
    (uint32_t)tuning->bandwidth_mhz);
  return (struct channel_scan_reading){
    .tuner_found = signal.state != FREETVBOXD_SIGNAL_NO_TUNER,
    .locked = signal.state == FREETVBOXD_SIGNAL_LOCKED,
    .strength_percent = signal.strength_percent,
    .errors = signal.errors == FREETVBOXD_SIGNAL_UNREADABLE ? CHANNEL_SCAN_UNREADABLE
      : signal.errors,
    .half_locked = signal.state == FREETVBOXD_SIGNAL_HALF_LOCK,
    .clean_samples = signal.state == FREETVBOXD_SIGNAL_LOCKED && signal.errors == 0,
  };
}
