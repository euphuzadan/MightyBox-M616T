#ifndef FREETVBOX_STREAM_SILENCE_H
#define FREETVBOX_STREAM_SILENCE_H

#include <stdint.h>

#define STREAM_SILENCE_TUNE_AGAIN_MS 10000
#define STREAM_SILENCE_AFTER_LOCK_MS 5000
#define STREAM_SILENCE_RECORDING_MS 30000

enum stream_silence_step {
  STREAM_SILENCE_WAIT,
  STREAM_SILENCE_TUNE_AGAIN,
  STREAM_SILENCE_ASK_FOR_RECORDING,
  STREAM_SILENCE_END,
};

struct stream_silence {
  int64_t last_data_ms;
  int64_t locked_at_ms;
  int tuned_again;
  int locked;
  int asked;
  int recording;
};

void stream_silence_data(struct stream_silence *silence, int64_t now_ms);
enum stream_silence_step stream_silence_look(const struct stream_silence *silence, int64_t now_ms);
void stream_silence_tuned(struct stream_silence *silence, int locked, int64_t now_ms);
void stream_silence_answer(struct stream_silence *silence, int recording);

#endif
