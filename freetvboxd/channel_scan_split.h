#ifndef FREETVBOX_CHANNEL_SCAN_SPLIT_H
#define FREETVBOX_CHANNEL_SCAN_SPLIT_H

#include <stdint.h>

#ifndef CHANNEL_SCAN_SAME_AGE_SECONDS
#define CHANNEL_SCAN_SAME_AGE_SECONDS (60 * 60)
#endif

struct channel_scan_part {
  int64_t created;
  int strength_percent;
  int number;
  uint32_t frequency_hz;
  int sid;
};

int channel_scan_part_that_stays(const struct channel_scan_part *parts, int count);

#endif
