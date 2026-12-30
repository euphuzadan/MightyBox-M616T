#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include "recordings_wait.h"

static int failures;

static void put(const char *path, const char *text);
static void expect(int passed, const char *what);

int main(void) {
  char root[] = "/tmp/recordings-wait-XXXXXX";
  if (!mkdtemp(root)) return 1;
  char fetch[96], done[96], kept[96], restored[96], path[160];
  snprintf(fetch, sizeof fetch, "%s/PVR", root);
  snprintf(done, sizeof done, "%s/fetch-import.done", root);
  snprintf(kept, sizeof kept, "%s/kept", root);
  snprintf(restored, sizeof restored, "%s/kept-restored", root);
  const struct recordings_wait_places places = {fetch, done, kept, restored};
  expect(!recordings_wait(&places), "an empty drive has nothing");
  mkdir(fetch, 0755);
  snprintf(path, sizeof path, "%s/index.dat", fetch);
  put(path, "");
  expect(!recordings_wait(&places), "other files are not recordings");
  snprintf(path, sizeof path, "%s/1.mpg", fetch);
  put(path, "");
  expect(recordings_wait(&places), "Fetch recordings are there");
  put(done, "");
  expect(!recordings_wait(&places), "they were offered before");
  mkdir(kept, 0755);
  snprintf(path, sizeof path, "%s/20261230", kept);
  mkdir(path, 0755);
  expect(recordings_wait(&places), "kept recordings are there");
  put(restored, "20261230\n");
  expect(!recordings_wait(&places), "they were restored before");
  if (failures) return 1;
  printf("recordings_wait_test: ok\n");
  return 0;
}

static void put(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) exit(1);
  fputs(text, file);
  fclose(file);
}

static void expect(int passed, const char *what) {
  if (passed) return;
  printf("FAIL recordings_wait_test: %s\n", what);
  failures++;
}
