#ifndef FREETVBOX_ENDED_RECORDINGS_H
#define FREETVBOX_ENDED_RECORDINGS_H

#include <stdint.h>
#include "ui.h"

#define ENDED_RECORDINGS_LOOK_SECONDS 2

typedef int (*ended_recordings_records_fn)(const char *uuid);

int ended_recordings_shown(const struct ui_recording *shown, int count,
  ended_recordings_records_fn records);
int ended_recordings_due(const struct ui_recording *shown, int count, int64_t looked, int64_t now);

#endif
