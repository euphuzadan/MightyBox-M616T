#include <string.h>
#include "present_timing.h"

#define PRESENT_MARGIN_US 1500
#define DOUBLE_BUFFERED 2

const char *ui_loop_state(int ui_running, uint32_t last_loop_ms, uint32_t now_ms) {
  if (!ui_running) return "off";
  if (!last_loop_ms) return "starting";
  return now_ms - last_loop_ms < UI_LOOP_STALLED_MS ? "ok" : "stalled";
}

int scene_is_panel(const char *scene) {
  return scene && !strcmp(scene, "panel");
}

int scene_is_cover(const char *scene) {
  return scene && (!strcmp(scene, "cover") || !strcmp(scene, "cover-entrance"));
}

int scene_follows_refresh(const char *scene, uint32_t frame_us, uint32_t period_us) {
  if (scene_is_panel(scene)) return frame_us + PRESENT_MARGIN_US <= period_us;
  return scene_is_cover(scene) || (scene && !strncmp(scene, "game:", 5));
}

int scene_holds_lists(const char *scene) {
  if (!scene) return 0;
  return !strcmp(scene, "intro") || !strcmp(scene, "kids-intro") ||
    !strcmp(scene, "cover-entrance") ||
    !strcmp(scene, "emulator") || !strncmp(scene, "game:", 5);
}

int list_refresh_held(const char *scene, const struct list_hold_clock *clock) {
  if (!scene_holds_lists(scene) || !clock->last_input_ms) return 0;
  if (clock->now_ms - clock->last_input_ms >= LIST_HOLD_IDLE_MS) return 0;
  return clock->now_ms - clock->last_release_ms < LIST_HOLD_LONGEST_MS;
}

static int presented_this_refresh(const struct present_clock *clock);
static int blit_crosses_refresh(const struct present_clock *clock);
static int sd_framebuffers_ready(const struct framebuffer_set *set);

int present_waits_for_refresh(const struct present_clock *clock) {
  if (clock->framebuffers < DOUBLE_BUFFERED || !clock->period_us) return 0;
  return presented_this_refresh(clock) || blit_crosses_refresh(clock);
}

int framebuffers_in_use(const struct framebuffer_set *set) {
  const int hd_ready = set->hd[0] && set->hd[1];
  const int usable = set->count >= DOUBLE_BUFFERED && hd_ready && sd_framebuffers_ready(set);
  return usable ? DOUBLE_BUFFERED : 1;
}

int framebuffer_index_moved(int32_t index, int32_t last_index, int32_t count) {
  return index >= 0 && index < count && index != last_index;
}

int present_failed(int result, uint32_t blit_us) {
  return result != 0 || blit_us > PRESENT_FAILED_BLIT_US;
}

void present_health_note(struct present_health *health, int failed, uint32_t now_ms) {
  if (!failed) {
    __atomic_store_n(&health->failing_since_ms, 0, __ATOMIC_RELEASE);
    return;
  }
  if (__atomic_load_n(&health->failing_since_ms, __ATOMIC_ACQUIRE)) return;
  __atomic_store_n(&health->failing_since_ms, now_ms ? now_ms : 1, __ATOMIC_RELEASE);
}

int present_health_ok(const struct present_health *health, uint32_t now_ms) {
  const uint32_t since = __atomic_load_n(&health->failing_since_ms, __ATOMIC_ACQUIRE);
  return !since || now_ms - since < PRESENT_FAILING_MS;
}

static int presented_this_refresh(const struct present_clock *clock) {
  return clock->presented && clock->refresh == clock->last_present_refresh;
}

static int blit_crosses_refresh(const struct present_clock *clock) {
  return (uint64_t)clock->since_vsync_us + clock->blit_us + PRESENT_MARGIN_US > clock->period_us;
}

static int sd_framebuffers_ready(const struct framebuffer_set *set) {
  return !set->sd_display || (set->sd[0] && set->sd[1]);
}
