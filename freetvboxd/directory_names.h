#ifndef FREETVBOX_DIRECTORY_NAMES_H
#define FREETVBOX_DIRECTORY_NAMES_H

#include <dirent.h>
#include <errno.h>
#include <stddef.h>

/* Even a small file can have a directory cookie wider than 32 bits. */
static inline const char *next_directory_name(DIR *directory) {
  errno = 0;
#if defined(__linux__) && defined(__GLIBC__) && defined(__arm__)
  const struct dirent64 *entry = readdir64(directory);
#else
  const struct dirent *entry = readdir(directory);
#endif
  return entry ? entry->d_name : NULL;
}

#endif
