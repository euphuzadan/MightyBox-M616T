#include <string.h>
#include "voice_undo.h"

static int is_volume(enum voice_action action);
static int is_pause_or_play(enum voice_action action);
static int is_subtitles(enum voice_action action);

int voice_undo_possible(const struct voice_undo_note *note) {
  const struct voice_state *before = &note->before;
  const struct voice_state *after = &note->written;
  switch (note->undo) {
    case VOICE_UNDO_OTHER_WAY:
      if (is_volume(note->action)) return after->volume_presses != before->volume_presses;
      return is_pause_or_play(note->action) && after->playing[0] &&
        !strcmp(before->playing, after->playing) && before->paused != after->paused;
    case VOICE_UNDO_VALUE_BEFORE:
      if (is_subtitles(note->action)) return before->subtitles != after->subtitles;
      return before->favourites_radio == after->favourites_radio &&
        before->favourites_only != after->favourites_only;
    case VOICE_UNDO_CHANNEL_BEFORE:
      return before->channel > 0 && after->channel > 0 && before->channel != after->channel &&
        !after->asks_pin;
    case VOICE_UNDO_PICTURE_AGAIN:
      return before->full_screen && before->channel > 0 && !after->full_screen &&
        before->channel == after->channel && !after->asks_pin;
    case VOICE_UNDO_LEAVE_GAME:
      return !before->game && after->game;
    case VOICE_UNDO_MISSING:
    case VOICE_UNDO_ASKS_FIRST:
    case VOICE_UNDO_NO_PANEL:
      return 0;
  }
  return 0;
}

int voice_undo_holds(const struct voice_undo_note *note, const struct voice_state *now) {
  const struct voice_state *written = &note->written;
  switch (note->undo) {
    case VOICE_UNDO_OTHER_WAY:
      if (is_volume(note->action)) return now->volume_presses == written->volume_presses;
      return !strcmp(now->playing, written->playing) &&
        now->playback_asks == written->playback_asks;
    case VOICE_UNDO_VALUE_BEFORE:
      if (is_subtitles(note->action)) return now->subtitles == written->subtitles;
      return now->favourites_radio == written->favourites_radio &&
        now->favourites_only == written->favourites_only;
    case VOICE_UNDO_CHANNEL_BEFORE:
    case VOICE_UNDO_PICTURE_AGAIN:
      return now->channel == written->channel && now->full_screen == written->full_screen &&
        !now->asks_pin;
    case VOICE_UNDO_LEAVE_GAME:
      return now->game;
    case VOICE_UNDO_MISSING:
    case VOICE_UNDO_ASKS_FIRST:
    case VOICE_UNDO_NO_PANEL:
      return 0;
  }
  return 0;
}

static int is_volume(enum voice_action action) {
  return action == VOICE_ACTION_VOLUME_UP || action == VOICE_ACTION_VOLUME_DOWN ||
    action == VOICE_ACTION_MUTE;
}

static int is_pause_or_play(enum voice_action action) {
  return action == VOICE_ACTION_PAUSE || action == VOICE_ACTION_PLAY;
}

static int is_subtitles(enum voice_action action) {
  return action == VOICE_ACTION_SUBTITLES_ON || action == VOICE_ACTION_SUBTITLES_OFF;
}
