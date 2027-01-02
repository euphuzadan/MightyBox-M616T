#ifndef FREETVBOX_VOICE_ACTIONS_H
#define FREETVBOX_VOICE_ACTIONS_H

#include "ui.h"
#include "voice_lists.h"

struct voice_action_handlers {
  void (*set_subtitles)(int enabled);
  void (*record)(enum ui_guide_action action, uint32_t event_id);
  void (*set_sleep_timer)(int minutes);
  void (*add_reminder)(const struct ui_reminder *reminder);
  void (*enter_standby)(void);
};

void voice_actions_start(const struct voice_action_handlers *handlers, const char *use_path);
void voice_actions_apply(const struct voice_sources *sources, int standing_by);
void voice_actions_mic_pressed(void);
void voice_actions_lists_changed(void);
void voice_actions_volume_pressed(void);
void voice_actions_volume_key(void);
int voice_actions_heard_now(void);

#endif
