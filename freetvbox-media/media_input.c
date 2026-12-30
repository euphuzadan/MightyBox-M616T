#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <libavutil/avstring.h>
#include <libavutil/opt.h>
#include "channel_io.h"
#include "fetch_client.h"
#include "media_input.h"
#include "part_cipher.h"
#include "text_lines.h"
#include "web_address.h"

#define BUFFER_BYTES 65536
#define TAIL_BYTES (4 * BUFFER_BYTES)
#define TITLE_PACKET_BYTES 4096
#define STATION_HEADER_BYTES 8192
#define FIRST_SOURCE 0
#define HOST_TEXT 64
#define LOCKED_ADDRESS "crypto+"
#define PROBE_BYTES "5000000"
#define PROBE_US "5000000"
#define FILE_FORMATS "mov,mp4,m4a,3gp,3g2,mj2,matroska,webm,avi,mpegts,mpeg,mp3,aac,flac,ogg," \
  "wav,asf,flv,ac3,eac3,srt"
#define NETWORK_FORMATS FILE_FORMATS ",hls"

struct opened {
  const AVClass *options;
  char *place;
  int file;
  uint32_t source;
  uint32_t titles;
  int64_t position;
  int64_t length;
  uint8_t *tail;
  int is_key;
  struct part_cipher *cipher;
};

static const AVOption place_options[] = {
  {"location", NULL, offsetof(struct opened, place), AV_OPT_TYPE_STRING, {.str = NULL}, 0, 0, 0,
    NULL},
  {0},
};
static const AVClass place_class = {.class_name = "place", .item_name = av_default_item_name,
  .option = place_options, .version = LIBAVUTIL_VERSION_INT};
static void *opened_of(void *io, void *previous);
static const AVClass address_class = {.class_name = "address", .item_name = av_default_item_name,
  .version = LIBAVUTIL_VERSION_INT, .child_next = opened_of};

static int channel = -1;
static uint32_t sources_open;
static int title_waits;
static int plays;
static int parts_locked;
static uint32_t title_source;

static int read_headers(char *out, size_t size);
static int open_named(AVIOContext *io, const char *address, AVFormatContext **out);
static int open_with(AVIOContext *io, const char *name, const char *formats,
  AVFormatContext **out);
static AVIOContext *make_io(struct opened *opened,
  int (*read_part)(void *, uint8_t *, int), int64_t (*seek_to)(void *, int64_t, int));
static int read_file(void *context, uint8_t *out, int size);
static int read_pipe(void *context, uint8_t *out, int size);
static int read_address(void *context, uint8_t *out, int size);
static int read_tail(struct opened *opened, uint8_t *out, int size);
static int fetch_part(struct opened *opened, int64_t offset, uint8_t *out, int size);
static int read_locked(void *context, uint8_t *out, int size);
static int is_turned_away(uint32_t refusal);
static const char *option_text(AVDictionary **options, const char *name);
static int64_t seek_known(void *context, int64_t offset, int whence);
static int open_address(AVFormatContext *format, AVIOContext **io, const char *address, int flags,
  AVDictionary **options);
static int64_t option_number(AVDictionary **options, const char *name);
static char *read_place(uint32_t source, const char *address);
static int close_address(AVFormatContext *format, AVIOContext *io);
static void free_io(AVIOContext *io);

int media_input_open_file(int file, AVFormatContext **out) {
  AVIOContext *io = media_input_io_file(file);
  return io ? open_with(io, NULL, FILE_FORMATS, out) : AVERROR(ENOMEM);
}

int media_input_open_address(int fetch_channel, const char *address, AVFormatContext **out) {
  channel = fetch_channel;
  AVIOContext *io = NULL;
  int result = open_address(NULL, &io, address, AVIO_FLAG_READ, NULL);
  if (result >= 0) result = open_named(io, address, out);
  if (result == AVERROR(ENOKEY)) fetch_note_refusal(FETCH_REFUSAL_COPY_PROTECTED);
  if (result == AVERROR(ENAMETOOLONG)) fetch_note_refusal(FETCH_REFUSAL_LONG_ADDRESS);
  if (result == AVERROR(EPROTONOSUPPORT)) fetch_note_refusal(FETCH_REFUSAL_ADDRESS);
  if (result < 0 && parts_locked && !fetch_was_refused()) fetch_note_refusal(FETCH_REFUSAL_KEY);
  if (result < 0 && fetch_was_turned_away() && web_address_expired(address, time(NULL))) {
    fetch_note_refusal(FETCH_REFUSAL_EXPIRED);
  }
  return result;
}

AVIOContext *media_input_io_file(int file) {
  struct opened *opened = av_mallocz(sizeof *opened);
  if (!opened) return NULL;
  opened->file = file;
  opened->length = lseek(file, 0, SEEK_END);
  const int seeks = opened->length >= 0;
  return make_io(opened, seeks ? read_file : read_pipe, seeks ? seek_known : NULL);
}

AVIOContext *media_input_io_address(int fetch_channel, const char *address) {
  channel = fetch_channel;
  AVIOContext *io = NULL;
  return open_address(NULL, &io, address, AVIO_FLAG_READ, NULL) < 0 ? NULL : io;
}

void media_input_io_close(AVIOContext *io) {
  free_io(io);
}

int media_input_take_title(char *out, size_t size) {
  char packet[TITLE_PACKET_BYTES];
  if (!title_waits) return -1;
  title_waits = 0;
  if (fetch_note(channel, FETCH_TITLE, title_source, packet, sizeof packet)) return -1;
  text_stream_title(packet, out, size);
  return 0;
}

void media_input_station(char *out, size_t size) {
  char headers[STATION_HEADER_BYTES];
  out[0] = 0;
  if (!read_headers(headers, sizeof headers)) text_station_name(headers, out, size);
}

void media_input_captions(const char *host, char *out, size_t size) {
  char headers[STATION_HEADER_BYTES];
  char address_host[HOST_TEXT];
  out[0] = 0;
  if (!host || read_headers(headers, sizeof headers)) return;
  text_caption_address(headers, out, size);
  if (web_address_host(out, address_host, sizeof address_host) || strcmp(address_host, host)) {
    out[0] = 0;
  }
}

void media_input_plays(void) {
  plays = 1;
}

void media_input_close(AVFormatContext **input) {
  if (!*input) return;
  AVIOContext *io = (*input)->pb;
  avformat_close_input(input);
  free_io(io);
}

static int read_headers(char *out, size_t size) {
  return channel < 0 || fetch_note(channel, FETCH_STATION, FIRST_SOURCE, out, size);
}

static int open_named(AVIOContext *io, const char *address, AVFormatContext **out) {
  char *name = av_strdup(address);
  if (!name) {
    free_io(io);
    return AVERROR(ENOMEM);
  }
  web_address_lower_scheme(name);
  const int result = open_with(io, name, NETWORK_FORMATS, out);
  av_free(name);
  return result;
}

static int open_with(AVIOContext *io, const char *name, const char *formats,
  AVFormatContext **out) {
  AVFormatContext *input = avformat_alloc_context();
  if (!input) {
    free_io(io);
    return AVERROR(ENOMEM);
  }
  input->pb = io;
  input->io_open = open_address;
  input->io_close2 = close_address;
  input->flags |= AVFMT_FLAG_GENPTS;
  AVDictionary *options = NULL;
  av_dict_set(&options, "format_whitelist", formats, 0);
  av_dict_set(&options, "probesize", PROBE_BYTES, 0);
  av_dict_set(&options, "analyzeduration", PROBE_US, 0);
  av_dict_set(&options, "http_persistent", "0", 0);
  av_dict_set(&options, "http_multiple", "0", 0);
  av_dict_set(&options, "extension_picky", "0", 0);
  int result = avformat_open_input(&input, name, NULL, &options);
  av_dict_free(&options);
  if (result < 0) {
    free_io(io);
    return result;
  }
  result = avformat_find_stream_info(input, NULL);
  if (result < 0) media_input_close(&input);
  *out = input;
  return result;
}

static AVIOContext *make_io(struct opened *opened,
  int (*read_part)(void *, uint8_t *, int), int64_t (*seek_to)(void *, int64_t, int)) {
  uint8_t *buffer = av_malloc(BUFFER_BYTES);
  AVIOContext *io = buffer
    ? avio_alloc_context(buffer, BUFFER_BYTES, 0, opened, read_part, NULL, seek_to)
    : NULL;
  if (io) return io;
  av_free(buffer);
  av_free(opened);
  return NULL;
}

static int read_file(void *context, uint8_t *out, int size) {
  struct opened *opened = context;
  ssize_t got;
  do got = pread(opened->file, out, (size_t)size, opened->position);
  while (got < 0 && errno == EINTR);
  if (got < 0) return AVERROR(errno);
  opened->position += got;
  return got ? (int)got : AVERROR_EOF;
}

static int read_pipe(void *context, uint8_t *out, int size) {
  const struct opened *opened = context;
  ssize_t got;
  do got = read(opened->file, out, (size_t)size);
  while (got < 0 && errno == EINTR);
  if (got < 0) return AVERROR(errno);
  return got ? (int)got : AVERROR_EOF;
}

static int read_address(void *context, uint8_t *out, int size) {
  struct opened *opened = context;
  const int in_tail = opened->length > TAIL_BYTES &&
    opened->position >= opened->length - TAIL_BYTES;
  int got = in_tail ? read_tail(opened, out, size) : 0;
  if (!got) got = fetch_part(opened, opened->position, out, size);
  if (got > 0) opened->position += got;
  return got;
}

static int read_locked(void *context, uint8_t *out, int size) {
  struct opened *opened = context;
  struct part_cipher *cipher = opened->cipher;
  size_t read = part_cipher_read(cipher, out, (size_t)size);
  while (!read) {
    size_t room = 0;
    uint8_t *waiting = part_cipher_room(cipher, &room);
    const int got = read_address(opened, waiting, (int)room);
    if (got < 0 && got != AVERROR_EOF) return got;
    if (got > 0) part_cipher_take(cipher, (size_t)got);
    else if (part_cipher_finish(cipher)) fetch_note_refusal(FETCH_REFUSAL_KEY);
    read = part_cipher_read(cipher, out, (size_t)size);
    if (got <= 0 && !read) return AVERROR_EOF;
  }
  return (int)read;
}

static int read_tail(struct opened *opened, uint8_t *out, int size) {
  const int64_t begins = opened->length - TAIL_BYTES;
  uint8_t *tail = opened->tail ? NULL : av_malloc(TAIL_BYTES);
  for (int used = 0; tail && used < TAIL_BYTES;) {
    const int got = fetch_part(opened, begins + used, tail + used, TAIL_BYTES - used);
    if (got <= 0) av_freep(&tail);
    else used += got;
  }
  if (tail) opened->tail = tail;
  if (!opened->tail) return 0;
  const int64_t left = opened->length - opened->position;
  if (left <= 0) return AVERROR_EOF;
  if (size > left) size = (int)left;
  memcpy(out, opened->tail + (opened->position - begins), (size_t)size);
  return size;
}

static int fetch_part(struct opened *opened, int64_t offset, uint8_t *out, int size) {
  if (size > FETCH_READ_LIMIT) size = FETCH_READ_LIMIT;
  const uint32_t action = plays && opened->source == FIRST_SOURCE
    ? FETCH_READ_PLAYING
    : FETCH_READ;
  const struct fetch_request request = {.action = action, .source = opened->source,
    .offset = offset, .size = (uint32_t)size};
  struct fetch_reply reply;
  if (fetch_ask(channel, &request, NULL, &reply)) return AVERROR(EIO);
  if (reply.result <= 0) return reply.result ? reply.result : AVERROR_EOF;
  if (reply.result > size || channel_read(channel, out, (size_t)reply.result)) return AVERROR(EIO);
  if (reply.titles != opened->titles) {
    opened->titles = reply.titles;
    title_source = opened->source;
    title_waits = 1;
  }
  return reply.result;
}

static int64_t seek_known(void *context, int64_t offset, int whence) {
  struct opened *opened = context;
  if (whence & AVSEEK_SIZE) return opened->length;
  whence &= ~AVSEEK_FORCE;
  if (whence == SEEK_CUR) offset += opened->position;
  if (whence == SEEK_END) offset += opened->length;
  if (offset < 0 || offset > opened->length) return AVERROR(EINVAL);
  opened->position = offset;
  return offset;
}

static int open_address(AVFormatContext *format, AVIOContext **io, const char *address, int flags,
  AVDictionary **options) {
  (void)format;
  const char *key = option_text(options, "key");
  const char *start = option_text(options, "iv");
  const int locked = key && start && av_strstart(address, LOCKED_ADDRESS, &address);
  const int is_key = option_number(options, "is_key") == 1;
  const size_t size = strlen(address);
  if (channel < 0 || flags & AVIO_FLAG_WRITE) return AVERROR(EACCES);
  if (size + 1 >= FETCH_ADDRESS_LIMIT) {
    fetch_note_refusal(FETCH_REFUSAL_LONG_ADDRESS);
    return AVERROR(ENAMETOOLONG);
  }
  uint32_t source = 0;
  while (source < FETCH_SOURCES && sources_open & 1U << source) source++;
  if (source == FETCH_SOURCES) return AVERROR(EMFILE);
  const struct fetch_request request = {.action = is_key ? FETCH_OPEN_KEY : FETCH_OPEN,
    .source = source,
    .offset = option_number(options, "offset"), .size = (uint32_t)size,
    .end = option_number(options, "end_offset")};
  struct fetch_reply reply;
  if (fetch_ask(channel, &request, address, &reply)) return AVERROR(EIO);
  if (is_key && is_turned_away(reply.refusal)) fetch_note_refusal(FETCH_REFUSAL_KEY);
  if (reply.result < 0) return reply.result;
  struct opened *opened = av_mallocz(sizeof *opened);
  if (!opened) return AVERROR(ENOMEM);
  opened->file = -1;
  opened->source = source;
  opened->position = request.offset;
  opened->length = request.offset || request.end || locked ? 0 : reply.length;
  opened->is_key = is_key;
  if (locked) opened->cipher = part_cipher_open(key, start);
  parts_locked |= locked;
  opened->options = &place_class;
  opened->place = read_place(source, address);
  *io = opened->place && !locked == !opened->cipher
    ? make_io(opened, locked ? read_locked : read_address, opened->length > 0 ? seek_known : NULL)
    : NULL;
  if (!*io) return AVERROR(ENOMEM);
  (*io)->av_class = &address_class;
  sources_open |= 1U << source;
  return 0;
}

static int64_t option_number(AVDictionary **options, const char *name) {
  const AVDictionaryEntry *found = options ? av_dict_get(*options, name, NULL, 0) : NULL;
  return found ? strtoll(found->value, NULL, 10) : 0;
}

static const char *option_text(AVDictionary **options, const char *name) {
  const AVDictionaryEntry *found = options ? av_dict_get(*options, name, NULL, 0) : NULL;
  return found ? found->value : NULL;
}

static int is_turned_away(uint32_t refusal) {
  return refusal == FETCH_REFUSAL_BY_SITE || refusal == FETCH_REFUSAL_NOT_FOUND ||
    refusal == FETCH_REFUSAL_EXPIRED;
}

static char *read_place(uint32_t source, const char *address) {
  char place[FETCH_ADDRESS_LIMIT];
  const int unknown = fetch_note(channel, FETCH_PLACE, source, place, sizeof place) || !place[0];
  return av_strdup(unknown ? address : place);
}

static void *opened_of(void *io, void *previous) {
  return previous ? NULL : ((AVIOContext *)io)->opaque;
}

static int close_address(AVFormatContext *format, AVIOContext *io) {
  (void)format;
  free_io(io);
  return 0;
}

static void free_io(AVIOContext *io) {
  if (!io) return;
  struct opened *opened = io->opaque;
  if (opened->file < 0) {
    struct fetch_reply reply;
    const struct fetch_request request = {.action = FETCH_CLOSE, .source = opened->source};
    fetch_ask(channel, &request, NULL, &reply);
    sources_open &= ~(1U << opened->source);
  }
  if (opened->is_key && opened->position != PART_CIPHER_BLOCK) {
    fetch_note_refusal(FETCH_REFUSAL_KEY);
  }
  av_freep(&io->buffer);
  av_free(opened->tail);
  part_cipher_close(opened->cipher);
  av_free(opened->place);
  av_free(opened);
  avio_context_free(&io);
}
