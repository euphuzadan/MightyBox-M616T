#ifndef FREETVBOX_PLAYER_H
#define FREETVBOX_PLAYER_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"

#define PIP_UNAVAILABLE_TEXT "Picture in picture isn't available"

enum player_media {
  PLAYER_LIVE,
  PLAYER_RECORDING,
  PLAYER_MEDIA,
  PLAYER_OWN_STREAM,
};

#define PLAYER_SERVICE_TEXT 48

struct player_pip_view {
  int open;
  int beside;
  int window_focused;
  int corner;
  int window_owns_tuner;
  int window_bars;
  int window_picture;
  int unavailable;
  char big_service[PLAYER_SERVICE_TEXT];
  char window_service[PLAYER_SERVICE_TEXT];
  unsigned settled;
  unsigned notices;
  char message[96];
};

struct player_view {
  unsigned request;
  enum ui_player_state state;
  char message[160];
  unsigned position_request;
  unsigned position_ms;
  unsigned total_ms;
  unsigned position_samples;
  unsigned ended_request;
  struct ui_timeshift timeshift;
  int watching_live;
  struct ui_audio_choices choices;
  struct ui_subtitle_tracks subtitles;
  struct player_pip_view pip;
  struct ui_stream_now stream;
  int tempo_allowed;
  unsigned tempo_falls;
  int wanted_paused;
  int wanted_speed;
  unsigned recorder_questions;
  int recording_no_signal;
  int picture_waits;
};

int player_start(void);
unsigned player_play(enum player_media media, const char *target);
unsigned player_play_recording(const char *path, unsigned start_ms);
unsigned player_play_media(unsigned session, unsigned start_ms);
void player_seek_media(unsigned to_ms);
void player_choose_subtitles(int id);
void player_set_paused(int paused);
void player_expect_media(int expected);
void player_skip(int seconds);
void player_skip_ads(int seconds);
void player_set_speed(int speed);
void player_set_tempo(int percent);
unsigned player_stop(void);
int player_play_wanted(void);
void player_read(struct player_view *view);
void player_describe_json(char *out, size_t size);
unsigned player_live_picture_size(unsigned *width, unsigned request);
void player_set_audio_track(int index);
void player_set_surround_sound(enum ui_surround_sound choice);
void player_apply_four_three(void);
void player_describe_audio_json(char *out, size_t size);
uint32_t player_video_pts(void);
unsigned player_pip_show(const char *service_uuid, int corner);
unsigned player_pip_tune(const char *service_uuid);
unsigned player_pip_swap(void);
unsigned player_pip_corner(int corner);
unsigned player_pip_focus(int window);
unsigned player_pip_close(const char *message);
void player_pip_window_covered(void);
void player_note_new_format(void);
int player_pip_close_and_wait(int timeout_ms);
int player_is_stopped(void);
enum ui_sound_path player_sound_path(void);

#endif
