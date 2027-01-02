#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "voice_clip.h"
#include "voice_link.h"

static struct voice_clip clip;
static int16_t pcm[VOICE_CLIP_SAMPLES_LIMIT];

static long long monotonic_ms(void);

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: voice-clip-test <reports> <socket>\n");
    return 2;
  }
  FILE *file = fopen(argv[1], "rb");
  if (!file) return 1;
  voice_clip_start(&clip);
  uint8_t report[VOICE_SBC_REPORT_BYTES];
  int reports = 0;
  while (fread(report, sizeof report, 1, file) == 1) {
    int level;
    voice_clip_add_report(&clip, report, sizeof report, &level);
    reports++;
  }
  fclose(file);
  int first = 0;
  const int count = voice_clip_finish(&clip, &first);
  printf("CLIP reports=%d frames=%d bad=%d speech_from=%d samples=%d\n", reports, clip.frames,
    clip.bad_frames, first, count);
  if (!count) return 1;
  char text[VOICE_TEXT_BYTES];
  const long long started = monotonic_ms();
  const enum voice_link_result result = voice_link_decode(argv[2], pcm,
    voice_clip_copy(&clip, first, count, pcm), 10, text, sizeof text);
  printf("RESULT %d ms=%lld text=\"%s\"\n", result, monotonic_ms() - started, text);
  return result != VOICE_LINK_TEXT;
}

static long long monotonic_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
