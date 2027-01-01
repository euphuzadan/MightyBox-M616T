#ifndef FREETVBOX_PIP_RULES_H
#define FREETVBOX_PIP_RULES_H

#include <stdint.h>

#define PIP_PICTURES 2
#define PIP_DISPLAYED_ENOUGH 6
#define PIP_DOUBT_MS 1000
#define PIP_DOUBT_MOVES 3
#define PIP_CALM_MS 1000
#define PIP_CALM_STAND_MS 100
#define PIP_CALM_LIMIT_MS 5000
#define PIP_NEW_DECODER UINT32_MAX
#define PIP_DESIGN_WIDTH 1280
#define PIP_DESIGN_HEIGHT 720
#define PIP_WINDOW_WIDTH 384
#define PIP_WINDOW_HEIGHT 216
#define PIP_WINDOW_NEAR 60
#define PIP_SMALL_WIDTH 320
#define PIP_SMALL_HEIGHT 180
#define PIP_SD_WIDTH 720
#define PIP_SD_HEIGHT 576
#define PIP_HD_WIDTH 1920
#define PIP_HD_HEIGHT 1088

enum pip_corner {
  PIP_TOP_LEFT,
  PIP_TOP_RIGHT,
  PIP_BOTTOM_RIGHT,
  PIP_BOTTOM_LEFT,
  PIP_CORNERS,
};

struct pip_rect {
  int x;
  int y;
  int width;
  int height;
};

struct pip_size {
  int width;
  int height;
};

struct pip_tuners {
  uint32_t frequency_hz[PIP_PICTURES];
  int tag[PIP_PICTURES];
};

struct pip_tuner_plan {
  int claim;
  int tag;
  int release;
};

struct pip_look {
  int readable;
  uint32_t displayed;
  uint32_t pts;
};

enum pip_proof {
  PIP_PROOF_NONE,
  PIP_PROOF_DISPLAYED,
  PIP_PROOF_MOVING,
  PIP_PROOF_UNREADABLE,
};

struct pip_arrival {
  uint32_t displayed_before;
  uint32_t pts;
  int64_t moving_since_ms;
  int64_t unreadable_since_ms;
  int fresh;
  int moves;
  int64_t calm_limit_ms;
  int64_t calm_since_ms;
  int64_t counted_ms;
  uint32_t counted;
  enum pip_proof proof;
};

int pip_corner_or_default(int corner);
struct pip_rect pip_window_rect(int corner, int display_width, int display_height);
struct pip_rect pip_full_rect(int display_width, int display_height);
int pip_needs_separate_windows(int display_width);
struct pip_size pip_decode_size(const char *video_type);
int pip_size_holds(struct pip_size open, struct pip_size wanted);
uint32_t pip_vendor_video_codec(const char *video_type);
uint32_t pip_vendor_audio_codec(const char *audio_type);
struct pip_tuner_plan pip_plan_tuner(const struct pip_tuners *tuners, int picture,
  uint32_t frequency_hz);
int pip_tag_held_alone(const struct pip_tuners *tuners, int picture);
int pip_window_zorder(int picture, int big);
void pip_arrival_begin(struct pip_arrival *arrival, uint32_t displayed_before);
void pip_arrival_wait_for_calm(struct pip_arrival *arrival, int64_t limit_ms);
void pip_arrival_hold_calm(struct pip_arrival *arrival, int64_t now_ms);
int pip_arrival_look(struct pip_arrival *arrival, const struct pip_look *look, int64_t now_ms);

#endif
