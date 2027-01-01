#ifndef FREETVBOX_CHANNEL_SCAN_CHANNELS_H
#define FREETVBOX_CHANNEL_SCAN_CHANNELS_H

#include "channel_scan_rules.h"
#include "cjson/cJSON.h"

struct channel_scan_split_result {
  int separated;
  int in_use;
  int replaced;
};

struct channel_scan_number_result {
  int moved;
  int moved_from_the_list;
  int first_number;
  int beside_new;
  int shared;
};

void channel_scan_remember_channels(const struct channel_scan_mux *muxes, int count);
int channel_scan_needs_home_signals(const struct channel_scan_mux *muxes, int count);
int channel_scan_follow_transmitter(const struct channel_scan_mux *muxes, int count,
  const char *plan);
int channel_scan_finish_move(const struct channel_scan_mux *muxes, int count, const char *plan);
int channel_scan_follow_new_ids(const struct channel_scan_mux *muxes, int count);
int channel_scan_add_blocked(const struct channel_scan_mux *muxes, int count, cJSON *services);
int channel_scan_new_id_waits(const char *service);
int channel_scan_split_joined(const struct channel_scan_mux *muxes, int count,
  struct channel_scan_split_result *result);
int channel_scan_number_channels(const struct channel_scan_mux *muxes, int count, int moved_house,
  struct channel_scan_number_result *result);

#endif
