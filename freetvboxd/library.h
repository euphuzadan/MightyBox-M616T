#ifndef FREETVBOX_LIBRARY_H
#define FREETVBOX_LIBRARY_H

#include "ui.h"

#define LIBRARY_LIMIT 1000
#define LIBRARY_UNREAD -1

struct library_snapshot {
  struct ui_channel channels[LIBRARY_LIMIT];
  struct ui_recording recordings[LIBRARY_LIMIT];
  int channel_count;
  int recording_count;
  int lists_read;
  unsigned generation;
};

int library_start(void);
unsigned library_generation(void);
void library_copy(struct library_snapshot *snapshot);
int library_recordings_now(void);
int library_aerial_channels(void);
int library_channel_radio(const char *uuid);
void library_streams_changed(void);
int library_recording_title(const char *uuid, char *out, size_t size);

#endif
