#ifndef FREETVBOX_CHANNEL_SCAN_KNOWN_H
#define FREETVBOX_CHANNEL_SCAN_KNOWN_H

#include <stdint.h>

void channel_scan_known_load(const char *path, int64_t now);
void channel_scan_known_note(uint32_t frequency_hz, int64_t offered_at);
void channel_scan_known_save(const char *path);
int channel_scan_known_before(uint32_t frequency_hz, int64_t first_seen);

#endif
