#ifndef FREETVBOX_CHANNEL_SCAN_NUMBERS_H
#define FREETVBOX_CHANNEL_SCAN_NUMBERS_H

#include <stdint.h>
#include "ui.h"

#define CHANNEL_SCAN_FIRST_FREE_NUMBER UI_FIRST_FREE_NUMBER
#define CHANNEL_SCAN_LAST_FREE_NUMBER UI_LAST_FREE_NUMBER
#define CHANNEL_SCAN_STRENGTH_UNKNOWN -1

struct channel_scan_numbered {
  char uuid[40];
  int number;
  int broadcast_number;
  int hidden;
  int in_use;
  int gone;
  int listed_before;
  int radio;
  int strength_percent;
  uint32_t frequency_hz;
  int sid;
  int new_number;
};

int channel_scan_number(struct channel_scan_numbered *channels, int count, const int *taken,
  int taken_count, int *shared);

#endif
