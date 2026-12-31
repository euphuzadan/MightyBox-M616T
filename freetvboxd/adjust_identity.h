#pragma once
#include <stdint.h>
#include <string.h>

// Use the checksummed splash header and /etc/version, as in the installer.
static inline int adjust_identity_matches(const unsigned char header[128], const char *version) {
  uint32_t sum = 0;
  for (int i = 4; i < 128; i++) sum += header[i];
  if (header[0] != (sum & 255) || header[1] != (sum >> 8) || header[2] || header[3]) return 0;
  if (memcmp(header + 4, "M616T", sizeof "M616T")) return 0;
  const char prefix[] = "Version 1.0.2622";
  if (strncmp(version, prefix, sizeof prefix - 1)) return 0;
  const char end = version[sizeof prefix - 1];
  return !end || end == ' ' || end == '\n' || end == '\r' || end == '\t';
}
