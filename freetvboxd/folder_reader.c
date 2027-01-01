#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "folder_reader.h"

#define FOLDER_BUFFER_BYTES 16384

struct folder_reader {
  int descriptor;
#ifdef __linux__
  long size;
  long at;
  _Alignas(8) char buffer[FOLDER_BUFFER_BYTES];
#else
  DIR *directory;
#endif
};

static int read_entry(struct folder_reader *folder, struct folder_entry *entry);

struct folder_reader *folder_open(const char *path) {
  const int descriptor = open(path, O_RDONLY | O_DIRECTORY | O_NONBLOCK | O_CLOEXEC);
  if (descriptor < 0) return NULL;
  struct folder_reader *folder = folder_open_descriptor(descriptor);
  if (!folder) close(descriptor);
  return folder;
}

int folder_next(struct folder_reader *folder, struct folder_entry *entry) {
  const int found = read_entry(folder, entry);
  if (found >= 0) return found;
  const int error = errno;
  if (error == ENOENT) return 0;
  printf("FOLDER NOT_READ errno=%d\n", error);
  errno = error;
  return -1;
}

int folder_descriptor(const struct folder_reader *folder) {
  return folder->descriptor;
}

#ifdef __linux__
struct folder_reader *folder_open_descriptor(int descriptor) {
  struct folder_reader *folder = malloc(sizeof *folder);
  if (!folder) return NULL;
  folder->descriptor = descriptor;
  folder->size = 0;
  folder->at = 0;
  return folder;
}

void folder_close(struct folder_reader *folder) {
  close(folder->descriptor);
  free(folder);
}

static int read_entry(struct folder_reader *folder, struct folder_entry *entry) {
  if (folder->at >= folder->size) {
    folder->at = 0;
    folder->size = syscall(SYS_getdents64, folder->descriptor, folder->buffer,
      sizeof folder->buffer);
    if (folder->size <= 0) return folder->size ? -1 : 0;
  }
  const struct dirent64 *found = (const void *)(folder->buffer + folder->at);
  folder->at += found->d_reclen;
  *entry = (struct folder_entry){found->d_name, found->d_type};
  return 1;
}
#else
struct folder_reader *folder_open_descriptor(int descriptor) {
  struct folder_reader *folder = malloc(sizeof *folder);
  if (!folder) return NULL;
  folder->descriptor = descriptor;
  folder->directory = fdopendir(descriptor);
  if (folder->directory) return folder;
  free(folder);
  return NULL;
}

void folder_close(struct folder_reader *folder) {
  closedir(folder->directory);
  free(folder);
}

static int read_entry(struct folder_reader *folder, struct folder_entry *entry) {
  errno = 0;
  const struct dirent *found = readdir(folder->directory);
  if (!found) return errno ? -1 : 0;
  *entry = (struct folder_entry){found->d_name, found->d_type};
  return 1;
}
#endif
