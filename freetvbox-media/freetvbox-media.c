#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "channel_io.h"
#include "confine.h"
#include "exfat_mount.h"
#include "fetch_client.h"
#include "home_servers.h"
#include "media_input.h"
#include "media_lines.h"
#include "media_probe.h"
#include "remux.h"
#include "still_picture.h"
#include "text_lines.h"

#define READER_MEMORY_MB 192
#define PROBE_SECONDS 20
#define SEARCH_SECONDS 60
#define PICTURE_WIDTH 1280
#define PICTURE_HEIGHT 720
#define EXFAT_ARGUMENTS 5
#define LINES_FILE 3
#define CAPTION_ADDRESS_LIMIT 1024
#define TEXT_BYTES_LIMIT (4 * 1024 * 1024)
#define EXIT_USAGE 2
#define EXIT_UNREADABLE 3
#define EXIT_STOPPED 4
#define EXIT_NOT_CONFINED 5
#define USAGE "Use: freetvbox-media probe|play|lines --root DIR " \
  "[--from-ms N [--after-ms N] [--at-byte N]] [--audio N] [--subtitle N] [--address URL --network-root DIR " \
  "[--only-host IP] [--public-only 1] [--sound-only 1] [--refused-host IP] " \
  "[--public-wait-ms N] [--playing-wait-ms N]]\n" \
  "     freetvbox-media picture --root DIR [--width N --height N] [--address URL ...]\n" \
  "     freetvbox-media text|subtitles --root DIR --limit BYTES --address URL " \
  "--network-root DIR ...\n" \
  "     freetvbox-media servers|browse|item --root DIR --network-root DIR " \
  "[--address CONTROL_URL --object ID]\n" \
  "     freetvbox-media exfat DIR DEVICE FOLDER\n" \
  "The media file is file 0, the answer or the stream is file 1, and play writes lines to file 3\n"

struct request {
  const char *mode;
  const char *root;
  const char *address;
  const char *object;
  int width;
  int height;
  int limit;
  int needs_network;
  struct fetcher_settings fetcher;
  struct remux_choice choice;
};

static int read_request(int count, char **words, struct request *request);
static int confine(const struct request *request);
static int run(const struct request *request, AVFormatContext *input);
static int is(const struct request *request, const char *mode);
static int sends_text(const struct request *request);
static int show_picture(const struct request *request, int channel);
static int ask_home(const struct request *request, int channel);
static int send_text(const struct request *request, int channel);
static int refuse(const struct request *request);
static void answer_too_late(int signal);
static void stop_too_late(int signal);
static int plays_stream(const struct request *request);
static const char *site_refusal(void);

int main(int count, char **words) {
  if (count == EXFAT_ARGUMENTS && !strcmp(words[1], "exfat")) {
    confine_close_from(LINES_FILE);
    return exfat_mount_serve(words[2], words[3], words[4]) ? EXIT_STOPPED : 0;
  }
  struct request request;
  if (read_request(count, words, &request)) {
    fputs(USAGE, stderr);
    return EXIT_USAGE;
  }
  clearenv();
  signal(SIGPIPE, SIG_IGN);
  signal(SIGXFSZ, SIG_IGN);
  av_log_set_level(AV_LOG_FATAL);
  confine_close_from(LINES_FILE + 1);
  int channel = -1;
  if (request.needs_network && fetcher_start(&request.fetcher, &channel) < 0) {
    return EXIT_NOT_CONFINED;
  }
  if (confine(&request)) {
    fputs("MEDIA NOT CONFINED\n", stderr);
    return EXIT_NOT_CONFINED;
  }
  alarm(is(&request, "servers") || is(&request, "browse") ? SEARCH_SECONDS : PROBE_SECONDS);
  if (sends_text(&request)) return send_text(&request, channel);
  if (is(&request, "picture")) return show_picture(&request, channel);
  if (is(&request, "servers") || request.object) return ask_home(&request, channel);
  if (is(&request, "probe") && request.address) signal(SIGALRM, answer_too_late);
  if (plays_stream(&request)) signal(SIGALRM, stop_too_late);
  AVFormatContext *input = NULL;
  const int result = request.address
    ? media_input_open_address(channel, request.address, &input)
    : media_input_open_file(0, &input);
  if (result < 0) {
    fprintf(stderr, "MEDIA UNREADABLE CODE=%d REASON=%s\n", result, av_err2str(result));
    return refuse(&request);
  }
  const int code = run(&request, input);
  media_input_close(&input);
  return code;
}

static int read_request(int count, char **words, struct request *request) {
  *request = (struct request){.width = PICTURE_WIDTH, .height = PICTURE_HEIGHT,
    .choice = {.audio = REMUX_CHOOSE_AUDIO, .subtitle = REMUX_NO_SUBTITLES},
    .fetcher = {.public_wait_ms = FETCH_PUBLIC_WAIT_MS,
      .playing_wait_ms = FETCH_PLAYING_WAIT_MS}};
  if (count < 2) return -1;
  request->mode = words[1];
  for (int i = 2; i + 1 < count; i += 2) {
    const char *name = words[i];
    const char *value = words[i + 1];
    if (!strcmp(name, "--root")) request->root = value;
    else if (!strcmp(name, "--from-ms")) request->choice.from_ms = atoll(value);
    else if (!strcmp(name, "--after-ms")) request->choice.after_ms = atoll(value);
    else if (!strcmp(name, "--at-byte")) request->choice.at_byte = atoll(value);
    else if (!strcmp(name, "--audio")) request->choice.audio = atoi(value);
    else if (!strcmp(name, "--subtitle")) request->choice.subtitle = atoi(value);
    else if (!strcmp(name, "--address")) request->address = value;
    else if (!strcmp(name, "--object")) request->object = value;
    else if (!strcmp(name, "--width")) request->width = atoi(value);
    else if (!strcmp(name, "--height")) request->height = atoi(value);
    else if (!strcmp(name, "--network-root")) request->fetcher.root = value;
    else if (!strcmp(name, "--only-host")) request->fetcher.limits.only_host = value;
    else if (!strcmp(name, "--refused-host")) request->fetcher.limits.refused_host = value;
    else if (!strcmp(name, "--public-wait-ms")) request->fetcher.public_wait_ms = atoi(value);
    else if (!strcmp(name, "--playing-wait-ms")) request->fetcher.playing_wait_ms = atoi(value);
    else if (!strcmp(name, "--sound-only")) request->choice.sound_only = !strcmp(value, "1");
    else if (!strcmp(name, "--public-only") && !strcmp(value, "1")) {
      request->fetcher.limits.public_only = 1;
    } else if (!strcmp(name, "--limit")) request->limit = atoi(value);
    else return -1;
  }
  static const char *const modes[] = {"probe", "play", "lines", "picture", "servers", "browse",
    "item", "text", "subtitles"};
  int known = 0;
  for (size_t i = 0; i < sizeof modes / sizeof modes[0]; i++) known += is(request, modes[i]);
  const int browses = is(request, "browse") || is(request, "item");
  const int asks_home = browses || is(request, "servers");
  const int bounded = !sends_text(request) ||
    (request->address && request->limit > 0 && request->limit <= TEXT_BYTES_LIMIT);
  request->needs_network = request->address || is(request, "servers");
  const int sizes = request->width > 0 && request->width <= STILL_SIDE_LIMIT &&
    request->height > 0 && request->height <= STILL_SIDE_LIMIT;
  const int whole = browses == (request->object != NULL) && (!browses || request->address);
  const int mixed = asks_home && request->fetcher.limits.public_only;
  return known && whole && sizes && bounded && !mixed &&
    count % 2 == 0 && request->root &&
    (!request->needs_network || request->fetcher.root) ? 0 : -1;
}

static int is(const struct request *request, const char *mode) {
  return !strcmp(request->mode, mode);
}

static int sends_text(const struct request *request) {
  return is(request, "text") || is(request, "subtitles");
}

static int show_picture(const struct request *request, int channel) {
  AVIOContext *input = request->address
    ? media_input_io_address(channel, request->address)
    : media_input_io_file(0);
  if (!input) return EXIT_UNREADABLE;
  const int failed = still_picture_write(input, request->width, request->height, 1);
  media_input_io_close(input);
  return failed ? EXIT_UNREADABLE : 0;
}

static int ask_home(const struct request *request, int channel) {
  const int failed = is(request, "servers") ? home_servers_write(channel, stdout)
    : home_server_browse(channel, request->address, request->object, is(request, "item"), stdout);
  return failed ? EXIT_UNREADABLE : 0;
}

static int send_text(const struct request *request, int channel) {
  const int subtitles = is(request, "subtitles");
  const struct fetch_request open = {.action = subtitles ? FETCH_OPEN_SAME_HOST : FETCH_OPEN,
    .size = (uint32_t)strlen(request->address)};
  size_t size = 0;
  int cut = 0;
  char *text = fetch_whole(channel, &open, request->address, (size_t)request->limit, &size, &cut);
  const int good = text && !cut && size && size <= (size_t)request->limit &&
    (subtitles || !memchr(text, 0, size)) && !text_is_web_page(text);
  const int failed = !good || channel_write(1, text, size);
  free(text);
  return failed ? EXIT_UNREADABLE : 0;
}

static int refuse(const struct request *request) {
  alarm(0);
  if (request->address && is(request, "probe")) {
    media_probe_write_refusal(fetch_refusal_word(), stdout);
    fflush(stdout);
  }
  if (request->address && is(request, "play")) {
    media_lines_refusal(LINES_FILE, fetch_refusal_word());
  }
  return EXIT_UNREADABLE;
}

static void answer_too_late(int signal) {
  (void)signal;
  static const char answer[] =
    "{\"kind\":\"none\",\"plays\":false,\"refusal\":\"timeout\",\"length_ms\":0}\n";
  const ssize_t written = write(1, answer, sizeof answer - 1);
  _exit(written < 0 ? EXIT_STOPPED : EXIT_UNREADABLE);
}

static void stop_too_late(int signal) {
  (void)signal;
  media_lines_refusal(LINES_FILE, "timeout");
  _exit(EXIT_STOPPED);
}

static int plays_stream(const struct request *request) {
  return is(request, "play") && request->fetcher.limits.public_only;
}

static const char *site_refusal(void) {
  return fetch_was_refused() ? fetch_refusal_word() : NULL;
}

static int confine(const struct request *request) {
  const struct confine_limits limits = {READER_MEMORY_MB, 0};
  return confine_to(request->root, CONFINE_READER_ID) || confine_lock(&limits);
}

static int run(const struct request *request, AVFormatContext *input) {
  if (is(request, "probe")) {
    alarm(0);
    char station[TEXT_TITLE_LIMIT];
    media_input_station(station, sizeof station);
    char captions[CAPTION_ADDRESS_LIMIT];
    media_input_captions(request->fetcher.limits.only_host, captions, sizeof captions);
    const struct media_probe_source source = {station, captions, site_refusal()};
    media_probe_write(input, &source, stdout);
    return fflush(stdout) ? EXIT_STOPPED : 0;
  }
  if (is(request, "lines")) return media_lines_write_all(input, 1) ? EXIT_STOPPED : 0;
  const char *refusal = plays_stream(request) ? media_probe_refusal(input, site_refusal()) : NULL;
  if (refusal) {
    media_lines_refusal(LINES_FILE, refusal);
    return EXIT_UNREADABLE;
  }
  struct remux_choice choice = request->choice;
  choice.live = request->fetcher.limits.public_only && input->duration == AV_NOPTS_VALUE;
  choice.names_kind = request->fetcher.limits.public_only;
  return remux_run(input, &choice, 1, LINES_FILE) ? EXIT_STOPPED : 0;
}
