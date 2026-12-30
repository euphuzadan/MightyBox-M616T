#ifndef FREETVBOX_PICTURE_MOTION_H
#define FREETVBOX_PICTURE_MOTION_H

#include <stdint.h>

#define PICTURE_MOTION_FROZEN_MS 8000
#define PICTURE_MOTION_START_MS 6000
#define PICTURE_MOTION_PROOF 3

struct picture_motion {
  uint32_t pts;
  int64_t moved_ms;
  int moves;
};

void picture_motion_begin(struct picture_motion *motion, int64_t now_ms);
int64_t picture_motion_look(struct picture_motion *motion, uint32_t pts, int64_t now_ms);
int picture_motion_frozen(const struct picture_motion *motion, int64_t now_ms);
int picture_motion_proven(const struct picture_motion *motion);

#endif
