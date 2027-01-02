#ifndef FREETVBOX_VOICE_RANK_H
#define FREETVBOX_VOICE_RANK_H

#include <stdint.h>
#include "voice_catalogue.h"

#define VOICE_RANK_ACT 80
#define VOICE_RANK_LEAD 10
#define VOICE_RANK_LISTED 60
#define VOICE_RANK_MATCH 65
#define VOICE_RANK_ROWS 20
#define VOICE_RANK_POINTS 5
#define VOICE_MUTE_LEAD 5
#define VOICE_USE_LIMIT 200

enum voice_spot {
  VOICE_SPOT_MENU,
  VOICE_SPOT_LIVE_TV,
  VOICE_SPOT_GUIDE,
  VOICE_SPOT_RECORDINGS,
  VOICE_SPOT_SETTINGS,
};

struct voice_use {
  uint32_t key;
  unsigned char points;
};

struct voice_situation {
  enum voice_spot spot;
  int playing;
  int place_can_be_lost;
  int picture_in_picture;
  int settings_locked;
  int64_t now;
  char on_now[VOICE_INTENT_TEXT];
  struct voice_use use[VOICE_USE_LIMIT];
  int use_count;
};

enum voice_decision {
  VOICE_NO_MATCH,
  VOICE_ACT,
  VOICE_LIST,
  VOICE_NOT_NOW,
  VOICE_NO_CHANNEL,
};

enum voice_row_does {
  VOICE_ROW_OPENS,
  VOICE_ROW_RECORDS,
  VOICE_ROW_RECORDS_SERIES,
  VOICE_ROW_REMINDS,
};

enum voice_mute_name {
  VOICE_SAID_MUTE,
  VOICE_SAID_UNMUTE,
  VOICE_SAID_EITHER,
};

struct voice_row {
  uint32_t key;
  enum voice_kind kind;
  enum voice_row_does does;
  enum voice_action action;
  enum voice_undo undo;
  enum ui_place place;
  int channel_number;
  uint32_t event_id;
  int minutes;
  enum voice_mute_name mute_name;
  int needs_ok;
  int score;
  char title[VOICE_INTENT_TEXT];
  char path[UI_LONG_TEXT];
};

struct voice_times {
  int copy_us;
  int prepare_us;
  int text_us;
};

struct voice_answer {
  enum voice_decision decision;
  int channel_number;
  int row_count;
  struct voice_row rows[VOICE_RANK_ROWS];
  struct voice_times times;
};

void voice_rank(const char *heard, const struct voice_names *names,
  const struct voice_situation *situation, struct voice_answer *out);
void voice_answer_line(const char *heard, const struct voice_answer *answer, char *out,
  size_t size);

#endif
