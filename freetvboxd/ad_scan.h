#ifndef FREETVBOX_AD_SCAN_H
#define FREETVBOX_AD_SCAN_H

#include "ad_breaks.h"
#include "ui.h"

struct ad_scan_hooks {
  int (*standing_by)(void);
  int (*game_running)(void);
};

int ad_scan_start(const struct ad_scan_hooks *hooks);
int ad_scan_working(void);
int ad_scan_read_breaks(const char *recording_path, struct ad_break *breaks, int limit);
unsigned ad_scan_marks_generation(void);
void ad_scan_note_tune(void);
void ad_scan_watch(const struct ui_recording *recording);
void ad_scan_leave(void);
void ad_scan_release(const char *recording_path);
void ad_scan_forget(const char *recording_path);

#endif
