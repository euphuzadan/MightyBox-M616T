#ifndef FREETVBOX_OWN_STREAM_RULES_H
#define FREETVBOX_OWN_STREAM_RULES_H

#include <stddef.h>
#include <string.h>

#define OWN_STREAM_ID_PREFIX "stream-"
#define OWN_STREAM_ID_DIGITS 16
#define OWN_STREAM_ADDRESS_SIZE 1025
#define OWN_STREAM_HOST_SIZE 254

static inline int own_stream_is_id(const char *uuid) {
  return !strncmp(uuid, OWN_STREAM_ID_PREFIX, sizeof OWN_STREAM_ID_PREFIX - 1);
}

static inline int own_stream_id_good(const char *id) {
  if (!own_stream_is_id(id)) return 0;
  const char *digits = id + sizeof OWN_STREAM_ID_PREFIX - 1;
  return strlen(digits) == OWN_STREAM_ID_DIGITS &&
    strspn(digits, "0123456789abcdef") == OWN_STREAM_ID_DIGITS;
}

int own_stream_address_good(const char *address);
int own_stream_address_long(const char *address);
size_t own_stream_host_end(const char *address);
void own_stream_fold_text(const char *text, char *out, size_t size);

#endif
