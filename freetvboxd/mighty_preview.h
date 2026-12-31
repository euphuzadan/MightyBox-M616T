#ifndef MIGHTY_PREVIEW_H
#define MIGHTY_PREVIEW_H

#include <string.h>

/* Preview builds are replaced locally. An inherited stock key or release
 * source must not enable software updates or version-specific repair. */
static inline int mighty_preview(const char *version) {
  return strstr(version, "-mighty") != NULL;
}

#endif
