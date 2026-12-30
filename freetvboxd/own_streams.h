#ifndef FREETVBOX_OWN_STREAMS_H
#define FREETVBOX_OWN_STREAMS_H

#include <stdint.h>
#include "own_stream_rules.h"
#include "ui.h"

#define OWN_STREAMS_LIMIT 100
#define OWN_STREAMS_TV_START 800
#define OWN_STREAMS_RADIO_START 900
#define OWN_STREAM_REFUSAL_SIZE 24
#define OWN_STREAMS_DAMAGED_ENDING ".damaged"
#define OWN_STREAM_CODEC_SIZE 16

enum own_stream_health {
  OWN_STREAM_UNCHECKED,
  OWN_STREAM_PLAYS,
  OWN_STREAM_SILENT,
};

enum own_stream_kind {
  OWN_STREAM_TV,
  OWN_STREAM_RADIO,
  OWN_STREAM_KIND_UNKNOWN,
};

enum own_streams_answer {
  OWN_STREAMS_OK,
  OWN_STREAMS_FULL,
  OWN_STREAMS_BAD_ADDRESS,
  OWN_STREAMS_LONG_ADDRESS,
  OWN_STREAMS_BAD_NAME,
  OWN_STREAMS_KNOWN,
  OWN_STREAMS_NOT_FOUND,
  OWN_STREAMS_BAD_ORDER,
  OWN_STREAMS_NOT_SAVED,
};

struct own_stream {
  char id[UI_CHANNEL_UUID_SIZE];
  char name[UI_TEXT];
  char address[OWN_STREAM_ADDRESS_SIZE];
  int radio;
  int number;
  int trial;
  enum own_stream_health health;
  int64_t checked_at;
  int64_t silent_since;
  char refusal[OWN_STREAM_REFUSAL_SIZE];
  char codec[OWN_STREAM_CODEC_SIZE];
  int64_t logo;
};

struct own_stream_wish {
  const char *name;
  const char *address;
  int radio;
};

void own_streams_load(const char *path);
int own_streams_copy(struct own_stream *out, int limit);
int own_streams_find(const char *id, struct own_stream *out);
int own_streams_gone(const char *id);
int own_streams_append(struct ui_channel *channels, int count, int limit);
enum own_streams_answer own_streams_add(const struct own_stream_wish *wish, char *id, size_t size);
enum own_streams_answer own_streams_try(const struct own_stream_wish *wish, char *id, size_t size);
int own_streams_end_trial(const char *kept_id);
enum own_streams_answer own_streams_change(const char *id, const char *name, const char *address);
enum own_streams_answer own_streams_remove(const char *id);
enum own_streams_answer own_streams_order(int radio, const char (*ids)[UI_CHANNEL_UUID_SIZE],
  int count);
enum own_streams_answer own_streams_note_logo(const char *id, int64_t version);
void own_streams_note_plays(const char *id, enum own_stream_kind kind, int64_t now);
void own_streams_note_silent(const char *id, const char *refusal, const char *codec, int64_t now);

#endif
