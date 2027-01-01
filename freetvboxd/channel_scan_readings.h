#ifndef FREETVBOX_CHANNEL_SCAN_READINGS_H
#define FREETVBOX_CHANNEL_SCAN_READINGS_H

#include "channel_scan_rules.h"

void channel_scan_readings_clear(void);
void channel_scan_readings_note(uint32_t frequency_hz, const struct channel_scan_reading *reading);
struct channel_scan_reading channel_scan_readings_of(uint32_t frequency_hz);
int channel_scan_readings_strength(uint32_t frequency_hz);

#endif
