#ifndef FREETVBOX_MEDIA_FETCH_CLIENT_H
#define FREETVBOX_MEDIA_FETCH_CLIENT_H

#include <stddef.h>
#include "fetcher.h"

int fetch_ask(int channel, const struct fetch_request *request, const void *data,
  struct fetch_reply *reply);
char *fetch_whole(int channel, const struct fetch_request *request, const void *data,
  size_t limit, size_t *size, int *cut);
int fetch_note(int channel, enum fetch_action action, uint32_t source, char *out, size_t size);
const char *fetch_refusal_word(void);
void fetch_note_refusal(enum fetch_refusal noted);
int fetch_was_refused(void);
int fetch_was_turned_away(void);

#endif
