#include <stdlib.h>
#include <libavutil/error.h>
#include "channel_io.h"
#include "fetch_client.h"

static uint32_t refusal;

int fetch_ask(int channel, const struct fetch_request *request, const void *data,
  struct fetch_reply *reply) {
  if (channel_write(channel, request, sizeof *request)) return -1;
  if (data && channel_write(channel, data, request->size)) return -1;
  if (channel_read(channel, reply, sizeof *reply)) return -1;
  fetch_note_refusal(reply->refusal);
  return 0;
}

char *fetch_whole(int channel, const struct fetch_request *request, const void *data,
  size_t limit, size_t *size, int *cut) {
  struct fetch_reply reply;
  if (fetch_ask(channel, request, data, &reply) || reply.result < 0) return NULL;
  char *text = NULL;
  size_t used = 0;
  while (used <= limit) {
    char *grown = realloc(text, used + FETCH_READ_LIMIT + 1);
    if (!grown) break;
    text = grown;
    const struct fetch_request read = {.action = FETCH_READ, .offset = (int64_t)used,
      .size = FETCH_READ_LIMIT};
    if (fetch_ask(channel, &read, NULL, &reply)) break;
    if (reply.result <= 0) {
      text[used] = 0;
      *size = used;
      *cut = reply.result != 0 && reply.result != AVERROR_EOF;
      return text;
    }
    if (reply.result > FETCH_READ_LIMIT ||
      channel_read(channel, text + used, (size_t)reply.result)) break;
    used += (size_t)reply.result;
  }
  free(text);
  return NULL;
}

int fetch_note(int channel, enum fetch_action action, uint32_t source, char *out, size_t size) {
  const struct fetch_request request = {.action = action, .source = source,
    .size = (uint32_t)(size - 1)};
  struct fetch_reply reply;
  out[0] = 0;
  if (fetch_ask(channel, &request, NULL, &reply) || reply.result < 0) return -1;
  if ((size_t)reply.result >= size || channel_read(channel, out, (size_t)reply.result)) return -1;
  out[reply.result] = 0;
  return 0;
}

const char *fetch_refusal_word(void) {
  static const char *const words[] = {"unreadable", "no_response", "timeout", "site_error",
    "not_found", "refused_by_site", "address_expired", "too_many_redirects", "certificate",
    "address_too_long", "kind_not_supported", "stream_key", "copy_protected", "web_page",
    "address_refused", "no_random"};
  return words[refusal < sizeof words / sizeof words[0] ? refusal : 0];
}

void fetch_note_refusal(enum fetch_refusal noted) {
  if (noted > refusal) refusal = noted;
}

int fetch_was_refused(void) {
  return refusal != FETCH_REFUSAL_NONE;
}

int fetch_was_turned_away(void) {
  return refusal == FETCH_REFUSAL_BY_SITE || refusal == FETCH_REFUSAL_NOT_FOUND;
}
