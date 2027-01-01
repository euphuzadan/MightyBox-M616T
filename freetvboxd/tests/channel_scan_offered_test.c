#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "channel_scan_known.h"
#include "channel_scan_offered.h"

#define OFFERED_PATH "build/tests/channel-scan-offered.txt"
#define OLD_PATH "build/tests/channel-scan-old.txt"
#define NOW 1798553332

static int failures;

static void expect(int passed, const char *what);

int main(void) {
  const struct channel_scan_mux seven = {.frequency_hz = 177500000, .onid = 4115, .tsid = 1282};
  const struct channel_scan_mux moved = {.frequency_hz = 571500000, .onid = 4115, .tsid = 1282};
  const struct channel_scan_mux other = {.frequency_hz = 564500000, .onid = 4115, .tsid = 1298};
  const struct channel_scan_mux renamed = {.frequency_hz = 177500000, .onid = 4115, .tsid = 1283};
  const struct channel_scan_mux bare = {.frequency_hz = 226500000, .tsid = 65535};
  const struct channel_scan_mux bare_elsewhere = {.frequency_hz = 219500000, .tsid = 65535};
  unlink(OFFERED_PATH);
  expect(!channel_scan_offered_load(OFFERED_PATH), "no file is reported");
  expect(!channel_scan_offered_has(&seven, 1312), "with no file nothing is kept away");
  channel_scan_offered_note(&seven, 1312);
  channel_scan_offered_note(&seven, 1312);
  channel_scan_offered_note(&bare, 5);
  channel_scan_offered_note(&seven, 0);
  expect(!channel_scan_offered_save(OFFERED_PATH), "the file is saved");
  expect(channel_scan_offered_load(OFFERED_PATH), "and read");
  expect(channel_scan_offered_has(&moved, 1312), "a broadcast is known on another frequency too");
  expect(!channel_scan_offered_has(&other, 1312), "not with another stream id");
  expect(!channel_scan_offered_has(&seven, 1316), "a new broadcast of the frequency is not known");
  expect(channel_scan_offered_has(&bare, 5) && !channel_scan_offered_has(&bare_elsewhere, 5),
    "without ids the frequency counts");
  expect(!channel_scan_offered_has(&seven, 0), "no service id is never known");
  channel_scan_offered_forget(&seven, 1312);
  channel_scan_offered_forget(&seven, 1312);
  expect(!channel_scan_offered_has(&seven, 1312) && channel_scan_offered_has(&bare, 5),
    "one broadcast is forgotten");
  expect(!channel_scan_offered_save_loaded() && channel_scan_offered_load(OFFERED_PATH) &&
    !channel_scan_offered_has(&seven, 1312) && channel_scan_offered_has(&bare, 5),
    "and the file that was read says so too");
  const struct channel_scan_mux later = {.frequency_hz = 177500000, .onid = 4115, .tsid = 1284};
  channel_scan_offered_note(&seven, 1320);
  channel_scan_offered_note(&moved, 1320);
  expect(channel_scan_offered_has(&later, 1320), "a copy leaves the line of the first frequency");
  FILE *file = fopen(OFFERED_PATH, "w");
  fprintf(file, "4115 1282 1312 0\nbroken\n4115 12\n4115 1282 1316 0\n");
  fclose(file);
  channel_scan_offered_load(OFFERED_PATH);
  expect(channel_scan_offered_has(&seven, 1312) && channel_scan_offered_has(&seven, 1316),
    "a broken line loses only itself");
  expect(!channel_scan_offered_has(&renamed, 1312), "a line with no frequency goes by stream id");
  channel_scan_offered_note(&seven, 1312);
  expect(channel_scan_offered_has(&renamed, 1312) && !channel_scan_offered_has(&renamed, 1316),
    "a line with a frequency survives a new stream id");
  channel_scan_offered_note(&renamed, 1312);
  channel_scan_offered_note(&moved, 1312);
  expect(channel_scan_offered_has(&seven, 1312), "a frequency and its copy are both kept");
  channel_scan_offered_save(OFFERED_PATH);
  file = fopen(OFFERED_PATH, "r");
  char lines[256] = "";
  const size_t size = fread(lines, 1, sizeof lines - 1, file);
  fclose(file);
  expect(size && strstr(lines, "4115 1283 1312 177500000\n") &&
    strstr(lines, "4115 1282 1312 571500000\n") && strstr(lines, "4115 1282 1316 0\n") &&
    !strstr(lines, "4115 1282 1312 0\n"), "each line has its frequency, and an old one goes");
  channel_scan_offered_note(&renamed, 1312);
  channel_scan_offered_save(OFFERED_PATH);
  char again[256] = "";
  file = fopen(OFFERED_PATH, "r");
  fread(again, 1, sizeof again - 1, file);
  fclose(file);
  expect(!strcmp(lines, again), "a broadcast that is noted again changes nothing in the file");
  channel_scan_offered_forget(&moved, 1312);
  channel_scan_offered_forget(&renamed, 1312);
  expect(!channel_scan_offered_has(&seven, 1312) && !channel_scan_offered_has(&moved, 1312),
    "a broadcast is forgotten on each frequency");
  channel_scan_known_note(177500000, NOW);
  channel_scan_known_save(OLD_PATH);
  file = fopen(OLD_PATH, "r");
  unsigned frequency = 0;
  long long at = 0;
  expect(file && fscanf(file, "%u %lld", &frequency, &at) == 2 && frequency == 177500000 &&
    at == NOW, "the file of 1.0.15 keeps its form");
  if (file) fclose(file);
  unlink(OFFERED_PATH);
  unlink(OLD_PATH);
  if (failures) return 1;
  printf("channel_scan_offered_test: ok\n");
  return 0;
}

static void expect(int passed, const char *what) {
  if (passed) return;
  printf("FAIL channel_scan_offered_test: %s\n", what);
  failures++;
}
