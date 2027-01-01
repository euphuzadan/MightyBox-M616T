#include "ended_recordings.h"

int ended_recordings_shown(const struct ui_recording *shown, int count,
  ended_recordings_records_fn records) {
  for (int i = 0; i < count; i++) {
    if (shown[i].recording_now && !records(shown[i].uuid)) return 1;
  }
  return 0;
}

int ended_recordings_due(const struct ui_recording *shown, int count, int64_t looked, int64_t now) {
  for (int i = 0; i < count; i++) {
    const int64_t due = shown[i].stop_time + ENDED_RECORDINGS_LOOK_SECONDS;
    if (shown[i].recording_now && looked < due && due <= now) return 1;
  }
  return 0;
}
