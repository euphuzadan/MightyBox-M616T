#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "directory_names.h"
#include "open_files.h"

#define ACCESS_MODE 3
#define OCTAL 8
#define FLAGS_LINE "flags:"

static int any_process_holds(const char *proc_root, const char *path, int writing);
static int process_holds(const char *proc_root, const char *pid, const char *path, int writing);
static int opened_to_write(const char *proc_root, const char *pid, const char *descriptor);
static int names_process(const char *name);

int open_files_any(const char *proc_root, const char *path) {
  return any_process_holds(proc_root, path, 0);
}

int open_files_written(const char *proc_root, const char *path) {
  return any_process_holds(proc_root, path, 1);
}

static int any_process_holds(const char *proc_root, const char *path, int writing) {
  DIR *processes = opendir(proc_root);
  if (!processes) return 0;
  int found = 0;
  const char *name;
  while (!found && (name = next_directory_name(processes))) {
    if (names_process(name)) {
      found = process_holds(proc_root, name, path, writing);
    }
  }
  /* An interrupted scan must not authorise modifying a recording. */
  if (!found && errno) found = 1;
  closedir(processes);
  return found;
}

static int process_holds(const char *proc_root, const char *pid, const char *path, int writing) {
  char folder[PATH_MAX];
  snprintf(folder, sizeof folder, "%s/%s/fd", proc_root, pid);
  DIR *descriptors = opendir(folder);
  if (!descriptors) return 0;
  int found = 0;
  const char *name;
  while (!found && (name = next_directory_name(descriptors))) {
    if (name[0] == '.') continue;
    char link[PATH_MAX];
    char target[PATH_MAX];
    snprintf(link, sizeof link, "%s/%s", folder, name);
    const ssize_t length = readlink(link, target, sizeof target - 1);
    if (length <= 0) continue;
    target[length] = 0;
    found = !strcmp(target, path) &&
      (!writing || opened_to_write(proc_root, pid, name));
  }
  if (!found && errno && errno != ENOENT && errno != ESRCH) found = 1;
  closedir(descriptors);
  return found;
}

static int opened_to_write(const char *proc_root, const char *pid, const char *descriptor) {
  char path[PATH_MAX];
  snprintf(path, sizeof path, "%s/%s/fdinfo/%s", proc_root, pid, descriptor);
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  char line[64];
  long flags = 0;
  while (fgets(line, sizeof line, file)) {
    if (strncmp(line, FLAGS_LINE, strlen(FLAGS_LINE))) continue;
    flags = strtol(line + strlen(FLAGS_LINE), NULL, OCTAL);
  }
  fclose(file);
  return (flags & ACCESS_MODE) != 0;
}

static int names_process(const char *name) {
  if (!name[0]) return 0;
  for (const char *at = name; *at; at++) if (!isdigit((unsigned char)*at)) return 0;
  return 1;
}
