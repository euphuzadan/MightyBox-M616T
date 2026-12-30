#include "picture_motion.h"

void picture_motion_begin(struct picture_motion *motion, int64_t now_ms) {
  *motion = (struct picture_motion){.moved_ms = now_ms + PICTURE_MOTION_START_MS};
}

int64_t picture_motion_look(struct picture_motion *motion, uint32_t pts, int64_t now_ms) {
  if (pts && pts != motion->pts) {
    motion->pts = pts;
    motion->moved_ms = now_ms;
    motion->moves++;
  }
  return now_ms > motion->moved_ms ? now_ms - motion->moved_ms : 0;
}

int picture_motion_frozen(const struct picture_motion *motion, int64_t now_ms) {
  return now_ms - motion->moved_ms >= PICTURE_MOTION_FROZEN_MS;
}

int picture_motion_proven(const struct picture_motion *motion) {
  return motion->moves >= PICTURE_MOTION_PROOF;
}
