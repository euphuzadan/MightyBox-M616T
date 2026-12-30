#ifndef FREETVBOXD_H
#define FREETVBOXD_H

#include <stdint.h>

#define FREETVBOXD_LIVE_BUSY -1
#define FREETVBOXD_LIVE_NO_LOCK -2
#define FREETVBOXD_LIVE_GIVEN_UP -3

typedef int (*freetvboxd_given_up_fn)(void);

void freetvboxd_live_given_up_source(freetvboxd_given_up_fn given_up);
int freetvboxd_live_claim(uint32_t frequency_hz, uint32_t bandwidth_mhz,
  uint32_t **module);
int freetvboxd_live_claim_from_guide_grab(uint32_t frequency_hz, uint32_t bandwidth_mhz,
  uint32_t **module);
int freetvboxd_live_claim_from_outside_stream(uint32_t frequency_hz, uint32_t bandwidth_mhz,
  uint32_t **module);
void freetvboxd_live_release(int tag);

enum freetvboxd_signal_state {
  FREETVBOXD_SIGNAL_NO_TUNER,
  FREETVBOXD_SIGNAL_NO_LOCK,
  FREETVBOXD_SIGNAL_LOCKED,
  FREETVBOXD_SIGNAL_HALF_LOCK,
};

#define FREETVBOXD_SIGNAL_UNREADABLE -1
#define FREETVBOXD_SIGNAL_SAMPLE_MS 3000

struct freetvboxd_signal {
  enum freetvboxd_signal_state state;
  int strength_percent;
  int errors;
};

struct freetvboxd_signal freetvboxd_check_signal(uint32_t frequency_hz, uint32_t bandwidth_mhz);

void freetvboxd_cut_signal_checks(int cut);

int freetvboxd_frequency_in_use(uint32_t frequency_hz);
int freetvboxd_frequency_streams(uint32_t frequency_hz);

struct freetvboxd_tap;

struct freetvboxd_tap *freetvboxd_tap_open(int tag, const uint16_t *pids, unsigned count);
int freetvboxd_tap_add_pids(struct freetvboxd_tap *tap, const uint16_t *pids, unsigned count);
int freetvboxd_tap_read(struct freetvboxd_tap *tap, const void **data, uint32_t *size);
void freetvboxd_tap_consumed(struct freetvboxd_tap *tap, uint32_t size);
void freetvboxd_tap_close(struct freetvboxd_tap *tap);

#endif
