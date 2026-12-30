#ifndef FREETVBOX_TEST_MALLOC_H
#define FREETVBOX_TEST_MALLOC_H

#ifdef __linux__
#include_next <malloc.h>
#else
#define M_MMAP_THRESHOLD (-3)

static inline int mallopt(int option, int value) {
  return option == M_MMAP_THRESHOLD && value > 0;
}
#endif

#endif
