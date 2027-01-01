#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "folder_reader.h"
#include "recordings_wait.h"

#define PATH_LIMIT 300
#define FETCH_ENDING ".mpg"

static int fetch_waits(const struct recordings_wait_places *places);
static int kept_waits(const struct recordings_wait_places *places);
static int was_restored(const char *list, const char *id);
static int only_digits(const char *text);

int recordings_wait(const struct recordings_wait_places *places) {
  return fetch_waits(places) || kept_waits(places);
}

static int fetch_waits(const struct recordings_wait_places *places) {
  if (!access(places->fetch_done, F_OK)) return 0;
  struct folder_reader *folder = folder_open(places->fetch);
  if (!folder) return 0;
  int found = 0;
  for (struct folder_entry entry; !found && folder_next(folder, &entry) > 0;) {
    const char *ending = strrchr(entry.name, '.');
    found = ending && !strcmp(ending, FETCH_ENDING);
  }
  folder_close(folder);
  return found;
}

static int kept_waits(const struct recordings_wait_places *places) {
  struct folder_reader *folder = folder_open(places->kept);
  if (!folder) return 0;
  int found = 0;
  for (struct folder_entry entry; !found && folder_next(folder, &entry) > 0;) {
    found = only_digits(entry.name) && !was_restored(places->restored, entry.name);
  }
  folder_close(folder);
  return found;
}

static int was_restored(const char *list, const char *id) {
  FILE *file = fopen(list, "r");
  if (!file) return 0;
  char line[PATH_LIMIT];
  int found = 0;
  while (!found && fgets(line, sizeof line, file)) {
    line[strcspn(line, "\r\n")] = 0;
    found = !strcmp(line, id);
  }
  fclose(file);
  return found;
}

static int only_digits(const char *text) {
  if (!*text) return 0;
  while (isdigit((unsigned char)*text)) text++;
  return !*text;
}
