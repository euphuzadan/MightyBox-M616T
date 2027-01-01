#ifndef FREETVBOX_CHANNEL_SCAN_OFFERED_H
#define FREETVBOX_CHANNEL_SCAN_OFFERED_H

#include <stdint.h>
#include "channel_scan_rules.h"

#define CHANNEL_SCAN_OFFERED_LIMIT 2048

int channel_scan_offered_load(const char *path);
int channel_scan_offered_has(const struct channel_scan_mux *mux, int sid);
void channel_scan_offered_note(const struct channel_scan_mux *mux, int sid);
void channel_scan_offered_forget(const struct channel_scan_mux *mux, int sid);
int channel_scan_offered_save(const char *path);
int channel_scan_offered_save_loaded(void);

#endif
