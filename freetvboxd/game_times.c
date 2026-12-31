#define _GNU_SOURCE
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "game_files.h"
#include "game_times.h"

struct file_times {
  int64_t modified;
  int64_t changed;
};

static int read_times(const char *path, struct file_times *times);

int64_t game_added_time(const char *game_path) {
  struct file_times times;
  return read_times(game_path, &times) ? 0 : times.changed;
}

int64_t game_last_played_time(const char *game_path, const char *saves) {
  static const char *const suffixes[] = {GAME_SAVE_SUFFIXES};
  int64_t newest = 0;
  for (size_t i = 0; i < sizeof suffixes / sizeof suffixes[0]; i++) {
    char path[GAME_PATH_LIMIT * 2];
    game_file_save_path(game_path, saves, suffixes[i], path, sizeof path);
    struct file_times times;
    if (read_times(path, &times)) continue;
    if (times.modified > newest) newest = times.modified;
  }
  return newest;
}

#if defined(__linux__) && defined(SYS_stat64)
static int read_times(const char *path, struct file_times *times) {
  struct stat64 status;
  if (syscall(SYS_stat64, path, &status)) return -1;
  *times = (struct file_times){status.st_mtim.tv_sec, status.st_ctim.tv_sec};
  return 0;
}
#elif defined(__linux__)
static int read_times(const char *path, struct file_times *times) {
  struct stat status;
  if (stat(path, &status)) return -1;
  *times = (struct file_times){status.st_mtim.tv_sec, status.st_ctim.tv_sec};
  return 0;
}
#else
static int read_times(const char *path, struct file_times *times) {
  struct stat status;
  if (stat(path, &status)) return -1;
  *times = (struct file_times){status.st_mtimespec.tv_sec, status.st_ctimespec.tv_sec};
  return 0;
}
#endif
