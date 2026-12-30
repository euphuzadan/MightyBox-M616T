#ifndef FREETVBOX_PRESENT_TIMING_H
#define FREETVBOX_PRESENT_TIMING_H

#include <stdint.h>

#define PRESENT_FAILED_BLIT_US 200000
#define PRESENT_FAILING_MS 3000
#define UI_LOOP_STALLED_MS 60000
#define LIST_HOLD_IDLE_MS 120000
#define LIST_HOLD_LONGEST_MS 600000

struct present_clock {
  int framebuffers;
  uint32_t period_us;
  uint32_t since_vsync_us;
  uint32_t refresh;
  int presented;
  uint32_t last_present_refresh;
  uint32_t blit_us;
};

struct framebuffer_set {
  int32_t count;
  const void *hd[2];
  const void *sd[2];
  const void *sd_display;
};

struct list_hold_clock {
  uint32_t now_ms;
  uint32_t last_input_ms;
  uint32_t last_release_ms;
};

struct present_health {
  uint32_t failing_since_ms;
};

int present_waits_for_refresh(const struct present_clock *clock);
int framebuffers_in_use(const struct framebuffer_set *set);
int framebuffer_index_moved(int32_t index, int32_t last_index, int32_t count);
int present_failed(int result, uint32_t blit_us);
void present_health_note(struct present_health *health, int failed, uint32_t now_ms);
int present_health_ok(const struct present_health *health, uint32_t now_ms);
const char *ui_loop_state(int ui_running, uint32_t last_loop_ms, uint32_t now_ms);
int scene_is_panel(const char *scene);
int scene_is_cover(const char *scene);
int scene_follows_refresh(const char *scene, uint32_t frame_us, uint32_t period_us);
int scene_holds_lists(const char *scene);
int list_refresh_held(const char *scene, const struct list_hold_clock *clock);

#endif
