#ifndef FREETVBOX_CHANNEL_SCAN_H
#define FREETVBOX_CHANNEL_SCAN_H

#include "channel_scan_rules.h"

enum ui_channel_scan_refusal channel_scan_start(void);
int channel_scan_stop(void);
enum ui_channel_scan_refusal channel_scan_check_again(uint32_t frequency_hz);
enum ui_channel_scan_refusal channel_scan_add_anyway(uint32_t frequency_hz);
void channel_scan_recover(void);
int channel_scan_running(void);
void channel_scan_copy(struct ui_channel_scan_status *status);
char *channel_scan_describe_json(void);

#endif
