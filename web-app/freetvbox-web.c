#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include "../freetvboxd/game_files.h"
#include "audio_scan.h"
#include "picture_maker.h"
#include <sys/time.h>
#include <unistd.h>
#include "api.h"
#include "games_api.h"
#include "http.h"
#include "pairing.h"
#include "satip_setup.h"

#define WEB_APP_VERSION "0.4.0"
#define DEFAULT_BOX_DIR "/tmp/sda1/freetvbox"
#define DEFAULT_PORT 80
#define DEFAULT_DATA_DIR "/tmp/sda1/freetvbox/web"
#define DEFAULT_DISK "/tmp/sda1"
#define DEFAULT_RECORDINGS_ROOT "/tmp/sda1/freetvbox/alpine"
#define DEFAULT_TVHEADEND_RESTART "killall -TERM tvheadend"
#define DEFAULT_SETUP_MARKERS "/tmp/sda1/freetvbox"
#define DEFAULT_LENGTHS_FILE "/tmp/sda1/freetvbox/recorded-lengths.txt"
#define TVHEADEND_PORT 9981
#define FREETVBOXD_PORT 9990
#define CONNECTION_LIMIT 16
#define CLIENT_TIMEOUT_SECONDS 10
#define ACCEPT_PAUSE_MS 100
#define TVHEADEND_TIMEOUT_SECONDS 10
#define FREETVBOXD_TIMEOUT_SECONDS 5
#define SCREEN_TIMEOUT_SECONDS 15
#define CONTROL_TIMEOUT_SECONDS 15

struct options {
  int port;
  const char *data_dir;
  int new_token;
  const char *token_label;
  const char *tvheadend_restart;
  const char *setup_markers;
  int forget_all;
  int list_tokens;
  struct api_config api;
};

static pthread_mutex_t connections_lock = PTHREAD_MUTEX_INITIALIZER;
static int connections;
static __thread int counted_as_page;

static int parse_options(int argc, char **argv, struct options *options);
static int run_command(const struct options *options);
static int serve(int port);
static int accept_error_passes(int error);
static int open_listener(int port);
static void start_connection(int client);
static void *connection_worker(void *argument);
static void finish_connection(int client, int counted);
static void print_usage(void);

int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  if ((argc == 3 || argc == 4) && !strcmp(argv[1], AUDIO_SCAN_FLAG)) {
    return audio_scan_main(argv[2], argv[3]);
  }
  if (argc == 6 && !strcmp(argv[1], PICTURE_MAKER_FLAG)) {
    return picture_maker_main(argv[2], argv[3], atoi(argv[4]), atoi(argv[5]));
  }
  signal(SIGPIPE, SIG_IGN);
  struct options options;
  if (parse_options(argc, argv, &options)) {
    print_usage();
    return 2;
  }
  if (pairing_init(options.data_dir)) {
    fprintf(stderr, "Cannot use data folder %s\n", options.data_dir);
    return 3;
  }
  if (options.new_token || options.forget_all || options.list_tokens) {
    return run_command(&options);
  }
  snprintf(options.api.data_dir, sizeof options.api.data_dir, "%s", options.data_dir);
  games_api_remove_stopped_uploads(options.api.games_dir);
  api_configure(&options.api);
  satip_setup_start(&options.api.tvheadend, options.tvheadend_restart, options.setup_markers);
  return serve(options.port);
}

static int parse_options(int argc, char **argv, struct options *options) {
  memset(options, 0, sizeof *options);
  options->port = DEFAULT_PORT;
  options->data_dir = DEFAULT_DATA_DIR;
  options->tvheadend_restart = DEFAULT_TVHEADEND_RESTART;
  options->setup_markers = DEFAULT_SETUP_MARKERS;
  options->api.tvheadend = (struct upstream){TVHEADEND_PORT, TVHEADEND_TIMEOUT_SECONDS};
  options->api.freetvboxd = (struct upstream){FREETVBOXD_PORT, FREETVBOXD_TIMEOUT_SECONDS};
  options->api.freetvboxd_screen = (struct upstream){FREETVBOXD_PORT, SCREEN_TIMEOUT_SECONDS};
  options->api.freetvboxd_control = (struct upstream){FREETVBOXD_PORT, CONTROL_TIMEOUT_SECONDS};
  snprintf(options->api.disk_path, sizeof options->api.disk_path, "%s", DEFAULT_DISK);
  snprintf(options->api.recordings_root, sizeof options->api.recordings_root, "%s",
    DEFAULT_RECORDINGS_ROOT);
  snprintf(options->api.lengths_file, sizeof options->api.lengths_file, "%s",
    DEFAULT_LENGTHS_FILE);
  snprintf(options->api.games_dir, sizeof options->api.games_dir, "%s", GAME_FILES_DIRECTORY);
  snprintf(options->api.box_dir, sizeof options->api.box_dir, "%s", DEFAULT_BOX_DIR);
  for (int i = 1; i < argc; i++) {
    const char *flag = argv[i];
    const char *value = i + 1 < argc ? argv[i + 1] : NULL;
    if (!strcmp(flag, "--new-token")) {
      options->new_token = 1;
      if (value && value[0] != '-') options->token_label = argv[++i];
      continue;
    }
    if (!strcmp(flag, "--forget-all")) {
      options->forget_all = 1;
      continue;
    }
    if (!strcmp(flag, "--list-tokens")) {
      options->list_tokens = 1;
      continue;
    }
    if (!value) return 1;
    i++;
    if (!strcmp(flag, "--port")) options->port = atoi(value);
    else if (!strcmp(flag, "--data")) options->data_dir = value;
    else if (!strcmp(flag, "--box-dir")) {
      snprintf(options->api.box_dir, sizeof options->api.box_dir, "%s", value);
    }
    else if (!strcmp(flag, "--games")) {
      snprintf(options->api.games_dir, sizeof options->api.games_dir, "%s", value);
    }
    else if (!strcmp(flag, "--disk")) {
      snprintf(options->api.disk_path, sizeof options->api.disk_path, "%s", value);
    }
    else if (!strcmp(flag, "--recordings-root")) {
      snprintf(options->api.recordings_root, sizeof options->api.recordings_root, "%s", value);
    }
    else if (!strcmp(flag, "--lengths-file")) {
      snprintf(options->api.lengths_file, sizeof options->api.lengths_file, "%s", value);
    }
    else if (!strcmp(flag, "--tvheadend-port")) options->api.tvheadend.port = atoi(value);
    else if (!strcmp(flag, "--tvheadend-restart")) options->tvheadend_restart = value;
    else if (!strcmp(flag, "--setup-markers")) options->setup_markers = value;
    else if (!strcmp(flag, "--freetvboxd-port")) {
      options->api.freetvboxd.port = atoi(value);
      options->api.freetvboxd_screen.port = atoi(value);
      options->api.freetvboxd_control.port = atoi(value);
    }
    else return 1;
  }
  return options->port <= 0 || options->port > 65535;
}

static int run_command(const struct options *options) {
  if (options->list_tokens) {
    pairing_list();
    return 0;
  }
  if (options->forget_all) {
    if (pairing_forget_all()) return 4;
    printf("Forgot every paired device and token\n");
    return 0;
  }
  char token[PAIRING_TOKEN_HEX + 1];
  if (pairing_new_token(options->token_label ? options->token_label : "script", token)) return 4;
  printf("%s\n", token);
  return 0;
}

static int serve(int port) {
  const int listener = open_listener(port);
  if (listener < 0) {
    printf("WEB FAILED listen port %d errno=%d\n", port, errno);
    return 10;
  }
  printf("WEB READY version=%s HTTP=0.0.0.0:%d\n", WEB_APP_VERSION, port);
  for (;;) {
    const int client = accept(listener, NULL, NULL);
    if (client < 0) {
      if (accept_error_passes(errno)) continue;
      return 11;
    }
    start_connection(client);
  }
}

static int accept_error_passes(int error) {
  if (error == EINTR || error == ECONNABORTED || error == EPROTO) return 1;
  if (error != EMFILE && error != ENFILE && error != ENOBUFS && error != ENOMEM) return 0;
  usleep(ACCEPT_PAUSE_MS * 1000);
  return 1;
}

static int open_listener(int port) {
  const int listener = socket(AF_INET, SOCK_STREAM, 0);
  if (listener < 0) return -1;
  const int yes = 1;
  setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
  struct sockaddr_in address;
  memset(&address, 0, sizeof address);
  address.sin_family = AF_INET;
  address.sin_port = htons((unsigned short)port);
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(listener, (struct sockaddr *)&address, sizeof address) || listen(listener, 16)) {
    close(listener);
    return -1;
  }
  return listener;
}

static void start_connection(int client) {
  struct timeval timeout = {CLIENT_TIMEOUT_SECONDS, 0};
  setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
  setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
  pthread_mutex_lock(&connections_lock);
  const int full = connections >= CONNECTION_LIMIT;
  if (!full) connections++;
  pthread_mutex_unlock(&connections_lock);
  if (full) {
    printf("WEB BUSY connections=%d\n", connections);
    http_reply_error(client, 503, "Busy. Try again");
    close(client);
    return;
  }
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
  pthread_attr_setstacksize(&attributes, 256 * 1024);
  pthread_t thread;
  const int failed = pthread_create(&thread, &attributes, connection_worker,
    (void *)(intptr_t)client);
  pthread_attr_destroy(&attributes);
  if (failed) finish_connection(client, 1);
}

static void *connection_worker(void *argument) {
  const int client = (int)(intptr_t)argument;
  counted_as_page = 1;
  api_handle(client);
  finish_connection(client, counted_as_page);
  return NULL;
}

void connection_leave_page_pool(void) {
  if (!counted_as_page) return;
  counted_as_page = 0;
  pthread_mutex_lock(&connections_lock);
  connections--;
  pthread_mutex_unlock(&connections_lock);
}

static void finish_connection(int client, int counted) {
  close(client);
  if (!counted) return;
  pthread_mutex_lock(&connections_lock);
  connections--;
  pthread_mutex_unlock(&connections_lock);
}

static void print_usage(void) {
  fprintf(stderr,
    "freetvbox-web %s\n"
    "  freetvbox-web [--port 80] [--data DIR] [--disk PATH] [--tvheadend-port 9981]"
    " [--freetvboxd-port 9990]\n"
    "    [--recordings-root /tmp/sda1/freetvbox/alpine]"
    " [--lengths-file /tmp/sda1/freetvbox/recorded-lengths.txt]"
    " [--box-dir /tmp/sda1/freetvbox]\n"
    "    [--tvheadend-restart \"killall -TERM tvheadend\"] [--setup-markers DIR]\n"
    "  freetvbox-web --new-token [label]   print a new API token\n"
    "  freetvbox-web --list-tokens         list paired devices and tokens\n"
    "  freetvbox-web --forget-all          forget every paired device and token\n",
    WEB_APP_VERSION);
}
