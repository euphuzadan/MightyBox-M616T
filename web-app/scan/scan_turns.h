#ifndef FREETVBOX_WEB_SCAN_TURNS_H
#define FREETVBOX_WEB_SCAN_TURNS_H

#include <stddef.h>
#include <stdint.h>

struct scan_turns {
  int orders;
  int kb_per_second;
  int follows;
  int finish;
  int64_t window_began_ms;
  uint64_t window_bytes;
  char line[32];
  size_t line_length;
};

void scan_turns_begin(struct scan_turns *turns, int orders);
int scan_turns_take(void *context, int at_the_end, size_t bytes);
void scan_turns_obey(struct scan_turns *turns, const char *text, size_t length);
int64_t scan_turns_wait_ms(const struct scan_turns *turns, int64_t now_ms);

#endif
