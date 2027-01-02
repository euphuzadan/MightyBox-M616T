#ifndef FREETVBOX_VOICE_LISTS_H
#define FREETVBOX_VOICE_LISTS_H

#include <stdint.h>
#include "ui.h"
#include "voice_intent.h"

struct voice_sources {
  const struct ui_channel *channels;
  int channel_count;
  const struct ui_guide *guide;
  const struct ui_recording *recordings;
  int recording_count;
  int prefer_audio_description;
  int clock_24_hour;
  int recording_now;
  const struct ui_scheduled *scheduled;
  int scheduled_count;
  const struct ui_series_rule *series;
  int series_count;
  const struct ui_game_file *game_files;
  int game_file_count;
};

int voice_lists_offer(const struct voice_sources *sources);
int voice_lists_programmes(const struct voice_sources *sources,
  struct voice_programme *programmes);
const char *voice_lists_event_title(const struct ui_guide *guide,
  const struct ui_guide_event *event);
int voice_lists_event_channel(const struct ui_guide *guide, const struct ui_guide_event *event);
const struct ui_guide_event *voice_lists_on_now(const struct ui_guide *guide, int channel_number,
  int64_t now);

#endif
