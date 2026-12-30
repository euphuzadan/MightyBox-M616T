#ifndef FREETVBOX_CHANNEL_SCAN_COMPARE_H
#define FREETVBOX_CHANNEL_SCAN_COMPARE_H

#include "channel_scan_rules.h"

struct channel_scan_compare_hooks {
  int (*bandwidth_of)(uint32_t frequency_hz);
  int (*errors_last_hour)(uint32_t frequency_hz);
  int (*bursts_last_hour)(uint32_t frequency_hz);
  int (*stopped)(void);
  void (*progress)(int done, int total);
};

void channel_scan_compare(const struct channel_scan_compare_hooks *hooks,
  struct channel_scan_mux *muxes, int count);

#endif
