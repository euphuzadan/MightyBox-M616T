#include "picture_rescue.h"

static int data_waits(const struct picture_look *look);
static int decoder_should_move(const struct picture_rescue *rescue, const struct picture_look *look,
  int64_t now_ms);
static enum picture_rescue_action take_step(struct picture_rescue *rescue,
  enum picture_source_kind kind, int64_t now_ms);

void picture_rescue_begin(struct picture_rescue *rescue, int64_t now_ms) {
  picture_motion_begin(&rescue->video, now_ms);
  picture_motion_begin(&rescue->sound, now_ms);
}

void picture_rescue_forget(struct picture_rescue *rescue) {
  *rescue = (struct picture_rescue){0};
}

enum picture_rescue_action picture_rescue_look(struct picture_rescue *rescue,
  const struct picture_look *look, int64_t now_ms, int64_t *still_ms) {
  picture_motion_look(&rescue->sound, look->sound_frames, now_ms);
  *still_ms = picture_motion_look(&rescue->video, look->video_pts, now_ms);
  if (!*still_ms) {
    rescue->next_step = 0;
    rescue->next_step_ms = 0;
    rescue->given_up = 0;
    return PICTURE_RESCUE_NONE;
  }
  if (!picture_motion_proven(&rescue->video)) return PICTURE_RESCUE_NONE;
  if (!decoder_should_move(rescue, look, now_ms)) {
    rescue->video.moved_ms = now_ms;
    return PICTURE_RESCUE_NONE;
  }
  if (!picture_motion_frozen(&rescue->video, now_ms)) return PICTURE_RESCUE_NONE;
  if (rescue->given_up || now_ms < rescue->next_step_ms) return PICTURE_RESCUE_NONE;
  return take_step(rescue, look->kind, now_ms);
}

const char *picture_rescue_name(enum picture_rescue_action action) {
  static const char *const names[] = {"NONE", "FLUSH", "START_AGAIN", "RETUNE", "GIVE_UP"};
  return names[action];
}

static int decoder_should_move(const struct picture_rescue *rescue, const struct picture_look *look,
  int64_t now_ms) {
  if (look->kind == PICTURE_FROM_FILE) return look->fifo_size && data_waits(look);
  const int sound_goes_on = now_ms - rescue->sound.moved_ms < PICTURE_RESCUE_SOUND_GAP_MS;
  return sound_goes_on && picture_motion_proven(&rescue->sound) &&
    (!look->fifo_size || look->fifo_used);
}

static int data_waits(const struct picture_look *look) {
  return look->fifo_used >= look->fifo_size / 2;
}

static enum picture_rescue_action take_step(struct picture_rescue *rescue,
  enum picture_source_kind kind, int64_t now_ms) {
  if (now_ms - rescue->window_ms >= PICTURE_RESCUE_WINDOW_MS) {
    rescue->window_ms = now_ms;
    rescue->steps = 0;
    rescue->retunes = 0;
  }
  const enum picture_rescue_action action = PICTURE_RESCUE_FLUSH + rescue->next_step;
  const int over = action == PICTURE_RESCUE_RETUNE &&
    (kind == PICTURE_FROM_FILE || rescue->retunes >= PICTURE_RESCUE_RETUNES);
  if (over || action > PICTURE_RESCUE_RETUNE || rescue->steps >= PICTURE_RESCUE_STEPS) {
    rescue->given_up = 1;
    return PICTURE_RESCUE_GIVE_UP;
  }
  rescue->steps++;
  rescue->retunes += action == PICTURE_RESCUE_RETUNE;
  rescue->next_step++;
  rescue->next_step_ms = now_ms + PICTURE_RESCUE_STEP_MS;
  return action;
}
