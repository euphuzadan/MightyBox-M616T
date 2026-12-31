#pragma once
#include "directory_names.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

/* Remove only credentials and mkstemp remnants, never games or HTTPS files. */
static inline int storage_clear_login(int folder) {
  int failed = unlinkat(folder, "storage.conf", 0) && errno != ENOENT;
  int copy = dup(folder);
  if (copy < 0) return -1;
  DIR *entries = fdopendir(copy);
  if (!entries) {
    close(copy);
    return -1;
  }
  for (;;) {
    const char *name = next_directory_name(entries);
    if (!name) {
      if (errno) failed = 1;
      break;
    }
    if (!strncmp(name, ".storage-", 9) && strlen(name) == 15 &&
        unlinkat(folder, name, 0) && errno != ENOENT) failed = 1;
  }
  closedir(entries);
  return fsync(folder) || failed ? -1 : 0;
}
