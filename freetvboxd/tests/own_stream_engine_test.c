#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "media_helper.h"
#include "own_stream_check.h"
#include "own_stream_engine.h"
#include "own_stream_player.h"
#include "own_stream_reasons.h"
#include "own_stream_session.h"

#define DATA "/tmp/stream-data"
#define STEP_US 50000
#define WAIT_STEPS 1200
#define PLAYER_PACE_US 60000
#define PLAYER_READS_FIRST 100000
#define PAUSED_STATION "/blocks?pause=12&count=2&first=150000"
#define PAUSE_STEPS 280
#define STOP_LIMIT_MS 1000

struct refused_place {
  const char *refusal;
  const char *path;
};

struct first_read {
  int pair[2];
  unsigned run;
};

const char media_helper_sha256[] = "";

static int failures;
static const char *far;
static const char *near;
static volatile unsigned long received;
static int starts;
static int stops;
static int list_changes;
static unsigned long received_before_change;

static void test_checks(void);
static void test_station_plays_and_comes_back(void);
static void test_station_with_pauses(void);
static void test_silent_station(void);
static void test_reasons(void);
static const char *place_of(const char *refusal);
static void test_reason_of(const char *refusal, const char *path);
static void test_stream_that_stops(void);
static void test_video_on_a_radio_stream(void);
static void test_home_address(void);
static void name_home(char *out, size_t size);
static unsigned long settled_bytes(void);
static void test_picture(void);
static struct own_stream_facts facts_at(const char *host, const char *path, char **playlist);
static void add(const char *path, char *id);
static int follow_until(int (*done)(const struct ui_stream_now *now), struct ui_stream_now *now);
static int plays(const struct ui_stream_now *now);
static int is_silent(const struct ui_stream_now *now);
static int came_back(const struct ui_stream_now *now);
static int start(const char *url);
static void stop(void);
static void *open_like_the_player(void *argument);
static long read_start(int connection, long wanted);
static void *serve_first(void *argument);
static void *serve(void *argument);
static void *receive(void *argument);
static int64_t now_ms(void);
static int64_t seconds(void);
static void list_changed(void);
static void expect(int condition, const char *what);

static const struct own_stream_player hands = {start, stop, now_ms, seconds, list_changed};

int main(int count, char **words) {
  if (count != 3) return 2;
  far = words[1];
  near = words[2];
  mkdir(DATA, 0755);
  if (system("cp /tmp/media-program " DATA "/freetvbox-media")) return 1;
  media_helper_prepare(DATA, "/nowhere");
  own_streams_load(DATA "/streams.json");
  expect(own_stream_engine_ready(), "the media program is found");
  test_checks();
  test_station_plays_and_comes_back();
  test_station_with_pauses();
  test_silent_station();
  test_reasons();
  test_stream_that_stops();
  test_video_on_a_radio_stream();
  test_home_address();
  test_picture();
  if (failures) return 1;
  printf("own_stream_engine_test: ok\n");
  return 0;
}

static void test_checks(void) {
  char *playlist = NULL;
  struct own_stream_facts facts = facts_at(far, "/radio", &playlist);
  expect(facts.plays && facts.kind == OWN_STREAM_RADIO && !strcmp(facts.station, "Caf\xc3\xa9 FM"),
    "a station with its name");
  facts = facts_at(far, "/live.m3u8", &playlist);
  expect(facts.plays && facts.kind == OWN_STREAM_TV && !playlist, "an HLS channel");
  facts = facts_at(far, "/page", &playlist);
  expect(!facts.plays && !strcmp(facts.refusal, "web_page"), "a web page");
  facts = facts_at(far, "/nothing", &playlist);
  expect(!facts.plays && !strcmp(facts.refusal, "not_found"), "a missing address");
  char redirected[256];
  snprintf(redirected, sizeof redirected, "/to?%s/direct/master/index.m3u8", far);
  facts = facts_at(far, redirected, &playlist);
  expect(facts.plays && facts.kind == OWN_STREAM_TV && !playlist, "a redirected HLS channel");
  facts = facts_at(far, "/locked/given/index.m3u8", &playlist);
  expect(facts.plays && facts.kind == OWN_STREAM_TV, "a channel with an open key");
  facts = facts_at(far, "/list.m3u", &playlist);
  expect(playlist && strstr(playlist, "http://a.example/x"), "a playlist");
  free(playlist);
  char redirect[256];
  snprintf(redirect, sizeof redirect, "/to?%s/file/song.mp3", near);
  facts = facts_at(far, redirect, &playlist);
  expect(!facts.plays && !strcmp(facts.refusal, "address_refused"),
    "a redirect to a device at home is refused");
}

static void test_station_plays_and_comes_back(void) {
  char id[UI_CHANNEL_UUID_SIZE];
  struct ui_stream_now now;
  add("/radio", id);
  expect(!own_stream_player_begin(&hands, id), "the station opens");
  expect(follow_until(plays, &now), "and plays");
  struct own_stream stream;
  own_streams_find(id, &stream);
  expect(stream.health == OWN_STREAM_PLAYS, "the list says that it plays");
  expect(follow_until(came_back, &now), "it connects again after the connection ends");
  expect(received > 10000, "sound arrives as MPEG-TS");
  const int before = stops;
  own_stream_player_end();
  expect(stops == before + 1 || !starts, "Stop ends it");
}

static void test_station_with_pauses(void) {
  char id[UI_CHANNEL_UUID_SIZE];
  struct ui_stream_now now;
  add(PAUSED_STATION, id);
  const int before = starts;
  own_stream_player_begin(&hands, id);
  expect(follow_until(plays, &now), "a station that sends blocks plays");
  int kept = 1;
  for (int i = 0; i < PAUSE_STEPS; i++) {
    own_stream_player_follow(&now);
    kept = kept && now.state == UI_STREAM_PLAYING;
    usleep(STEP_US);
  }
  expect(kept && starts == before + 1, "a pause of 12 s does not open it again");
  const int64_t asked = now_ms();
  own_stream_player_end();
  expect(now_ms() - asked < STOP_LIMIT_MS, "Stop does not wait for the network");
}

static void test_silent_station(void) {
  char id[UI_CHANNEL_UUID_SIZE];
  struct ui_stream_now now;
  add("/nothing", id);
  own_stream_player_begin(&hands, id);
  expect(follow_until(is_silent, &now), "a station that is off air says so");
  struct own_stream stream;
  own_streams_find(id, &stream);
  expect(stream.health == OWN_STREAM_SILENT && stream.silent_since > 0, "and the list keeps it");
  own_stream_player_end();
}

static void test_reasons(void) {
  static const char *const tested_elsewhere[] = {"certificate", "no_random", "stopped"};
  for (size_t i = 0; i < OWN_STREAM_REASON_COUNT; i++) {
    const char *refusal = own_stream_reasons[i].refusal;
    const char *path = place_of(refusal);
    int elsewhere = 0;
    for (size_t j = 0; j < sizeof tested_elsewhere / sizeof tested_elsewhere[0]; j++) {
      elsewhere |= !strcmp(tested_elsewhere[j], refusal);
    }
    expect((path == NULL) == elsewhere, refusal);
    if (path) test_reason_of(refusal, path);
  }
}

static const char *place_of(const char *refusal) {
  static char home[256];
  snprintf(home, sizeof home, "/to?%s/file/song.mp3", near);
  const struct refused_place places[] = {
    {"no_response", ":9/"}, {"timeout", "/silent"}, {"site_error", "/broken"},
    {"not_found", "/status/404"}, {"refused_by_site", "/status/451"},
    {"address_expired", "/status/403?expires=1700000000"}, {"too_many_redirects", "/loop-a"},
    {"address_too_long", "/watch/long"}, {"kind_not_supported", "/film.mpd"},
    {"stream_key", "/locked/missing/index.m3u8"},
    {"copy_protected", "/direct/drm/index.m3u8"}, {"web_page", "/page"},
    {"address_refused", home}, {"unreadable", "/file/noise.mkv"},
    {"nothing_to_play", "/file/plain.srt"}, {"video_size", "/file/large.mp4"},
    {"video_codec", "/file/vp9.webm"}, {"video_colour", "/file/colour.mp4"},
    {"audio_codec", "/file/adpcm.wav"},
  };
  for (size_t i = 0; i < sizeof places / sizeof places[0]; i++) {
    if (!strcmp(places[i].refusal, refusal)) return places[i].path;
  }
  return NULL;
}

static void test_reason_of(const char *refusal, const char *path) {
  const char *server = far;
  char closed[128];
  snprintf(closed, sizeof closed, "%.*s", (int)(strrchr(far, ':') - far), far);
  if (path[0] == ':') far = closed;
  char *playlist = NULL;
  const struct own_stream_facts facts = facts_at(far, path, &playlist);
  free(playlist);
  char id[UI_CHANNEL_UUID_SIZE];
  struct ui_stream_now now;
  struct own_stream stream;
  add(path, id);
  own_stream_player_begin(&hands, id);
  const int silent = follow_until(is_silent, &now);
  own_streams_find(id, &stream);
  own_stream_player_end();
  far = server;
  printf("%s: checked %s, played %s, on TV [%s]\n", refusal, facts.refusal, stream.refusal,
    now.reason);
  expect(!facts.plays && !strcmp(facts.refusal, refusal), "the check gives the reason");
  expect(silent && !strcmp(stream.refusal, refusal), "and so does the player");
  expect(!strcmp(now.reason, own_stream_reason_of(refusal)->text), "and the TV shows its words");
}

static void test_stream_that_stops(void) {
  char id[UI_CHANNEL_UUID_SIZE];
  struct ui_stream_now now;
  add("/blocks?pause=0&count=1", id);
  own_stream_player_begin(&hands, id);
  expect(follow_until(is_silent, &now) &&
    !strcmp(now.reason, own_stream_reason_of("stopped")->text), "a stream that ends again and again");
  own_stream_player_end();
}

static void test_video_on_a_radio_stream(void) {
  char id[UI_CHANNEL_UUID_SIZE];
  struct ui_stream_now now;
  add("/whole.m3u8", id);
  const unsigned long before = settled_bytes();
  own_stream_player_begin(&hands, id);
  expect(follow_until(plays, &now), "a channel that was added as a station plays");
  struct own_stream stream;
  own_streams_find(id, &stream);
  expect(!stream.radio && list_changes == 1, "and becomes a TV stream first");
  expect(received_before_change == before, "no byte reaches the player before that");
  own_stream_player_end();
}

static void test_home_address(void) {
  char *playlist = NULL;
  own_stream_engine_use_home(name_home);
  const struct own_stream_facts facts = facts_at(far, "/radio", &playlist);
  expect(!facts.plays && !strcmp(facts.refusal, "address_refused"),
    "the public address of the home is refused");
  own_stream_engine_use_home(NULL);
}

static unsigned long settled_bytes(void) {
  unsigned long seen = received + 1;
  while (seen != received) {
    seen = received;
    usleep(PLAYER_PACE_US * 10);
  }
  return seen;
}

static void name_home(char *out, size_t size) {
  const char *host = far + strlen("http://");
  snprintf(out, size, "%.*s", (int)strcspn(host, ":"), host);
}

static void test_picture(void) {
  struct picture picture;
  const int logo = open("/v/web-app/web/icon-192.png", O_RDONLY | O_CLOEXEC);
  expect(logo >= 0 && !own_stream_engine_picture(logo, 256, 144, &picture) &&
    picture.height == 144 && picture.width == 144, "a logo fits its box");
  picture_free(&picture);
  close(logo);
  const int text = open("/v/README.md", O_RDONLY | O_CLOEXEC);
  expect(text >= 0 && own_stream_engine_picture(text, 256, 144, &picture), "text is no logo");
  close(text);
}

static struct own_stream_facts facts_at(const char *host, const char *path, char **playlist) {
  char address[512];
  snprintf(address, sizeof address, "%s%s", host, path);
  struct own_stream_facts facts;
  const enum own_stream_check_answer answer = own_stream_check(address, &facts, playlist);
  expect(answer == OWN_STREAM_CHECK_DONE || answer == OWN_STREAM_CHECK_PLAYLIST, path);
  return facts;
}

static void add(const char *path, char *id) {
  char address[256];
  snprintf(address, sizeof address, "%s%s", far, path);
  const struct own_stream_wish wish = {"Station", address, 1};
  expect(own_streams_add(&wish, id, UI_CHANNEL_UUID_SIZE) == OWN_STREAMS_OK, "a stream is added");
}

static int follow_until(int (*done)(const struct ui_stream_now *now), struct ui_stream_now *now) {
  for (int i = 0; i < WAIT_STEPS; i++) {
    own_stream_player_follow(now);
    if (done(now)) return 1;
    usleep(STEP_US);
  }
  return 0;
}

static int plays(const struct ui_stream_now *now) {
  return now->state == UI_STREAM_PLAYING;
}

static int is_silent(const struct ui_stream_now *now) {
  return now->state == UI_STREAM_SILENT;
}

static int came_back(const struct ui_stream_now *now) {
  return starts > 1 && now->state == UI_STREAM_PLAYING;
}

static int start(const char *url) {
  static unsigned runs[64];
  unsigned *run = &runs[starts++ % 64];
  if (sscanf(url, OWN_STREAM_URL, run) != 1) return -1;
  pthread_t thread;
  if (pthread_create(&thread, NULL, open_like_the_player, run)) return -1;
  pthread_detach(thread);
  return 0;
}

static void stop(void) {
  stops++;
}

static void *open_like_the_player(void *argument) {
  static const long reads[] = {4000, 4000, PLAYER_READS_FIRST};
  enum { PROBES = 3 };
  unsigned *run = argument;
  struct first_read probes[PROBES];
  pthread_t threads[PROBES];
  int opened = 0;
  long got = 1;
  while (opened < PROBES && got) {
    struct first_read *probe = &probes[opened];
    probe->run = *run;
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, probe->pair)) return NULL;
    pthread_create(&threads[opened], NULL, serve_first, probe);
    got = read_start(probe->pair[0], reads[opened]);
    if (opened++ == 1) continue;
    close(probe->pair[0]);
    pthread_join(threads[opened - 1], NULL);
  }
  if (got) serve(run);
  if (opened > 1) {
    close(probes[1].pair[0]);
    pthread_join(threads[1], NULL);
  }
  return NULL;
}

static long read_start(int connection, long wanted) {
  char bytes[4096];
  long got = 0;
  ssize_t part = 1;
  while (got < wanted && (part = read(connection, bytes, sizeof bytes)) > 0) got += part;
  return got;
}

static void *serve_first(void *argument) {
  struct first_read *first = argument;
  own_stream_session_serve(first->pair[1], first->run);
  close(first->pair[1]);
  return NULL;
}

static void *serve(void *argument) {
  int pipes[2];
  if (pipe(pipes)) return NULL;
  pthread_t reader;
  pthread_create(&reader, NULL, receive, &pipes[0]);
  own_stream_session_serve(pipes[1], *(unsigned *)argument);
  close(pipes[1]);
  pthread_join(reader, NULL);
  close(pipes[0]);
  return NULL;
}

static void *receive(void *argument) {
  char bytes[4096];
  ssize_t got;
  while ((got = read(*(int *)argument, bytes, sizeof bytes)) > 0) {
    received += (unsigned long)got;
    usleep(PLAYER_PACE_US);
  }
  return NULL;
}

static int64_t now_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static int64_t seconds(void) {
  return (int64_t)time(NULL);
}

static void list_changed(void) {
  list_changes++;
  received_before_change = received;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "own_stream_engine_test: %s\n", what);
  failures++;
}
