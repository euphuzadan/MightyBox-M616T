#include <assert.h>
#include "adjust_identity.h"

static void checksum(unsigned char *header) {
  unsigned sum = 0;
  for (int i = 4; i < 128; i++) sum += header[i];
  header[0] = sum & 255;
  header[1] = sum >> 8;
}

int main(void) {
  unsigned char header[128] = {0};
  const char *version = "Version 1.0.2622 -- build date\n";
  memcpy(header + 4, "M616T", 5);
  assert(!adjust_identity_matches(header, version));
  checksum(header);
  assert(adjust_identity_matches(header, version));
  assert(adjust_identity_matches(header, "Version 1.0.2622\n"));
  assert(!adjust_identity_matches(header, ""));
  assert(!adjust_identity_matches(header, "Version 1.0.1832"));
  assert(!adjust_identity_matches(header, "Version 1.0.26220"));
  assert(!adjust_identity_matches(header, "Version 1.0.2622-dev"));
  header[4] = 'H';
  checksum(header);
  assert(!adjust_identity_matches(header, version));
  return 0;
}
