#include <stdarg.h>
#include <stdio.h>
#include "monotonic.h"
#include "pip_log.h"

#define WORDS_TEXT 512

static void write_line(const char *start, const char *format, va_list args);

void pip_say(const char *format, ...) {
  va_list args;
  va_start(args, format);
  write_line("PIP ", format, args);
  va_end(args);
}

void pip_step(const char *format, ...) {
  va_list args;
  va_start(args, format);
  write_line("PIP STEP ", format, args);
  va_end(args);
}

static void write_line(const char *start, const char *format, va_list args) {
  char words[WORDS_TEXT];
  char line[WORDS_TEXT + 64];
  vsnprintf(words, sizeof words, format, args);
  snprintf(line, sizeof line, "FREETVBOXD %s%s AT_MS=%lld\n", start, words,
    (long long)monotonic_ms());
  fputs(line, stdout);
  fflush(stdout);
}
