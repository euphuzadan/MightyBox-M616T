#ifndef FREETVBOX_VOICE_UNDO_H
#define FREETVBOX_VOICE_UNDO_H

#include "voice_catalogue.h"

#define VOICE_PLAYING_TEXT 300

struct voice_state {
  unsigned volume_presses;
  char playing[VOICE_PLAYING_TEXT];
  int paused;
  unsigned playback_asks;
  int full_screen;
  int channel;
  int asks_pin;
  int subtitles;
  int favourites_radio;
  int favourites_only;
  int game;
};

struct voice_undo_note {
  enum voice_action action;
  enum voice_undo undo;
  struct voice_state before;
  struct voice_state written;
};

int voice_undo_possible(const struct voice_undo_note *note);
int voice_undo_holds(const struct voice_undo_note *note, const struct voice_state *now);

#endif
