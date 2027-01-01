#ifndef FREETVBOX_CHANNEL_SCAN_MOVE_H
#define FREETVBOX_CHANNEL_SCAN_MOVE_H

#include "channel_scan_rules.h"
#include "cjson/cJSON.h"

int channel_scan_move(const char *from_mux, const char *to_mux);
cJSON *channel_scan_booked_channels(void);
int channel_scan_in_personal_file(const char *channel);
enum channel_scan_pairing channel_scan_pair_listed(const cJSON *old, const cJSON *service);

#endif
