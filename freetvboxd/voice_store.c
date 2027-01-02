#include <stdlib.h>
#include <string.h>
#include "voice_store.h"

#define BLOCK_BYTES 16384
#define ROUNDED(size) (((size) + sizeof (void *) - 1) & ~(sizeof (void *) - 1))

struct voice_store_block {
  struct voice_store_block *older;
  size_t used;
  size_t size;
  char bytes[];
};

static struct voice_store_block *new_block(struct voice_store *store, size_t size);

void *voice_store_room(struct voice_store *store, size_t size) {
  const size_t wanted = ROUNDED(size);
  struct voice_store_block *block = store->newest;
  if (!block || block->size - block->used < wanted) block = new_block(store, wanted);
  if (!block) return NULL;
  void *room = block->bytes + block->used;
  block->used += wanted;
  return room;
}

const char *voice_store_text(struct voice_store *store, const char *text) {
  const size_t size = strlen(text) + 1;
  char *copy = voice_store_room(store, size);
  return copy ? memcpy(copy, text, size) : "";
}

void voice_store_free(struct voice_store *store) {
  while (store->newest) {
    struct voice_store_block *older = store->newest->older;
    free(store->newest);
    store->newest = older;
  }
}

static struct voice_store_block *new_block(struct voice_store *store, size_t size) {
  const size_t room = size > BLOCK_BYTES ? size : BLOCK_BYTES;
  struct voice_store_block *block = calloc(1, sizeof *block + room);
  if (!block) {
    store->full = 1;
    return NULL;
  }
  block->size = room;
  block->older = store->newest;
  store->newest = block;
  return block;
}
