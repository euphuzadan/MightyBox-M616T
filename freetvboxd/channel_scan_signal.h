#ifndef FREETVBOX_CHANNEL_SCAN_SIGNAL_H
#define FREETVBOX_CHANNEL_SCAN_SIGNAL_H

#include "channel_scan_rules.h"

void channel_scan_cut_readings(int cut);
struct channel_scan_reading channel_scan_read_signal(const struct channel_scan_tuning *tuning);
struct channel_scan_reading channel_scan_read_sample(const struct channel_scan_tuning *tuning);

#endif
