#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <libavformat/avformat.h>
#include <libavutil/avstring.h>
#include <libavutil/opt.h>
#include <libavutil/time.h>
#include "channel_io.h"
#include "confine.h"
#include "fetcher.h"
#include "guarded_connect.h"
#include "open_pace.h"
#include "random_source.h"
#include "server_search.h"
#include "web_address.h"

#define FETCHER_MEMORY_MB 96
#define FETCHER_OPEN_FILES 24
#define NETWORK_WAIT_US "10000000"
#define HOME_WAIT_US "4000000"
#define HOST_TEXT 64
#define AGENT "Freetvbox"
#define CERTIFICATES "/etc/ca.pem"
#define DASH_ENDING ".mpd"
#define ASK_FOR_CAPTIONS "getCaptionInfo.sec: 1\r\n"

struct source {
  AVIOContext *io;
  int64_t position;
  char *title;
  uint32_t titles;
  int ended;
};

struct URLContext;
struct URLContext *ffio_geturlcontext(AVIOContext *io);
int ff_http_do_new_request2(struct URLContext *connection, const char *address,
  AVDictionary **options);

static struct address_limits limits;
static int public_wait_ms;
static int playing_wait_ms;
static int reader_channel;
static int64_t give_up_at;
static char same_host[HOST_TEXT];
static struct source sources[FETCH_SOURCES];
static AVIOContext *idle[FETCH_IDLE_CONNECTIONS];
static int oldest_idle;

static void serve(int channel);
static int answer(int channel, const struct fetch_request *request);
static int answer_open(int channel, const struct fetch_request *request);
static AVDictionary *part_options(const struct fetch_request *request);
static int answer_question(int channel, const struct fetch_request *request);
static int answer_search(int channel);
static int answer_read(int channel, const struct fetch_request *request);
static int answer_note(int channel, const struct fetch_request *request);
static int open_source(struct source *source, char *address, AVDictionary *options);
static int open_again(struct source *source, const char *address, const AVDictionary *options);
static AVIOContext *take_idle(const char *address);
static void keep_idle(AVIOContext *io);
static int is_answer(int result);
static int open_same_host(struct source *source, char *address, AVDictionary *options);
static void close_source(struct source *source);
static uint32_t kind_refusal(const struct source *source, const char *address);
static int is_web_page(const char *type);
static int is_dash(const char *type, const char *address);
static uint8_t *place_of(const AVIOContext *io);
static void note_title(struct source *source);
static uint32_t refusal_of(int result);
static uint32_t site_refusal(int result);
static int read_source(struct source *source, int64_t offset, uint8_t *out, int size);
static void wait_at_most(int ms);
static int must_stop(void *unused);
static int reader_left(void);
static int network_result(int result);
static int send_opened(int channel, const struct source *source, int result);
static int send_reply(int channel, struct fetch_reply reply);

struct address_limits fetcher_address_limits(void) {
  return (struct address_limits){same_host[0] ? same_host : limits.only_host, limits.public_only,
    limits.refused_host};
}

pid_t fetcher_start(const struct fetcher_settings *settings, int *channel) {
  int pair[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) return -1;
  const pid_t child = fork();
  if (child < 0) return -1;
  if (child) {
    close(pair[1]);
    *channel = pair[0];
    return child;
  }
  limits = settings->limits;
  public_wait_ms = settings->public_wait_ms;
  playing_wait_ms = settings->playing_wait_ms;
  if (dup2(pair[1], 0) || dup2(2, 1) != 1) _exit(1);
  confine_close_from(3);
  random_source_open();
  const struct confine_limits confined = {FETCHER_MEMORY_MB, FETCHER_OPEN_FILES};
  if (confine_to(settings->root, CONFINE_FETCHER_ID) || confine_lock(&confined)) _exit(1);
  signal(SIGPIPE, SIG_IGN);
  serve(0);
  _exit(0);
}

static void serve(int channel) {
  reader_channel = channel;
  struct fetch_request request;
  while (!channel_read(channel, &request, sizeof request)) {
    if (request.source >= FETCH_SOURCES || answer(channel, &request)) return;
  }
}

static int answer(int channel, const struct fetch_request *request) {
  if (request->action == FETCH_OPEN || request->action == FETCH_OPEN_SAME_HOST ||
    request->action == FETCH_OPEN_KEY) {
    return answer_open(channel, request);
  }
  const int asks_note = request->action == FETCH_TITLE || request->action == FETCH_STATION ||
    request->action == FETCH_PLACE;
  if (asks_note) return answer_note(channel, request);
  const int asks_home = request->action == FETCH_ASK || request->action == FETCH_SEARCH;
  if (asks_home && limits.public_only) return -1;
  if (request->action == FETCH_ASK) return answer_question(channel, request);
  if (request->action == FETCH_SEARCH) return answer_search(channel);
  if (request->action == FETCH_READ || request->action == FETCH_READ_PLAYING) {
    return answer_read(channel, request);
  }
  if (request->action != FETCH_CLOSE) return -1;
  close_source(&sources[request->source]);
  return send_reply(channel, (struct fetch_reply){0});
}

static int answer_open(int channel, const struct fetch_request *request) {
  char address[FETCH_ADDRESS_LIMIT];
  if (!request->size || request->size >= sizeof address) return -1;
  if (channel_read(channel, address, request->size)) return -1;
  address[request->size] = 0;
  struct source *source = &sources[request->source];
  close_source(source);
  AVDictionary *options = part_options(request);
  int result = request->action == FETCH_OPEN_SAME_HOST
    ? open_same_host(source, address, options)
    : open_source(source, address, options);
  source->position = request->offset;
  const uint32_t refusal = result >= 0 && request->action == FETCH_OPEN
    ? kind_refusal(source, address)
    : FETCH_REFUSAL_NONE;
  if (refusal != FETCH_REFUSAL_NONE) {
    close_source(source);
    return send_reply(channel, (struct fetch_reply){.result = AVERROR_INVALIDDATA,
      .refusal = refusal, .length = -1});
  }
  return send_opened(channel, source, result);
}

static AVDictionary *part_options(const struct fetch_request *request) {
  AVDictionary *options = NULL;
  av_dict_set_int(&options, "offset", request->offset, 0);
  av_dict_set_int(&options, "end_offset", request->end, 0);
  return options;
}

static int answer_question(int channel, const struct fetch_request *request) {
  char question[FETCH_QUESTION_LIMIT];
  if (request->size < 3 || request->size > sizeof question) return -1;
  if (channel_read(channel, question, request->size) || question[request->size - 1]) return -1;
  const char *action = question + strlen(question) + 1;
  if (action >= question + request->size) return -1;
  const char *body = action + strlen(action) + 1;
  if (body >= question + request->size) return -1;
  struct source *source = &sources[request->source];
  close_source(source);
  AVDictionary *options = NULL;
  char header[256];
  static char coded[FETCH_QUESTION_LIMIT * 2];
  size_t used = 0;
  for (const char *at = body; *at; at++, used += 2) {
    snprintf(coded + used, sizeof coded - used, "%02x", (unsigned char)*at);
  }
  snprintf(header, sizeof header, "SOAPACTION: \"%s\"\r\n", action);
  av_dict_set(&options, "headers", header, 0);
  av_dict_set(&options, "content_type", "text/xml; charset=\"utf-8\"", 0);
  av_dict_set(&options, "post_data", coded, 0);
  return send_opened(channel, source, open_same_host(source, question, options));
}

static int answer_search(int channel) {
  static char found[FETCH_READ_LIMIT];
  const int size = server_search(found, sizeof found);
  if (send_reply(channel, (struct fetch_reply){.result = size})) return -1;
  return size ? channel_write(channel, found, (size_t)size) : 0;
}

static int answer_read(int channel, const struct fetch_request *request) {
  static uint8_t buffer[FETCH_READ_LIMIT];
  if (request->size > sizeof buffer) return -1;
  struct source *source = &sources[request->source];
  wait_at_most(request->action == FETCH_READ_PLAYING ? playing_wait_ms : public_wait_ms);
  const int got = source->io
    ? read_source(source, request->offset, buffer, (int)request->size)
    : AVERROR(EBADF);
  if (got > 0) note_title(source);
  if (send_reply(channel, (struct fetch_reply){.result = got, .refusal = refusal_of(got),
    .titles = source->titles})) return -1;
  return got > 0 ? channel_write(channel, buffer, (size_t)got) : 0;
}

static int answer_note(int channel, const struct fetch_request *request) {
  const struct source *source = &sources[request->source];
  uint8_t *told = NULL;
  if (request->action == FETCH_STATION && source->io) {
    av_opt_get(source->io, "icy_metadata_headers", AV_OPT_SEARCH_CHILDREN, &told);
  }
  if (request->action == FETCH_PLACE && source->io) told = place_of(source->io);
  const char *note = request->action == FETCH_TITLE ? source->title : (const char *)told;
  const size_t whole = note ? strlen(note) : 0;
  const size_t size = whole < request->size ? whole : request->size;
  const int failed = send_reply(channel, (struct fetch_reply){.result = (int32_t)size}) ||
    (size && channel_write(channel, note, size));
  av_free(told);
  return failed ? -1 : 0;
}

static int open_same_host(struct source *source, char *address, AVDictionary *options) {
  const int unclear = web_address_host(address, same_host, sizeof same_host);
  if (unclear || (limits.only_host && strcmp(limits.only_host, same_host))) {
    same_host[0] = 0;
    av_dict_free(&options);
    return AVERROR(EPROTONOSUPPORT);
  }
  av_dict_set(&options, "rw_timeout", HOME_WAIT_US, 0);
  const int result = open_source(source, address, options);
  same_host[0] = 0;
  return result;
}

static int open_source(struct source *source, char *address, AVDictionary *options) {
  guard_start();
  random_source_forget_failure();
  if (!web_address_usable(address)) {
    av_dict_free(&options);
    return AVERROR(EPROTONOSUPPORT);
  }
  source->position = 0;
  source->ended = 0;
  wait_at_most(public_wait_ms);
  const int again = open_again(source, address, options);
  if (again >= 0 || is_answer(again)) {
    av_dict_free(&options);
    return again;
  }
  av_dict_set(&options, "protocol_whitelist", "http,https,tcp,tls", 0);
  if (!limits.public_only) {
    av_dict_set(&options, "rw_timeout", NETWORK_WAIT_US, AV_DICT_DONT_OVERWRITE);
  }
  if (limits.only_host) av_dict_set(&options, "headers", ASK_FOR_CAPTIONS, AV_DICT_DONT_OVERWRITE);
  av_dict_set(&options, "user_agent", AGENT, 0);
  av_dict_set(&options, "tls_verify", "1", 0);
  av_dict_set(&options, "ca_file", CERTIFICATES, 0);
  if (limits.public_only) av_dict_set(&options, "multiple_requests", "1", 0);
  const AVIOInterruptCB stop = {must_stop, NULL};
  const int result = avio_open2(&source->io, address, AVIO_FLAG_READ, &stop, &options);
  av_dict_free(&options);
  return network_result(result);
}

static int open_again(struct source *source, const char *address, const AVDictionary *options) {
  AVIOContext *io = take_idle(address);
  if (!io) return AVERROR(EAGAIN);
  open_pace_hold();
  AVDictionary *part = NULL;
  av_dict_copy(&part, options, 0);
  io->buf_ptr = io->buf_end = io->buffer;
  io->pos = 0;
  io->eof_reached = 0;
  io->error = 0;
  const int result = ff_http_do_new_request2(ffio_geturlcontext(io), address, &part);
  av_dict_free(&part);
  if (result < 0) avio_closep(&io);
  else source->io = io;
  return network_result(result < 0 ? result : 0);
}

static AVIOContext *take_idle(const char *address) {
  for (int i = 0; i < FETCH_IDLE_CONNECTIONS; i++) {
    uint8_t *place = idle[i] ? place_of(idle[i]) : NULL;
    const int same = place && web_address_same_site((const char *)place, address);
    av_free(place);
    if (!same) continue;
    AVIOContext *io = idle[i];
    idle[i] = NULL;
    return io;
  }
  return NULL;
}

static void keep_idle(AVIOContext *io) {
  avio_closep(&idle[oldest_idle]);
  idle[oldest_idle] = io;
  oldest_idle = (oldest_idle + 1) % FETCH_IDLE_CONNECTIONS;
}

static int is_answer(int result) {
  return result == AVERROR(ETIMEDOUT) || result == AVERROR(EPROTONOSUPPORT) || guard_refused() ||
    site_refusal(result) != FETCH_REFUSAL_NONE;
}

static void close_source(struct source *source) {
  if (source->io && source->ended && limits.public_only) keep_idle(source->io);
  else avio_closep(&source->io);
  source->io = NULL;
  source->ended = 0;
  av_freep(&source->title);
  source->titles = 0;
}

static uint32_t kind_refusal(const struct source *source, const char *address) {
  uint8_t *type = NULL;
  av_opt_get(source->io, "mime_type", AV_OPT_SEARCH_CHILDREN, &type);
  uint8_t *place = place_of(source->io);
  const char *known = type ? (const char *)type : "";
  const uint32_t refusal = is_web_page(known) ? FETCH_REFUSAL_WEB_PAGE
    : is_dash(known, place ? (const char *)place : address) ? FETCH_REFUSAL_KIND
    : FETCH_REFUSAL_NONE;
  av_free(type);
  av_free(place);
  return refusal;
}

static int is_web_page(const char *type) {
  return av_stristart(type, "text/html", NULL) || av_stristart(type, "application/xhtml", NULL);
}

static int is_dash(const char *type, const char *address) {
  const size_t length = strcspn(address, "?#");
  const size_t ending = strlen(DASH_ENDING);
  return av_stristart(type, "application/dash+xml", NULL) ||
    (length > ending && !av_strncasecmp(address + length - ending, DASH_ENDING, ending));
}

static uint8_t *place_of(const AVIOContext *io) {
  uint8_t *place = NULL;
  av_opt_get((void *)io, "location", AV_OPT_SEARCH_CHILDREN, &place);
  return place;
}

static void note_title(struct source *source) {
  uint8_t *title = NULL;
  av_opt_get(source->io, "icy_metadata_packet", AV_OPT_SEARCH_CHILDREN, &title);
  const int changed = title && strcmp((const char *)title, source->title ? source->title : "");
  if (!changed) {
    av_free(title);
    return;
  }
  av_free(source->title);
  source->title = (char *)title;
  source->titles++;
}

static uint32_t refusal_of(int result) {
  if (result >= 0 || result == AVERROR_EOF) return FETCH_REFUSAL_NONE;
  if (random_source_failed()) return FETCH_REFUSAL_NO_RANDOM;
  const uint32_t refusal = site_refusal(result);
  if (refusal != FETCH_REFUSAL_NONE) return refusal;
  if (guard_refused() || result == AVERROR(EPROTONOSUPPORT)) return FETCH_REFUSAL_ADDRESS;
  return result == AVERROR(ETIMEDOUT) ? FETCH_REFUSAL_TIMEOUT : FETCH_REFUSAL_NO_RESPONSE;
}

static uint32_t site_refusal(int result) {
  static const struct {
    int result;
    uint32_t refusal;
  } known[] = {
    {AVERROR_HTTP_NOT_FOUND, FETCH_REFUSAL_NOT_FOUND},
    {AVERROR_HTTP_BAD_REQUEST, FETCH_REFUSAL_BY_SITE},
    {AVERROR_HTTP_UNAUTHORIZED, FETCH_REFUSAL_BY_SITE},
    {AVERROR_HTTP_FORBIDDEN, FETCH_REFUSAL_BY_SITE},
    {AVERROR_HTTP_TOO_MANY_REQUESTS, FETCH_REFUSAL_BY_SITE},
    {AVERROR_HTTP_OTHER_4XX, FETCH_REFUSAL_BY_SITE},
    {AVERROR(ESTALE), FETCH_REFUSAL_EXPIRED},
    {AVERROR_HTTP_SERVER_ERROR, FETCH_REFUSAL_SITE_ERROR},
    {AVERROR(ELOOP), FETCH_REFUSAL_REDIRECTS},
    {AVERROR(EKEYREJECTED), FETCH_REFUSAL_CERTIFICATE},
    {AVERROR(ENAMETOOLONG), FETCH_REFUSAL_LONG_ADDRESS},
  };
  for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) {
    if (known[i].result == result) return known[i].refusal;
  }
  return FETCH_REFUSAL_NONE;
}

static int read_source(struct source *source, int64_t offset, uint8_t *out, int size) {
  if (offset != source->position) {
    const int64_t moved = avio_seek(source->io, offset, SEEK_SET);
    if (moved < 0) return network_result((int)moved);
    source->position = offset;
  }
  const int got = avio_read_partial(source->io, out, size);
  if (got > 0) source->position += got;
  source->ended = !got || got == AVERROR_EOF;
  return got ? network_result(got) : AVERROR_EOF;
}

static void wait_at_most(int ms) {
  give_up_at = limits.public_only ? av_gettime_relative() + ms * 1000LL : 0;
}

static int must_stop(void *unused) {
  (void)unused;
  return (give_up_at && av_gettime_relative() >= give_up_at) || reader_left();
}

static int reader_left(void) {
  struct pollfd seen = {reader_channel, 0, 0};
  return poll(&seen, 1, 0) > 0 && seen.revents & (POLLHUP | POLLERR);
}

static int network_result(int result) {
  return result == AVERROR_EXIT ? AVERROR(ETIMEDOUT) : result;
}

static int send_opened(int channel, const struct source *source, int result) {
  return send_reply(channel, (struct fetch_reply){.result = result,
    .refusal = refusal_of(result), .length = result < 0 ? -1 : avio_size(source->io)});
}

static int send_reply(int channel, struct fetch_reply reply) {
  return channel_write(channel, &reply, sizeof reply);
}
