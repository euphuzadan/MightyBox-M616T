#ifndef FREETVBOX_VOICE_STORE_H
#define FREETVBOX_VOICE_STORE_H

#include <stddef.h>

struct voice_store_block;

struct voice_store {
  struct voice_store_block *newest;
  int full;
};

void *voice_store_room(struct voice_store *store, size_t size);
const char *voice_store_text(struct voice_store *store, const char *text);
void voice_store_free(struct voice_store *store);

#endif
