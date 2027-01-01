#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static int close_with_a_look(int fd);
#define close close_with_a_look
#include "../live_relay.c"
#undef close

#define CHANNEL "0123456789abcdef0123456789abcdef"

static int stream_socket = -1;
static int hold_socket = -1;
static int stream_closed;
static int hold_closed;
static int closed_with_place_given_away;
static int closed_in_the_list;
static int failures;

static void test_closes_before_the_place_is_free(const struct live_relay_guest *guest);
static int two_tuners(unsigned peer);
static int socket_with(const char *text);
static void expect(int passed, const char *what);

int main(void) {
  const struct relay_routes local = {0};
  const struct live_relay_guest guest = {two_tuners, 1, 2, &local};
  test_closes_before_the_place_is_free(&guest);
  test_closes_before_the_place_is_free(NULL);
  if (failures) return 1;
  printf("live_relay_test: all passed\n");
  return 0;
}

static void test_closes_before_the_place_is_free(const struct live_relay_guest *guest) {
  int client[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, client)) exit(1);
  stream_closed = hold_closed = closed_with_place_given_away = closed_in_the_list = 0;
  const int status = live_relay_serve(client[0], CHANNEL, "Seven", guest);
  expect(status == 200, "the stream plays");
  expect(stream_closed == 1 && hold_closed == 1, "the stream and its hold close once");
  expect(!closed_with_place_given_away, "the place stays taken until both are closed");
  expect(!closed_in_the_list, "a closed socket is no longer in the list");
  expect(!streams[0].active, "the place is free at the end");
  close(client[0]);
  close(client[1]);
}

static int close_with_a_look(int fd) {
  stream_closed += fd == stream_socket;
  hold_closed += fd == hold_socket;
  closed_with_place_given_away += !streams[0].active;
  closed_in_the_list += streams[0].upstream == fd || streams[0].hold == fd;
  return close(fd);
}

int upstream_open_stream(const struct upstream *target, const char *path, int timeout_seconds) {
  (void)target;
  (void)timeout_seconds;
  if (strstr(path, "/outside-stream")) return hold_socket = socket_with("HTTP/1.0 200 OK\r\n\r\n");
  return stream_socket = socket_with("HTTP/1.0 200 OK\r\n\r\npicture");
}

int upstream_get(const struct upstream *target, const char *path,
  struct upstream_response *response) {
  (void)target;
  (void)path;
  *response = (struct upstream_response){200,
    strdup("{\"entries\":[{\"val\":\"" OUTSIDE_PROFILE "\"}]}"), 0};
  return 0;
}

int upstream_post_form(const struct upstream *target, const char *path, const char *form,
  struct upstream_response *response) {
  (void)target;
  (void)path;
  (void)form;
  (void)response;
  return -1;
}

void upstream_response_free(struct upstream_response *response) {
  free(response->body);
}

void http_reply_error(int client, int status, const char *message) {
  (void)client;
  (void)status;
  (void)message;
}

void http_percent_encode(const char *text, char *out, size_t size) {
  snprintf(out, size, "%s", text);
}

void connection_leave_page_pool(void) {
}

void lock_watch_start(struct lock_watch *watch, const struct upstream *target, const char *kind,
  const char *uuid) {
  (void)watch;
  (void)target;
  (void)kind;
  (void)uuid;
}

int lock_watch_locked(struct lock_watch *watch) {
  (void)watch;
  return 0;
}

static int two_tuners(unsigned peer) {
  (void)peer;
  return 2;
}

static int socket_with(const char *text) {
  int ends[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, ends)) exit(1);
  if (write(ends[1], text, strlen(text)) < 0) exit(1);
  if (!strstr(text, "picture")) return ends[0];
  close(ends[1]);
  return ends[0];
}

static void expect(int passed, const char *what) {
  if (passed) return;
  printf("FAIL live_relay_test: %s\n", what);
  failures++;
}
