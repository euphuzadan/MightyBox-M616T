#include <stdio.h>
#include "audio_scan.h"

int audio_scan_main(const char *path, const char *how) {
  (void)how;
  fprintf(stderr, "No audio scanner in this build: %s\n", path);
  return 2;
}
