#include <stdio.h>
#include <string.h>
#include "guide_gaps.h"

#define SBS 184500000
#define TEN 219500000
#define ABC 226500000

static int failures;

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  printf("FAILED %s\n", what);
}

static struct ui_guide_gaps gaps_with(const char *with_guide) {
  struct signal_channel channels[] = {
    {SBS, 36, 1, "SBS Radio 1", "s2"}, {SBS, 3, 0, "SBS ONE", "s1"}, {TEN, 10, 0, "10", "t1"},
    {ABC, 2, 0, "ABC TV", "a1"}, {ABC, 29, 1, "ABC Jazz", "a2"}, {SBS, 0, 0, "Hidden", "h1"},
  };
  const struct tvh_guide_channel listed[] = {
    {.uuid = "a1"}, {.uuid = "s1"}, {.uuid = "t1"}, {.uuid = "a2"}, {.uuid = "s2"},
  };
  unsigned char has_programmes[5];
  for (int i = 0; i < 5; i++) has_programmes[i] = strstr(with_guide, listed[i].uuid) != NULL;
  return guide_gaps_of(channels, 6, listed, has_programmes, 5);
}

int main(void) {
  struct ui_guide_gaps gaps = gaps_with("a1 t1");
  expect(gaps.networks == 1 && gaps.channels == 2, "one network has no guide");
  expect(!strcmp(gaps.names[0], "SBS ONE"), "its first TV channel names it");
  expect(!gaps_with("a1 t1 s2").networks, "one channel with a guide is enough for a network");
  gaps = gaps_with("s1");
  expect(gaps.networks == 2 && gaps.channels == 3, "two networks have no guide");
  expect(!strcmp(gaps.names[0], "10") && !strcmp(gaps.names[1], "ABC TV"), "both are named");
  gaps = gaps_with("");
  expect(gaps.networks == 3 && gaps.channels == 5, "more networks than names still count");
  if (failures) return 1;
  printf("guide_gaps_test: ok\n");
  return 0;
}
