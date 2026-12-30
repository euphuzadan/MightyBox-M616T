#include <stdio.h>
#include <stdlib.h>
#include "media_input.c"

#define FILE_BYTES (3 * TAIL_BYTES)

static int refuse_next = 1;

int fetch_ask(int file, const struct fetch_request *request, const void *data,
  struct fetch_reply *reply) {
  (void)file;
  (void)data;
  const int refused = refuse_next;
  refuse_next = 0;
  *reply = (struct fetch_reply){.result = refused ? AVERROR(EIO) : (int32_t)request->size};
  return 0;
}

void fetch_note_refusal(enum fetch_refusal noted) {
  (void)noted;
}

int fetch_was_refused(void) {
  return 0;
}

int fetch_was_turned_away(void) {
  return 0;
}

int fetch_note(int file, enum fetch_action action, uint32_t source, char *out, size_t size) {
  (void)file;
  (void)action;
  (void)source;
  (void)out;
  (void)size;
  return -1;
}

int channel_read(int file, void *out, size_t size) {
  (void)file;
  memset(out, 7, size);
  return 0;
}

int main(void) {
  static uint8_t out[2 * BUFFER_BYTES];
  struct opened opened = {.file = -1, .length = FILE_BYTES, .position = FILE_BYTES - 1000};
  const int grown = read_address(&opened, out, 4000);
  const int past = read_address(&opened, out, 4000);
  struct opened whole = {.file = -1, .length = FILE_BYTES, .position = FILE_BYTES - 1000};
  const int last = read_address(&whole, out, 4000);
  const int end = read_address(&whole, out, 4000);
  const int passed = grown == 4000 && past == AVERROR_EOF && last == 1000 && end == AVERROR_EOF;
  printf("%s end of a file: %d %d %d %d\n", passed ? "ok" : "FAIL", grown, past, last, end);
  return !passed;
}
