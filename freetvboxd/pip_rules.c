#include <string.h>
#include "pip_rules.h"

static int arrival_is_calm(struct pip_arrival *arrival, const struct pip_look *look,
  int64_t now_ms);
static enum pip_proof proof_found(struct pip_arrival *arrival, const struct pip_look *look,
  int64_t now_ms);
static int scaled(int design_value, int display_side, int design_side);
static int on_left(int corner);
static int on_bottom(int corner);

int pip_corner_or_default(int corner) {
  return corner >= PIP_TOP_LEFT && corner < PIP_CORNERS ? corner : PIP_TOP_RIGHT;
}

struct pip_rect pip_window_rect(int corner, int display_width, int display_height) {
  const int chosen = pip_corner_or_default(corner);
  const int small = pip_needs_separate_windows(display_width);
  const int width = small ? PIP_SMALL_WIDTH : PIP_WINDOW_WIDTH;
  const int height = small ? PIP_SMALL_HEIGHT : PIP_WINDOW_HEIGHT;
  const int far_x = PIP_DESIGN_WIDTH - PIP_WINDOW_NEAR - width;
  const int far_y = PIP_DESIGN_HEIGHT - PIP_WINDOW_NEAR - height;
  const int design_x = on_left(chosen) ? PIP_WINDOW_NEAR : far_x;
  const int design_y = on_bottom(chosen) ? far_y : PIP_WINDOW_NEAR;
  return (struct pip_rect){
    scaled(design_x, display_width, PIP_DESIGN_WIDTH),
    scaled(design_y, display_height, PIP_DESIGN_HEIGHT),
    scaled(width, display_width, PIP_DESIGN_WIDTH),
    scaled(height, display_height, PIP_DESIGN_HEIGHT),
  };
}

struct pip_rect pip_full_rect(int display_width, int display_height) {
  return (struct pip_rect){0, 0, display_width, display_height};
}

int pip_needs_separate_windows(int display_width) {
  return display_width > PIP_HD_WIDTH;
}

struct pip_size pip_decode_size(const char *video_type) {
  if (!strcmp(video_type, "MPEG2VIDEO")) return (struct pip_size){PIP_SD_WIDTH, PIP_SD_HEIGHT};
  return (struct pip_size){PIP_HD_WIDTH, PIP_HD_HEIGHT};
}

int pip_size_holds(struct pip_size open, struct pip_size wanted) {
  return open.width >= wanted.width && open.height >= wanted.height;
}

uint32_t pip_vendor_video_codec(const char *video_type) {
  if (!strcmp(video_type, "MPEG2VIDEO")) return 1;
  if (!strcmp(video_type, "H264")) return 2;
  if (!strcmp(video_type, "HEVC")) return 14;
  return 0;
}

uint32_t pip_vendor_audio_codec(const char *audio_type) {
  if (!strcmp(audio_type, "MPEG2AUDIO")) return 1;
  if (!strcmp(audio_type, "AAC")) return 3;
  if (!strcmp(audio_type, "AAC-LATM")) return 4;
  if (!strcmp(audio_type, "AC3")) return 5;
  if (!strcmp(audio_type, "EAC3")) return 6;
  return 0;
}

struct pip_tuner_plan pip_plan_tuner(const struct pip_tuners *tuners, int picture,
  uint32_t frequency_hz) {
  const int other = 1 - picture;
  const int own = tuners->tag[picture];
  const int shared = own && own == tuners->tag[other];
  struct pip_tuner_plan plan = {0, 0, 0};
  if (tuners->tag[other] > 0 && tuners->frequency_hz[other] == frequency_hz) {
    plan.tag = tuners->tag[other];
  } else if (own > 0 && !shared && tuners->frequency_hz[picture] == frequency_hz) {
    plan.tag = own;
  } else {
    plan.claim = 1;
  }
  plan.release = own > 0 && !shared && own != plan.tag ? own : 0;
  return plan;
}

int pip_tag_held_alone(const struct pip_tuners *tuners, int picture) {
  const int own = tuners->tag[picture];
  return own > 0 && own != tuners->tag[1 - picture] ? own : 0;
}

int pip_window_zorder(int picture, int big) {
  return picture == big ? 0 : 1;
}

void pip_arrival_begin(struct pip_arrival *arrival, uint32_t displayed_before) {
  *arrival = (struct pip_arrival){.displayed_before = displayed_before};
}

void pip_arrival_wait_for_calm(struct pip_arrival *arrival, int64_t limit_ms) {
  arrival->calm_limit_ms = limit_ms;
}

void pip_arrival_hold_calm(struct pip_arrival *arrival, int64_t now_ms) {
  arrival->calm_since_ms = now_ms;
}

int pip_arrival_look(struct pip_arrival *arrival, const struct pip_look *look, int64_t now_ms) {
  if (arrival->proof) return 1;
  const int calm = arrival_is_calm(arrival, look, now_ms);
  const enum pip_proof found = proof_found(arrival, look, now_ms);
  if (calm) arrival->proof = found;
  return arrival->proof != PIP_PROOF_NONE;
}

static int arrival_is_calm(struct pip_arrival *arrival, const struct pip_look *look,
  int64_t now_ms) {
  if (now_ms >= arrival->calm_limit_ms) return 1;
  const int counts = look->readable && look->displayed != arrival->counted;
  const int stood = now_ms - arrival->counted_ms > PIP_CALM_STAND_MS;
  if (stood || (counts && look->displayed < arrival->counted)) arrival->calm_since_ms = now_ms;
  if (counts) {
    arrival->counted = look->displayed;
    arrival->counted_ms = now_ms;
  }
  return now_ms - arrival->calm_since_ms >= PIP_CALM_MS;
}

static enum pip_proof proof_found(struct pip_arrival *arrival, const struct pip_look *look,
  int64_t now_ms) {
  if (!look->readable) {
    if (!arrival->unreadable_since_ms) arrival->unreadable_since_ms = now_ms;
    const int in_doubt = now_ms - arrival->unreadable_since_ms >= PIP_DOUBT_MS;
    return in_doubt ? PIP_PROOF_UNREADABLE : PIP_PROOF_NONE;
  }
  arrival->unreadable_since_ms = 0;
  if (!look->displayed || look->displayed < arrival->displayed_before) arrival->fresh = 1;
  if (look->pts && look->pts != arrival->pts) {
    if (arrival->pts && !arrival->moves++) arrival->moving_since_ms = now_ms;
    arrival->pts = look->pts;
  }
  if (arrival->fresh && look->displayed >= PIP_DISPLAYED_ENOUGH) return PIP_PROOF_DISPLAYED;
  const int moving = arrival->moves >= PIP_DOUBT_MOVES &&
    now_ms - arrival->moving_since_ms >= PIP_DOUBT_MS;
  return moving ? PIP_PROOF_MOVING : PIP_PROOF_NONE;
}

static int scaled(int design_value, int display_side, int design_side) {
  return design_value * display_side / design_side;
}

static int on_left(int corner) {
  return corner == PIP_TOP_LEFT || corner == PIP_BOTTOM_LEFT;
}

static int on_bottom(int corner) {
  return corner == PIP_BOTTOM_LEFT || corner == PIP_BOTTOM_RIGHT;
}
