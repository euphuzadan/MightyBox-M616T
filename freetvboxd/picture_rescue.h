#ifndef FREETVBOX_PICTURE_RESCUE_H
#define FREETVBOX_PICTURE_RESCUE_H

#include <stdint.h>
#include "picture_motion.h"

#define PICTURE_RESCUE_STEP_MS 5000
#define PICTURE_RESCUE_SOUND_GAP_MS 2500
#define PICTURE_RESCUE_WINDOW_MS 600000
#define PICTURE_RESCUE_STEPS 6
#define PICTURE_RESCUE_RETUNES 1

enum picture_rescue_action {
  PICTURE_RESCUE_NONE,
  PICTURE_RESCUE_FLUSH,
  PICTURE_RESCUE_START_AGAIN,
  PICTURE_RESCUE_RETUNE,
  PICTURE_RESCUE_GIVE_UP,
};

enum picture_source_kind {
  PICTURE_FROM_LIVE,
  PICTURE_FROM_FILE,
};

struct picture_look {
  enum picture_source_kind kind;
  uint32_t video_pts;
  uint32_t sound_frames;
  uint32_t fifo_used;
  uint32_t fifo_size;
};

struct picture_rescue {
  struct picture_motion video;
  struct picture_motion sound;
  int next_step;
  int64_t next_step_ms;
  int64_t window_ms;
  int steps;
  int retunes;
  int given_up;
  int noted;
};

void picture_rescue_begin(struct picture_rescue *rescue, int64_t now_ms);
void picture_rescue_forget(struct picture_rescue *rescue);
enum picture_rescue_action picture_rescue_look(struct picture_rescue *rescue,
  const struct picture_look *look, int64_t now_ms, int64_t *still_ms);
const char *picture_rescue_name(enum picture_rescue_action action);

#endif
