#ifndef FREETVBOX_RECORDING_PICTURES_H
#define FREETVBOX_RECORDING_PICTURES_H

#include "recording_pictures_reader.h"
#include "ui.h"

struct recording_pictures_hooks {
  int (*standing_by)(void);
  int (*idle_seconds)(void);
  int (*tuners_idle)(void);
};

int recording_pictures_start(const struct recording_pictures_hooks *hooks);
void recording_pictures_watch(const struct ui_recording *recording, unsigned start_ms);
void recording_pictures_leave(void);
int recording_pictures_making_for_watched(void);
void recording_pictures_release(const char *recording_path);
void recording_pictures_forget(const char *recording_path);

#endif
