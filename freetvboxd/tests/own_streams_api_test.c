#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "cjson/cJSON.h"
#include "own_stream_check.h"
#include "own_stream_engine.h"
#include "own_stream_player.h"
#include "own_stream_session.h"
#include "own_stream_reasons.h"
#include "own_streams_api.h"

#define GOOD "{\"kind\":\"music\",\"plays\":true,\"refusal\":\"\",\"station\":\"Harbour\\u0007 FM\"}"
#define VIDEO "{\"kind\":\"video\",\"plays\":true,\"refusal\":\"\"}"
#define CODEC "{\"kind\":\"video\",\"plays\":false,\"refusal\":\"video_codec\"," \
  "\"video\":{\"codec\":\"vp9\"}}"
#define PAGE "{\"kind\":\"none\",\"plays\":false,\"refusal\":\"web_page\"}"
#define UNREADABLE "{\"kind\":\"none\",\"plays\":false,\"refusal\":\"unreadable\"}"

static int failures;
static char path[200];
static const char *probe_answer;
static const char *text_answer;
static char asked_address[OWN_STREAM_ADDRESS_SIZE];
static int probes;
static int changes;
static int play_status = 200;
static char played[UI_CHANNEL_UUID_SIZE];
static const char *lines_answer = "";
static int child_code;
static int logo_saves;
static int logo_removals;
static int logo_fails;
static char blocked_id[UI_CHANNEL_UUID_SIZE];
static int player_run;
static int engine_stops;
static int stops_before_player = -1;
static int list_changes;
static int kids_menu_open;
static int sound_only_asked = -1;
static int64_t skipped_ms;
static int player_starts;
static int holds_lines;
static int held_lines = -1;
static volatile int program_ended;

static void test_reads_only_with_get(void);
static void test_check(void);
static void test_words(void);
static void test_playlist(void);
static void test_add_batch(void);
static void test_recheck(void);
static void test_logo(void);
static void test_try(void);
static void test_kind_from_the_check(void);
static void test_blocked_stream(void);
static void test_stop_order(void);
static void test_video_on_a_radio_stream(void);
static void test_end_before_the_last_lines(void);
static void test_lines_that_stay_open(void);
static void test_player_opens_twice(void);
static void test_player_that_opens_without_end(void);
static void *serve_pair(void *argument);
static int link_ends_within(unsigned run, int tries);
static int player_start(const char *url);
static void player_stop(void);
static int64_t player_ms(void);
static void list_changed(void);
static char *refuse_play(int *status);
static char *refuse_change(const char *id, const char *pin, int *status);
static void test_broken_bodies(void);
static void test_session(void);
static void *serve(void *argument);
static cJSON *call(const char *method, const char *route, const char *body, int *status);
static int status_of(const char *method, const char *route, const char *body);
static const char *text_of(const cJSON *json, const char *name);
static void note_change(void);
static int64_t clock_now(void);
static int play(const char *id);
static void expect(int condition, const char *what);
static int save_logo(const char *id, const char *base64);
static void remove_logo(const char *id);

static const struct own_streams_hooks hooks = {note_change, clock_now, play, save_logo,
  remove_logo, refuse_play, refuse_change};

int main(void) {
  snprintf(path, sizeof path, "build/tests/own-streams-api-%d.json", (int)getpid());
  own_streams_load(path);
  test_reads_only_with_get();
  test_check();
  test_words();
  test_playlist();
  test_add_batch();
  test_recheck();
  test_logo();
  test_try();
  test_kind_from_the_check();
  test_blocked_stream();
  test_broken_bodies();
  test_session();
  test_stop_order();
  test_video_on_a_radio_stream();
  test_end_before_the_last_lines();
  test_lines_that_stay_open();
  test_player_opens_twice();
  test_player_that_opens_without_end();
  unlink(path);
  if (failures) return 1;
  printf("own_streams_api_test: ok\n");
  return 0;
}

static void test_reads_only_with_get(void) {
  static const char *const routes[] = {"/check ", "/add ", "/try ", "/change ", "/delete ",
    "/order ", "/recheck ", "/logo "};
  for (size_t i = 0; i < sizeof routes / sizeof routes[0]; i++) {
    expect(status_of("GET", routes[i], NULL) == 405, routes[i]);
    expect(status_of("PUT", routes[i], "{}") == 405, routes[i]);
  }
  expect(!changes && !probes, "nothing ran without POST");
  expect(status_of("GET", " HTTP/1.1", NULL) == 200, "the list");
  expect(status_of("GET", "/other ", NULL) == 404, "no such route");
}

static void test_check(void) {
  int status;
  probe_answer = GOOD;
  cJSON *json = call("POST", "/check ", "{\"address\":\"http://a.example/live\"}", &status);
  expect(status == 200 && cJSON_IsTrue(cJSON_GetObjectItem(json, "plays")) &&
    !strcmp(text_of(json, "kind"), "radio") && !strcmp(text_of(json, "station"), "Harbour FM"),
    "a radio stream with a folded name");
  cJSON_Delete(json);
  probe_answer = CODEC;
  json = call("POST", "/check ", "{\"address\":\"http://a.example/live\"}", &status);
  expect(!strcmp(text_of(json, "refusal"), "video_codec") && !strcmp(text_of(json, "codec"), "vp9"),
    "the codec that can't play");
  expect(!strcmp(text_of(json, "reason"), "The box can't play this kind of video (VP9).") &&
    !strcmp(text_of(json, "reason_short"), "This kind of video can't play"), "in words");
  cJSON_Delete(json);
  probe_answer = NULL;
  json = call("POST", "/check ", "{\"address\":\"http://a.example/live\"}", &status);
  expect(status == 200 && !strcmp(text_of(json, "refusal"), "unreadable") &&
    strstr(text_of(json, "reason"), own_stream_reason_of("unreadable")->text), "no answer");
  cJSON_Delete(json);
  const int before = probes;
  json = call("POST", "/check ", "{\"address\":\"http://192.168.1.1/\"}", &status);
  expect(status == 400 && !strcmp(text_of(json, "refusal"), "address_refused") &&
    !strcmp(text_of(json, "reason_short"), "Address at home"), "an address at home gives its reason");
  cJSON_Delete(json);
  expect(status_of("POST", "/check ", "{\"address\":\"http://192.168.1.1/\"}") == 400 &&
    status_of("POST", "/check ", "{\"address\":\"file:///etc/passwd\"}") == 400 &&
    status_of("POST", "/check ", "{\"address\":7}") == 400 && probes == before,
    "a refused address never reaches the media program");
  char body[OWN_STREAM_ADDRESS_SIZE + 64] = "{\"address\":\"http://a.example/";
  const size_t used = strlen(body);
  memset(body + used, 'x', OWN_STREAM_ADDRESS_SIZE);
  memcpy(body + used + OWN_STREAM_ADDRESS_SIZE, "\"}", 3);
  json = call("POST", "/check ", body, &status);
  expect(status == 200 && !strcmp(text_of(json, "refusal"), "address_too_long") &&
    probes == before, "a long address gives its reason");
  cJSON_Delete(json);
}

static void test_words(void) {
  static const char ending[] = ". " UI_STREAM_CHECK_TEXT;
  char whole[OWN_STREAM_REASON_SIZE];
  own_stream_reason_write("video_size", "h264", whole, sizeof whole);
  expect(!strstr(whole, "H264"), "a codec that plays is not named");
  for (size_t i = 0; i < OWN_STREAM_REASON_COUNT; i++) {
    const struct own_stream_reason *reason = &own_stream_reasons[i];
    expect(strlen(reason->refusal) < OWN_STREAM_REFUSAL_SIZE &&
      strlen(reason->refusal) < OWN_STREAM_WORD_SIZE, "a code fits its field");
    expect(strlen(reason->text) + sizeof ending <= UI_LONG_TEXT, "the words fit on the TV");
    own_stream_reason_write(reason->refusal, "", whole, sizeof whole);
    expect(strlen(whole) + 1 < sizeof whole, "the words fit in an answer");
    for (size_t j = 0; j < i; j++) {
      expect(strcmp(own_stream_reasons[j].refusal, reason->refusal), "each code has one row");
    }
  }
}

static void test_playlist(void) {
  int status;
  text_answer = "#EXTM3U\n#EXTINF:-1,One\nhttp://a.example/1\n";
  probe_answer = GOOD;
  cJSON *json = call("POST", "/check ", "{\"address\":\"http://a.example/list.M3U?x=1\"}", &status);
  expect(status == 200 && !strcmp(text_of(json, "playlist"), text_answer), "a playlist by name");
  cJSON_Delete(json);
  probe_answer = UNREADABLE;
  json = call("POST", "/check ", "{\"address\":\"http://a.example/list\"}", &status);
  expect(!strcmp(text_of(json, "playlist"), text_answer), "a playlist by its text");
  cJSON_Delete(json);
  text_answer = "#EXTM3U\n#EXT-X-VERSION:3\nhttp://a.example/part.ts\n";
  probe_answer = GOOD;
  json = call("POST", "/check ", "{\"address\":\"http://a.example/live.m3u\"}", &status);
  expect(!cJSON_GetObjectItem(json, "playlist") && cJSON_IsTrue(cJSON_GetObjectItem(json, "plays")),
    "an HLS stream is one stream");
  cJSON_Delete(json);
  text_answer = "<html><a href=\"http://a.example/\">x</a></html>";
  probe_answer = PAGE;
  json = call("POST", "/check ", "{\"address\":\"http://a.example/list.pls\"}", &status);
  expect(!cJSON_GetObjectItem(json, "playlist") && !strcmp(text_of(json, "refusal"), "web_page"),
    "a web page is no playlist");
  cJSON_Delete(json);
  text_answer = NULL;
}

static void test_add_batch(void) {
  int status;
  changes = 0;
  cJSON *json = call("POST", "/add ", "{\"streams\":["
    "{\"name\":\"One\",\"address\":\"http://a.example/1\",\"radio\":true,\"plays\":true},"
    "{\"name\":\"Two\",\"address\":\"http://a.example/2\",\"radio\":false},"
    "{\"name\":\"One\",\"address\":\"http://a.example/1\",\"radio\":true}]}", &status);
  expect(status == 200 && changes == 1 &&
    cJSON_GetArraySize(cJSON_GetObjectItem(json, "added")) == 2 &&
    cJSON_GetArraySize(cJSON_GetObjectItem(json, "streams")) == 2, "two of three are new");
  expect(!strcmp(text_of(cJSON_GetArrayItem(cJSON_GetObjectItem(json, "streams"), 0), "state"),
    "plays"), "the check of the page is kept");
  cJSON_Delete(json);
  expect(status_of("POST", "/add ", "{\"streams\":["
    "{\"name\":\"Home\",\"address\":\"http://10.0.0.1/\",\"radio\":true}]}") == 400,
    "one bad address alone");
  json = call("POST", "/add ", "{\"streams\":["
    "{\"name\":\"Home\",\"address\":\"http://10.0.0.1/\",\"radio\":true},"
    "{\"name\":\"Three\",\"address\":\"http://a.example/3\",\"radio\":true}]}", &status);
  expect(status == 200 && cJSON_GetArraySize(cJSON_GetObjectItem(json, "added")) == 1,
    "a bad address does not stop the others");
  const cJSON *third = cJSON_GetArrayItem(cJSON_GetObjectItem(json, "added"), 0);
  char body[80];
  snprintf(body, sizeof body, "{\"id\":\"%s\"}", third ? third->valuestring : "");
  cJSON_Delete(json);
  expect(status_of("POST", "/delete ", body) == 200, "and it can go again");
  const size_t room = OWN_STREAMS_LIMIT * 80 + 200;
  char *many = malloc(room);
  size_t used = (size_t)snprintf(many, room, "{\"streams\":[");
  for (int i = 0; i <= OWN_STREAMS_LIMIT; i++) {
    used += (size_t)snprintf(many + used, room - used,
      "%s{\"name\":\"n\",\"address\":\"http://b.example/%d\",\"radio\":true}", i ? "," : "", i);
  }
  snprintf(many + used, room - used, "]}");
  expect(status_of("POST", "/add ", many) == 400, "101 at once");
  free(many);
}

static void test_recheck(void) {
  struct own_stream stream[1];
  own_streams_copy(stream, 1);
  char body[80];
  snprintf(body, sizeof body, "{\"id\":\"%s\"}", stream[0].id);
  probe_answer = VIDEO;
  expect(status_of("POST", "/recheck ", body) == 200, "a new check");
  expect(!strcmp(asked_address, "http://a.example/1"), "asks for the saved address");
  own_streams_copy(stream, 1);
  expect(!stream[0].radio && stream[0].checked_at == 5000, "and notes the kind and the time");
  expect(status_of("POST", "/recheck ", "{\"id\":\"stream-0000000000000000\"}") == 404,
    "an unknown stream");
}

static void test_logo(void) {
  logo_removals = 0;
  struct own_stream stream[1];
  own_streams_copy(stream, 1);
  char body[120];
  snprintf(body, sizeof body, "{\"id\":\"%s\",\"picture\":\"AAAA\"}", stream[0].id);
  expect(status_of("POST", "/logo ", body) == 200 && logo_saves == 1, "a logo is saved");
  own_streams_copy(stream, 1);
  const int64_t first = stream[0].logo;
  expect(status_of("POST", "/logo ", body) == 200, "a second logo in the same second");
  own_streams_copy(stream, 1);
  expect(first && stream[0].logo > first, "gives a new address, so no browser shows the old one");
  logo_fails = 1;
  expect(status_of("POST", "/logo ", body) == 400, "a file that is no picture");
  logo_fails = 0;
  snprintf(body, sizeof body, "{\"id\":\"%s\",\"picture\":\"\"}", stream[0].id);
  expect(status_of("POST", "/logo ", body) == 200 && logo_removals == 1, "no picture removes it");
  own_streams_copy(stream, 1);
  expect(!stream[0].logo, "and the list says so");
  expect(status_of("POST", "/logo ", "{\"id\":\"../../x\",\"picture\":\"AAAA\"}") == 404 &&
    logo_saves == 2, "an id that is not in the list writes no file");
}

static void test_try(void) {
  struct own_stream list[4];
  const char *wish = "{\"name\":\"Try\",\"address\":\"http://a.example/try\",\"radio\":true}";
  expect(status_of("POST", "/try ", wish) == 200 && own_stream_id_good(played), "plays on the TV");
  int status;
  cJSON *json = call("GET", " ", NULL, &status);
  expect(cJSON_GetArraySize(cJSON_GetObjectItem(json, "streams")) == 2, "the page never lists it");
  cJSON_Delete(json);
  played[0] = 0;
  kids_menu_open = 1;
  json = call("POST", "/try ", wish, &status);
  expect(status == 403 && cJSON_IsTrue(cJSON_GetObjectItem(json, "kids_menu")) && !played[0],
    "the kids menu refuses Play on the TV");
  cJSON_Delete(json);
  kids_menu_open = 0;
  play_status = 503;
  expect(status_of("POST", "/try ", wish) == 503 && own_streams_copy(list, 4) == 2,
    "a TV that can't start leaves no trial behind");
}

static void test_kind_from_the_check(void) {
  int status;
  probe_answer = VIDEO;
  expect(status_of("POST", "/check ", "{\"address\":\"http://a.example/tv\"}") == 200, "a check");
  cJSON *json = call("POST", "/add ", "{\"streams\":[{\"name\":\"Not radio\","
    "\"address\":\"http://A.example/tv#radio\",\"radio\":true}]}", &status);
  const cJSON *added = cJSON_GetArrayItem(cJSON_GetObjectItem(json, "added"), 0);
  struct own_stream stream = {.radio = 1};
  expect(added && own_streams_find(added->valuestring, &stream) && !stream.radio,
    "a stream with video stays a TV stream when the request says radio");
  char body[160];
  snprintf(body, sizeof body, "{\"id\":\"%s\"}", stream.id);
  cJSON_Delete(json);
  play_status = 200;
  expect(status_of("POST", "/check ", "{\"address\":\"http://a.example/tv2\"}") == 200, "a check");
  expect(status_of("POST", "/try ",
    "{\"name\":\"Try\",\"address\":\"http://a.example/tv2\",\"radio\":true}") == 200 &&
    own_streams_find(played, &stream) && !stream.radio, "also for Play on the TV");
  own_streams_end_trial("");
  expect(status_of("POST", "/delete ", body) == 200, "the list is as before");
  struct own_stream first[1];
  own_streams_copy(first, 1);
  own_streams_note_plays(first[0].id, OWN_STREAM_RADIO, 1);
  snprintf(body, sizeof body, "{\"id\":\"%s\",\"address\":\"http://a.example/tv2\"}",
    first[0].id);
  expect(status_of("POST", "/change ", body) == 200 && own_streams_find(first[0].id, &stream) &&
    !stream.radio, "and for a new address");
  snprintf(body, sizeof body, "{\"id\":\"%s\",\"address\":\"%s\"}", first[0].id,
    first[0].address);
  expect(status_of("POST", "/change ", body) == 200, "the address is as before");
}

static void test_blocked_stream(void) {
  struct own_stream list[4];
  const int count = own_streams_copy(list, 4);
  snprintf(blocked_id, sizeof blocked_id, "%s", list[0].id);
  char body[200];
  int status;
  snprintf(body, sizeof body, "{\"id\":\"%s\"}", blocked_id);
  cJSON *json = call("POST", "/delete ", body, &status);
  expect(status == 403 && !strcmp(text_of(json, "error"), "Type the Settings PIN") &&
    cJSON_GetObjectItem(json, "wait_seconds"), "Delete of a blocked stream asks for the PIN");
  cJSON_Delete(json);
  snprintf(body, sizeof body, "{\"id\":\"%s\",\"address\":\"http://c.example/\"}", blocked_id);
  expect(status_of("POST", "/change ", body) == 403, "so does a new address");
  snprintf(body, sizeof body, "{\"id\":\"%s\",\"pin\":\"9999\"}", blocked_id);
  expect(status_of("POST", "/delete ", body) == 403, "a wrong PIN");
  struct own_stream now;
  expect(own_streams_copy(list, 4) == count && own_streams_find(blocked_id, &now) &&
    !strcmp(now.address, list[0].address), "nothing changed");
  snprintf(body, sizeof body, "{\"id\":\"%s\",\"name\":\"New\",\"address\":\"%s\"}", blocked_id,
    list[0].address);
  expect(status_of("POST", "/change ", body) == 200, "a new name needs no PIN");
  snprintf(body, sizeof body, "{\"id\":\"%s\"}", list[1].id);
  expect(status_of("POST", "/delete ", body) == 200, "nor does a stream that is not blocked");
  snprintf(body, sizeof body, "{\"id\":\"%s\",\"address\":\"http://c.example/\",\"pin\":\"1234\"}",
    blocked_id);
  expect(status_of("POST", "/change ", body) == 200, "the PIN allows a new address");
  snprintf(body, sizeof body, "{\"id\":\"%s\",\"pin\":\"1234\"}", blocked_id);
  expect(status_of("POST", "/delete ", body) == 200 && !own_streams_find(blocked_id, &now),
    "and Delete");
  blocked_id[0] = 0;
}

static void test_broken_bodies(void) {
  static const char *const bodies[] = {"", "[]", "7", "{", "{\"streams\":{}}", "{\"streams\":[]}",
    "{\"streams\":[7]}", "{\"streams\":[{\"name\":\"a\",\"address\":\"http://a.example/\"}]}"};
  for (size_t i = 0; i < sizeof bodies / sizeof bodies[0]; i++) {
    expect(status_of("POST", "/add ", bodies[i]) == 400, bodies[i]);
  }
  expect(status_of("POST", "/add ", NULL) == 400, "no body");
  expect(status_of("POST", "/order ", "{\"radio\":true,\"ids\":[\"../x\"]}") == 409, "a bad order");
  expect(status_of("POST", "/change ", "{\"id\":\"x\"}") == 400, "a change of nothing");
  expect(status_of("POST", "/delete ", "{\"id\":7}") == 404, "an id that is not text");
}

static void test_session(void) {
  int pipes[2];
  if (pipe(pipes)) exit(2);
  lines_answer = "title Early\nstart 0\ntitle The Salt\x1b Flats\n";
  child_code = 4;
  const unsigned run = own_stream_session_open("http://a.example/1", 1);
  struct own_stream_session_view view;
  own_stream_session_read(run, &view);
  expect(view.link == OWN_STREAM_LINK_CONNECTING, "it connects first");
  expect(own_stream_session_serve(pipes[1], run + 1) == -1, "another run gets nothing");
  unsigned served = run;
  pthread_t thread;
  pthread_create(&thread, NULL, serve, &served);
  for (int i = 0; i < 500; i++) {
    own_stream_session_read(run, &view);
    if (view.link == OWN_STREAM_LINK_ENDED && !strcmp(view.title, "The Salt Flats")) break;
    usleep(10000);
  }
  pthread_join(thread, NULL);
  expect(view.link == OWN_STREAM_LINK_ENDED && !strcmp(view.title, "The Salt Flats"),
    "the last title, folded, and the end");
  expect(own_stream_session_serve(pipes[1], run) == -1, "a run that ended gives nothing more");
  const unsigned next = own_stream_session_open("http://a.example/2", 1);
  own_stream_session_read(run, &view);
  expect(next != run && view.link == OWN_STREAM_LINK_CLOSED && !view.title[0],
    "an old run shows nothing");
  own_stream_session_close();
  close(pipes[0]);
  close(pipes[1]);
}

static void test_stop_order(void) {
  static const struct own_stream_player hands = {player_start, player_stop, player_ms, clock_now,
    list_changed};
  char id[UI_CHANNEL_UUID_SIZE];
  own_streams_add(&(struct own_stream_wish){"Silent", "http://s.example/", 1}, id, sizeof id);
  lines_answer = NULL;
  int pipes[2];
  if (pipe(pipes)) exit(2);
  expect(!own_stream_player_begin(&hands, id) && player_run, "a station opens");
  unsigned run = (unsigned)player_run;
  pthread_t thread;
  pthread_create(&thread, NULL, serve, &run);
  struct own_stream_session_view view = {0};
  for (int i = 0; i < 500 && !view.title[0]; i++) {
    own_stream_session_read(run, &view);
    usleep(10000);
  }
  expect(!strcmp(view.title, "Quiet"), "it is on, and then sends nothing");
  engine_stops = 0;
  own_stream_player_end();
  expect(stops_before_player == 1,
    "the media program ends before the player stops, so the player never waits for a silent station");
  pthread_join(thread, NULL);
  close(pipes[0]);
  close(pipes[1]);
}

static void test_video_on_a_radio_stream(void) {
  static const struct own_stream_player hands = {player_start, player_stop, player_ms, clock_now,
    list_changed};
  char id[UI_CHANNEL_UUID_SIZE];
  own_streams_add(&(struct own_stream_wish){"Not radio", "http://v.example/", 1}, id, sizeof id);
  lines_answer = "kind video\nstart 0\n";
  list_changes = 0;
  own_stream_player_begin(&hands, id);
  unsigned run = (unsigned)player_run;
  pthread_t thread;
  pthread_create(&thread, NULL, serve, &run);
  pthread_join(thread, NULL);
  struct own_stream stream;
  struct ui_stream_now now;
  for (int i = 0; i < 500; i++) {
    own_stream_player_follow(&now);
    if (own_streams_find(id, &stream) && !stream.radio) break;
    usleep(10000);
  }
  expect(!stream.radio && list_changes == 1,
    "a radio stream that sends video becomes a TV stream when it plays, and the TV hears it once");
  expect(sound_only_asked == 1, "the media program was asked for sound only");
  const int starts = player_starts;
  own_stream_player_follow(&now);
  expect(player_starts == starts && now.state == UI_STREAM_CONNECTING,
    "the player waits, so the PIN question comes first");
  skipped_ms += 2100;
  own_stream_player_follow(&now);
  expect(player_starts == starts + 1, "with no PIN question it starts again after 2 seconds");
  run = (unsigned)player_run;
  pthread_create(&thread, NULL, serve, &run);
  pthread_join(thread, NULL);
  expect(!sound_only_asked, "now with its picture");
  own_stream_player_end();
}

static void test_end_before_the_last_lines(void) {
  static const struct own_stream_player hands = {player_start, player_stop, player_ms, clock_now,
    list_changed};
  char id[UI_CHANNEL_UUID_SIZE];
  own_streams_add(&(struct own_stream_wish){"Late line", "http://l.example/", 1}, id, sizeof id);
  lines_answer = "";
  holds_lines = 1;
  program_ended = 0;
  list_changes = 0;
  own_stream_player_begin(&hands, id);
  unsigned run = (unsigned)player_run;
  pthread_t thread;
  pthread_create(&thread, NULL, serve, &run);
  for (int i = 0; i < 1000 && !program_ended; i++) usleep(5000);
  expect(program_ended, "the media program ended");
  expect(!link_ends_within(run, 20), "the end waits for the lines that are not read yet");
  expect(write(held_lines, "kind video\n", 11) == 11, "the last line");
  close(held_lines);
  pthread_join(thread, NULL);
  struct ui_stream_now now;
  own_stream_player_follow(&now);
  struct own_stream stream = {.radio = 1};
  own_streams_find(id, &stream);
  expect(!stream.radio && list_changes == 1 && now.state == UI_STREAM_CONNECTING,
    "a line that is read after the end still makes it a TV stream, never off air");
  own_stream_player_end();
  holds_lines = 0;
}

static void test_lines_that_stay_open(void) {
  lines_answer = "";
  holds_lines = 1;
  unsigned run = own_stream_session_open("http://o.example/", 1);
  pthread_t thread;
  pthread_create(&thread, NULL, serve, &run);
  expect(link_ends_within(run, 2000), "lines that never close hold the end for a moment only");
  pthread_join(thread, NULL);
  close(held_lines);
  own_stream_session_close();
  holds_lines = 0;
}

struct connection {
  int client;
  unsigned run;
  int result;
};

static void test_player_opens_twice(void) {
  int first[2];
  int second[2];
  int third[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, first) || socketpair(AF_UNIX, SOCK_STREAM, 0, second) ||
    socketpair(AF_UNIX, SOCK_STREAM, 0, third)) exit(2);
  const unsigned run = own_stream_session_open("http://two.example/", 1);
  struct own_stream_session_view view;
  pthread_t one;
  pthread_t two;
  lines_answer = "start 0\ntitle First\n";
  struct connection probe = {first[1], run, 0};
  close(first[0]);
  pthread_create(&one, NULL, serve_pair, &probe);
  pthread_join(one, NULL);
  own_stream_session_read(run, &view);
  expect(!probe.result && view.link == OWN_STREAM_LINK_CONNECTING,
    "the player closes the connection that it only reads, and the run goes on");
  lines_answer = NULL;
  struct connection play = {second[1], run, 0};
  pthread_create(&two, NULL, serve_pair, &play);
  for (int i = 0; i < 500 && strcmp(view.title, "Quiet"); i++) {
    usleep(10000);
    own_stream_session_read(run, &view);
  }
  expect(view.link == OWN_STREAM_LINK_PLAYING, "the second connection plays");
  lines_answer = "start 0\ntitle Third\n";
  struct connection again = {third[1], run, 0};
  engine_stops = 0;
  pthread_create(&one, NULL, serve_pair, &again);
  pthread_join(two, NULL);
  expect(engine_stops == 1, "one more connection ends the media program of the last one");
  pthread_join(one, NULL);
  own_stream_session_read(run, &view);
  expect(view.link == OWN_STREAM_LINK_ENDED && !strcmp(view.title, "Third"),
    "when the station itself ends, the run ends");
  own_stream_session_close();
  for (int side = 0; side < 2; side++) {
    if (side) close(first[side]);
    close(second[side]);
    close(third[side]);
  }
}

static void test_player_that_opens_without_end(void) {
  const unsigned run = own_stream_session_open("http://loop.example/", 1);
  lines_answer = "start 0\n";
  int served = 0;
  for (int i = 0; i < 60; i++) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) exit(2);
    close(pair[0]);
    served += !own_stream_session_serve(pair[1], run);
    close(pair[1]);
  }
  expect(served >= 10 && served <= 45, "a player that opens again and again is stopped");
  struct own_stream_session_view view;
  own_stream_session_read(run, &view);
  expect(view.link == OWN_STREAM_LINK_ENDED, "and the wait before the next try begins");
  own_stream_session_close();
}

static void *serve_pair(void *argument) {
  struct connection *connection = argument;
  connection->result = own_stream_session_serve(connection->client, connection->run);
  return NULL;
}

static int link_ends_within(unsigned run, int tries) {
  struct own_stream_session_view view = {0};
  for (int i = 0; i < tries && view.link != OWN_STREAM_LINK_ENDED; i++) {
    usleep(5000);
    own_stream_session_read(run, &view);
  }
  return view.link == OWN_STREAM_LINK_ENDED;
}

static int player_start(const char *url) {
  player_starts++;
  return sscanf(url, OWN_STREAM_URL, &player_run) == 1 ? 0 : -1;
}

static void player_stop(void) {
  stops_before_player = engine_stops;
}

static int64_t player_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000 + skipped_ms;
}

static void list_changed(void) {
  list_changes++;
}

static char *refuse_play(int *status) {
  if (!kids_menu_open) return NULL;
  *status = 403;
  return strdup("{\"error\":\"The kids menu is open on the TV\",\"kids_menu\":true}");
}

static char *refuse_change(const char *id, const char *pin, int *status) {
  if (!blocked_id[0] || strcmp(id, blocked_id) || !strcmp(pin, "1234")) return NULL;
  *status = 403;
  return strdup(pin[0] ? "{\"error\":\"Wrong PIN\",\"wait_seconds\":0}"
    : "{\"error\":\"Type the Settings PIN\",\"wait_seconds\":0}");
}

static void *serve(void *argument) {
  own_stream_session_serve(1, *(unsigned *)argument);
  return NULL;
}

int own_stream_engine_ready(void) {
  return 1;
}

int own_stream_engine_probe(const char *address, char *facts, size_t size) {
  probes++;
  snprintf(asked_address, sizeof asked_address, "%s", address);
  if (!probe_answer) return -1;
  snprintf(facts, size, "%s", probe_answer);
  return 0;
}

int own_stream_engine_text(const char *address, char *out, size_t size) {
  (void)address;
  if (!text_answer) return -1;
  snprintf(out, size, "%s", text_answer);
  return 0;
}

pid_t own_stream_engine_play(const char *address, int sound_only, int output, int lines) {
  sound_only_asked = sound_only;
  (void)address;
  (void)output;
  if (holds_lines) held_lines = dup(lines);
  const pid_t child = fork();
  if (child) return child;
  const char *said = lines_answer ? lines_answer : "start 0\ntitle Quiet\n";
  const ssize_t written = write(lines, said, strlen(said));
  if (!lines_answer) pause();
  _exit(written < 0 ? 1 : child_code);
}

void own_stream_engine_stop(pid_t child) {
  engine_stops++;
  if (child > 0) kill(child, SIGKILL);
}

void own_stream_engine_watch(pid_t child) {
  siginfo_t ended;
  waitid(P_PID, (id_t)child, &ended, WEXITED | WNOWAIT);
  program_ended = 1;
}

int own_stream_engine_wait(pid_t child) {
  int status = 0;
  waitpid(child, &status, 0);
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static cJSON *call(const char *method, const char *route, const char *body, int *status) {
  char *text = NULL;
  *status = own_streams_api_run(method, route, body, &hooks, &text);
  cJSON *json = cJSON_Parse(text);
  expect(json != NULL, "every answer is JSON");
  cJSON_free(text);
  return json;
}

static int status_of(const char *method, const char *route, const char *body) {
  int status = 0;
  cJSON_Delete(call(method, route, body, &status));
  return status;
}

static const char *text_of(const cJSON *json, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(json, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static int save_logo(const char *id, const char *base64) {
  (void)id;
  (void)base64;
  if (logo_fails) return -1;
  logo_saves++;
  return 0;
}

static void remove_logo(const char *id) {
  (void)id;
  logo_removals++;
}

static void note_change(void) {
  changes++;
}

static int64_t clock_now(void) {
  return 5000;
}

static int play(const char *id) {
  snprintf(played, sizeof played, "%s", id);
  return play_status;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "own_streams_api_test: %s\n", what);
  failures++;
}
