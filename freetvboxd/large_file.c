#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "large_file.h"

static int seek_from(int fd, uint64_t offset, int whence, uint64_t *result);

#ifdef SYS__llseek
int large_file_open(const char *path) {
  return open(path, O_RDONLY | O_LARGEFILE);
}
#else
int large_file_open(const char *path) {
  return open(path, O_RDONLY);
}
#endif

int large_file_seek(int fd, uint64_t offset) {
  uint64_t result = 0;
  return seek_from(fd, offset, SEEK_SET, &result);
}

uint64_t large_file_size(int fd) {
  uint64_t size = 0;
  if (seek_from(fd, 0, SEEK_END, &size)) return 0;
  large_file_seek(fd, 0);
  return size;
}

int64_t large_file_read_at(int fd, uint64_t offset, void *bytes, size_t size) {
  if (large_file_seek(fd, offset)) return -1;
  return (int64_t)read(fd, bytes, size);
}

#ifdef SYS__llseek
int64_t large_file_modified(const char *path) {
  struct stat64 info;
  return syscall(SYS_stat64, path, &info) ? 0 : (int64_t)info.st_mtim.tv_sec;
}
#else
int64_t large_file_modified(const char *path) {
  struct stat info;
  return stat(path, &info) ? 0 : (int64_t)info.st_mtime;
}
#endif

#ifdef SYS__llseek
static int seek_from(int fd, uint64_t offset, int whence, uint64_t *result) {
  long long position = 0;
  const long rc = syscall(SYS__llseek, fd, (unsigned long)(offset >> 32),
    (unsigned long)(offset & 0xffffffffu), &position, whence);
  *result = (uint64_t)position;
  return rc != 0;
}
#else
static int seek_from(int fd, uint64_t offset, int whence, uint64_t *result) {
  const off_t position = lseek(fd, (off_t)offset, whence);
  *result = (uint64_t)position;
  return position < 0;
}
#endif
