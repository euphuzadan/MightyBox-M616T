#ifndef FREETVBOX_LARGE_FILE_H
#define FREETVBOX_LARGE_FILE_H

#include <stddef.h>
#include <stdint.h>

int large_file_open(const char *path);
int large_file_seek(int fd, uint64_t offset);
uint64_t large_file_size(int fd);
int64_t large_file_read_at(int fd, uint64_t offset, void *bytes, size_t size);
int64_t large_file_modified(const char *path);

#endif
