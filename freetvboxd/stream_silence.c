#include "stream_silence.h"

void stream_silence_data(struct stream_silence *silence, int64_t now_ms) {
  *silence = (struct stream_silence){.last_data_ms = now_ms};
}

enum stream_silence_step stream_silence_look(const struct stream_silence *silence,
  int64_t now_ms) {
  const int64_t silent_ms = now_ms - silence->last_data_ms;
  if (silent_ms <= STREAM_SILENCE_TUNE_AGAIN_MS) return STREAM_SILENCE_WAIT;
  if (!silence->tuned_again) return STREAM_SILENCE_TUNE_AGAIN;
  if (silence->locked && now_ms - silence->locked_at_ms <= STREAM_SILENCE_AFTER_LOCK_MS) {
    return STREAM_SILENCE_WAIT;
  }
  if (!silence->asked) return STREAM_SILENCE_ASK_FOR_RECORDING;
  const int waits = silence->recording && silent_ms <= STREAM_SILENCE_RECORDING_MS;
  return waits ? STREAM_SILENCE_WAIT : STREAM_SILENCE_END;
}

void stream_silence_tuned(struct stream_silence *silence, int locked, int64_t now_ms) {
  silence->tuned_again = 1;
  silence->locked = locked;
  silence->locked_at_ms = now_ms;
}

void stream_silence_answer(struct stream_silence *silence, int recording) {
  silence->asked = 1;
  silence->recording = recording;
}
