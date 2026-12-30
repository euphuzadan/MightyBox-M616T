#ifndef FREETVBOX_UI_AGENT_H
#define FREETVBOX_UI_AGENT_H

#include "ui_agent_rules.h"
#include "ui_media.h"

enum ui_playing_kind {
  UI_PLAYING_NOTHING,
  UI_PLAYING_CHANNEL,
  UI_PLAYING_STREAM,
  UI_PLAYING_RECORDING,
  UI_PLAYING_MEDIA,
};

enum ui_playing_state {
  UI_PLAYING_STARTING,
  UI_PLAYING_PLAYS,
  UI_PLAYING_PAUSED,
  UI_PLAYING_SILENT,
  UI_PLAYING_BLOCKED,
};

struct ui_now_playing {
  enum ui_playing_kind kind;
  enum ui_playing_state state;
  int radio;
  char title[UI_LONG_TEXT * 2];
  char message[UI_LONG_TEXT * 2];
  char channel_uuid[UI_CHANNEL_UUID_SIZE];
  char channel_name[UI_TEXT];
  int number;
  char recording_uuid[UI_TEXT];
  int position_seconds;
  int length_seconds;
  int behind_live_seconds;
  int paused;
};

enum ui_agent_play_kind {
  UI_AGENT_PLAY_CHANNEL,
  UI_AGENT_PLAY_RECORDING,
  UI_AGENT_PLAY_FILE,
  UI_AGENT_PLAY_GAME,
};

struct ui_agent_play {
  enum ui_agent_play_kind kind;
  int target;
  const struct ui_media_file *file;
  int from_start;
  const char *by;
};

enum ui_agent_playback { UI_AGENT_PAUSE, UI_AGENT_RESUME, UI_AGENT_STOP, UI_AGENT_SKIP };

struct ui_agent_playback_order {
  enum ui_agent_playback what;
  int seconds;
};

enum ui_agent_screen ui_agent_screen_now(void);
enum ui_agent_answer ui_agent_may(enum ui_agent_act act, const struct ui_agent_box *box);
enum ui_agent_answer ui_agent_play_refusal(const struct ui_agent_play *wanted,
  const struct ui_agent_box *box);
enum ui_agent_answer ui_agent_play(const struct ui_agent_play *wanted, int woke,
  char *replaced, size_t size);
enum ui_agent_answer ui_agent_control(const struct ui_agent_playback_order *order,
  const struct ui_agent_box *box);
enum ui_agent_answer ui_agent_press(enum ui_key key, const struct ui_agent_box *box);
enum ui_agent_answer ui_agent_message(const char *name, const char *text, int seconds,
  const struct ui_agent_box *box);
void ui_now_playing(struct ui_now_playing *out);

#endif
