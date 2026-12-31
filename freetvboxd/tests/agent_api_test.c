#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "agent_access.h"
#include "agent_api.h"
#include "media_api.h"
#include "media_progress.h"

static struct agent_request asked;
static struct agent_request given;
static enum ui_agent_answer given_answer;
static int runs;
static int screen_silent;
static enum media_answer file_answer;
static struct media_facts file_facts;
static int files_read;
static int off_during_file;
static char removed_during_file[AGENT_CALLER_SIZE];
static int saved_position;
static char folder[128];
static char title_seen[256];
static char path_seen[256];
static int failures;

static void test_switched_off(void);
static void test_state(void);
static void test_play(void);
static void test_play_file(void);
static void test_stopped_during_a_call(void);
static void test_caller(void);
static int caller_is(const char *request, const char *wanted);
static void test_playback(void);
static void test_standby_key_message(void);
static void test_refusal_codes(void);
static void test_agents(void);
static int call(const char *method, const char *path, const char *body, const char *wanted);
static int call_agents(const char *method, const char *path, const char *body, char **json);
static void expect(int condition, const char *what);

static int run_fake(struct agent_request *request, enum ui_agent_answer *answer) {
  const enum ui_agent_answer admission = agent_api_admission(request->caller);
  if (admission != UI_AGENT_OK) {
    *answer = admission;
    return 0;
  }
  runs++;
  asked = *request;
  if (request->play.file.title) {
    snprintf(title_seen, sizeof title_seen, "%s", request->play.file.title);
    snprintf(path_seen, sizeof path_seen, "%s", request->play.file.path);
  }
  request->state = given.state;
  request->woke = given.woke;
  request->standby_seconds = given.standby_seconds;
  snprintf(request->replaced, sizeof request->replaced, "%s", given.replaced);
  *answer = request->action == AGENT_READ_STATE ? UI_AGENT_OK : given_answer;
  return screen_silent;
}

static enum media_answer read_fake(const char *place, const char *path,
  struct media_facts *facts, int64_t *bytes) {
  (void)place;
  (void)path;
  files_read++;
  if (off_during_file) agent_access_set_enabled(0);
  if (removed_during_file[0]) agent_access_remove(removed_during_file);
  *facts = file_facts;
  *bytes = 1000;
  return file_answer;
}

static char *states_fake(void) {
  return strdup("{\"states\":[]}");
}

static int64_t box_time = 1766480000;

static int64_t now_fake(void) {
  return box_time;
}

static struct agent_api_hooks hooks = {run_fake, read_fake, states_fake, now_fake, NULL};

int media_progress_find(int64_t bytes, const char *name, struct media_progress *out) {
  (void)bytes;
  (void)name;
  *out = (struct media_progress){.position_seconds = saved_position, .length_seconds = 5000};
  return saved_position > 0;
}

int media_target_read(const cJSON *request, struct media_target *target) {
  const cJSON *place = cJSON_GetObjectItemCaseSensitive(request, "place");
  const cJSON *path = cJSON_GetObjectItemCaseSensitive(request, "path");
  if (!cJSON_IsString(place) || !cJSON_IsString(path)) return -1;
  snprintf(target->place, sizeof target->place, "%s", place->valuestring);
  snprintf(target->path, sizeof target->path, "%s", path->valuestring);
  return 0;
}

int main(void) {
  snprintf(folder, sizeof folder, "/tmp/agent-api-test-%d", (int)getpid());
  agent_access_start(folder);
  given.state.screen = "live_tv";
  given.state.pressed_seconds_ago = -1;
  test_switched_off();
  agent_access_set_enabled(1);
  test_state();
  test_play();
  test_play_file();
  test_stopped_during_a_call();
  test_caller();
  test_playback();
  test_standby_key_message();
  test_refusal_codes();
  test_agents();
  agent_access_forget_all();
  rmdir(folder);
  if (failures) return 1;
  printf("agent_api_test: ok\n");
  return 0;
}

static void test_switched_off(void) {
  static const char *const routes[] = {"/agent/state ", "/agent/recording-states ",
    "/agent/screen.bmp "};
  for (int i = 0; i < 3; i++) {
    expect(call("GET", routes[i], NULL, "\"code\":\"agents_off\"") == 409, routes[i]);
  }
  expect(call("POST", "/agent/key ", "{\"key\":\"up\"}", "agents_off") == 409, "key while off");
  expect(!runs, "nothing reaches the screen while the switch is off");
}

static void test_state(void) {
  expect(call("GET", "/agent/state ", NULL, "\"playing\":null") == 200, "nothing plays");
  expect(call("GET", "/agent/state ", NULL, "\"power\":\"on\",\"screen\":\"live_tv\","
    "\"kids_menu\":false,\"kids_menu_locked\":false,"
    "\"game_open\":false,\"sleep_timer_minutes_left\":0,") == 200, "state");
  given.state.playing = (struct ui_now_playing){.kind = UI_PLAYING_STREAM,
    .state = UI_PLAYING_SILENT, .radio = 1, .title = "Harbour FM", .channel_uuid = "stream-1",
    .channel_name = "Harbour FM", .number = 900,
    .message = "This station isn't playing right now. Checked again every minute."};
  given.state.pressed_seconds_ago = 12;
  expect(call("GET", "/agent/state ", NULL, "\"kind\":\"stream\",\"state\":\"not_playing\","
    "\"message\":\"This station isn't playing right now. Checked again every minute.\"") == 200,
    "a silent station says so");
  expect(call("GET", "/agent/state ", NULL, "\"pressed_seconds_ago\":12") == 200, "last key");
  given.state.playing = (struct ui_now_playing){.kind = UI_PLAYING_RECORDING,
    .state = UI_PLAYING_PAUSED, .paused = 1, .title = "Hard Quiz", .recording_uuid = "r1",
    .position_seconds = 60, .length_seconds = 1800};
  expect(call("GET", "/agent/state ", NULL, "\"recording_id\":\"r1\",\"paused\":true,"
    "\"position_seconds\":60,\"length_seconds\":1800}") == 200, "a paused recording");
  given.state.playing = (struct ui_now_playing){0};
  expect(call("GET", "/agent/recording-states ", NULL, "\"states\"") == 200, "watched states");
  screen_silent = 1;
  expect(call("GET", "/agent/state ", NULL, "\"code\":\"box_busy\"") == 503, "a silent screen");
  screen_silent = 0;
  expect(call("POST", "/agent/state ", "{}", "bad_input") == 404, "state is read only");
  expect(call("GET", "/agent/other ", NULL, "bad_input") == 404, "no other route");
}

static void test_play(void) {
  given.woke = 1;
  snprintf(given.replaced, sizeof given.replaced, "ABC News");
  expect(call("POST", "/agent/play ", "{\"channel\":\"c1\",\"by\":\"Claude\"}",
    "{\"woke\":true,\"replaced\":\"ABC News\",\"playing\":null}") == 200, "a channel");
  expect(asked.play.kind == UI_AGENT_PLAY_CHANNEL && !strcmp(asked.play.uuid, "c1") &&
    !strcmp(asked.by, "Claude") && asked.play.tv_wanted && !asked.play.from_start, "the order");
  call("POST", "/agent/play ", "{\"recording\":\"r1\",\"from_start\":true,\"tv\":false}", "woke");
  expect(asked.play.kind == UI_AGENT_PLAY_RECORDING && asked.play.from_start &&
    !asked.play.tv_wanted, "a recording from its start");
  call("POST", "/agent/play ", "{\"game\":\"golf\"}", "woke");
  expect(asked.play.kind == UI_AGENT_PLAY_GAME && asked.play.game == UI_GOLF_GAME, "a game");
  static const char *const bad[] = {"{}", "[]", "x", "{\"channel\":\"a\",\"game\":\"golf\"}",
    "{\"channel\":\"\"}", "{\"channel\":5}", "{\"game\":\"chess\"}", "{\"media\":{}}",
    "{\"media\":\"x\"}", "{\"channel\":\"a\",\"from_start\":1}",
    "{\"recording\":\"0123456789012345678901234567890123456789012345678901234567890123456789\"}"};
  const int before = runs;
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    expect(call("POST", "/agent/play ", bad[i], "\"code\":\"bad_input\"") == 400, bad[i]);
  }
  expect(runs == before, "a bad order never reaches the screen");
}

static void test_play_file(void) {
  const char *order = "{\"media\":{\"place\":\"usb-sdb1\",\"path\":\"Movies/Surf comp.mp4\"}}";
  file_facts = (struct media_facts){.kind = MEDIA_VIDEO, .plays = 1};
  snprintf(file_facts.name, sizeof file_facts.name, "Surf comp.mp4");
  file_answer = MEDIA_OK;
  saved_position = 300;
  expect(call("POST", "/agent/play ", order, "woke") == 200, "a file");
  expect(asked.play.kind == UI_AGENT_PLAY_FILE && !strcmp(title_seen, "Surf comp") &&
    !strcmp(path_seen, "Movies/Surf comp.mp4"), "its title has no ending");
  expect(asked.play.file.from_seconds == 300, "a file goes on where it stopped");
  call("POST", "/agent/play ", "{\"media\":{\"place\":\"usb-sdb1\",\"path\":\"a.mp4\"},"
    "\"from_start\":true}", "woke");
  expect(asked.play.file.from_seconds == 0, "or from the start");
  snprintf(file_facts.title, sizeof file_facts.title, "Headland");
  file_facts.kind = MEDIA_MUSIC;
  call("POST", "/agent/play ", order, "woke");
  expect(!strcmp(title_seen, "Headland"), "music has the title of its tag");
  file_facts.plays = 0;
  snprintf(file_facts.refusal, sizeof file_facts.refusal, "codec");
  expect(call("POST", "/agent/play ", order, "\"code\":\"cannot_play\",\"refusal\":\"codec\"") ==
    409, "a refused file says why");
  file_facts.plays = 1;
  file_facts.kind = MEDIA_PHOTO;
  expect(call("POST", "/agent/play ", order, "cannot_play") == 409, "a photo does not play");
  file_answer = MEDIA_GONE;
  expect(call("POST", "/agent/play ", order, "\"code\":\"place_gone\"") == 404, "no stick");
  const int before = files_read;
  given.state.kids_menu = 1;
  expect(call("POST", "/agent/play ", order, "kids_menu_open") == 403 && files_read == before,
    "the kids menu refuses before the file is read");
  given.state.kids_unlocked = 1;
  expect(call("POST", "/agent/play ", order, "place_gone") == 404 && files_read == before + 1,
    "an open kids menu makes way for a file");
  given.state.kids_unlocked = 0;
  files_read = before;
  given.state.kids_menu = 0;
}

static void test_stopped_during_a_call(void) {
  const char *order = "{\"media\":{\"place\":\"usb-sdb1\",\"path\":\"a.mp4\"}}";
  file_facts = (struct media_facts){.kind = MEDIA_VIDEO, .plays = 1, .name = "a.mp4"};
  file_answer = MEDIA_OK;
  int before = runs;
  off_during_file = 1;
  expect(call("POST", "/agent/play ", order, "\"code\":\"agents_off\"") == 409 &&
    runs == before + 1, "a file does not play when the switch goes off while it is read");
  off_during_file = 0;
  agent_access_set_enabled(1);
  struct agent agent;
  char key[AGENT_KEY_SIZE];
  agent_access_add("Codex", box_time, &agent, key);
  hooks.caller = agent.id;
  before = runs;
  expect(call("POST", "/agent/play ", order, "woke") == 200 && runs == before + 2 &&
    !strcmp(asked.caller, agent.id), "the screen gets the id of the key");
  snprintf(removed_during_file, sizeof removed_during_file, "%s", agent.id);
  before = runs;
  expect(call("POST", "/agent/play ", order, "\"code\":\"wrong_key\"") == 401 &&
    runs == before + 1, "nor when the key is removed while it is read");
  removed_during_file[0] = 0;
  expect(call("GET", "/agent/recording-states ", NULL, "wrong_key") == 401,
    "a removed key reads nothing");
  hooks.caller = NULL;
  expect(call("GET", "/agent/state ", NULL, "power") == 200, "a call with no key id goes on");
}

static void test_caller(void) {
  expect(caller_is("GET /agent/state HTTP/1.1\r\nHost: x\r\nx-freetvbox-agent:0123456789abcdef"
    "\r\n\r\n", "0123456789abcdef"), "the id of the key is in a header");
  expect(caller_is("GET / HTTP/1.1\r\nX-Freetvbox-Agent:  0123456789abcdef \r\n\r\n",
    "0123456789abcdef"), "with spaces round it");
  expect(caller_is("GET / HTTP/1.1\r\nHost: x\r\n\r\n", ""), "the header can be absent");
  expect(caller_is("POST / HTTP/1.1\r\n\r\n\r\nX-Freetvbox-Agent: 0123456789abcdef", ""),
    "a body is no header");
  static const char *const bad[] = {"", "0123", "0123456789abcdef0", "0123456789ABCDEF"};
  for (int i = 0; i < 4; i++) {
    char request[128];
    snprintf(request, sizeof request, "GET / HTTP/1.1\r\nX-Freetvbox-Agent: %s\r\n\r\n", bad[i]);
    expect(caller_is(request, "?"), "a damaged id is no key");
  }
}

static int caller_is(const char *request, const char *wanted) {
  char caller[AGENT_CALLER_SIZE];
  agent_api_caller(request, caller);
  return !strcmp(caller, wanted);
}

static void test_playback(void) {
  expect(call("POST", "/agent/playback ", "{\"do\":\"pause\"}", "{\"playing\":null}") == 200 &&
    asked.playback.what == UI_AGENT_PAUSE, "pause");
  call("POST", "/agent/playback ", "{\"do\":\"play\"}", "playing");
  expect(asked.playback.what == UI_AGENT_RESUME, "play");
  call("POST", "/agent/playback ", "{\"do\":\"skip\",\"seconds\":-30}", "playing");
  expect(asked.playback.what == UI_AGENT_SKIP && asked.playback.seconds == -30, "skip back");
  static const char *const bad[] = {"{}", "{\"do\":\"rewind\"}", "{\"do\":\"skip\"}",
    "{\"do\":\"skip\",\"seconds\":0}", "{\"do\":\"skip\",\"seconds\":7201}",
    "{\"do\":\"skip\",\"seconds\":1.5}"};
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    expect(call("POST", "/agent/playback ", bad[i], "bad_input") == 400, bad[i]);
  }
}

static void test_standby_key_message(void) {
  given.standby_seconds = 60;
  expect(call("POST", "/agent/standby ", "{\"tv\":true}", "{\"in_seconds\":60}") == 200 &&
    asked.play.tv_wanted, "standby");
  expect(call("POST", "/agent/key ", "{\"key\":\"channel_up\"}", "{\"pressed\":\"channel_up\"}") ==
    200 && asked.key == UI_KEY_CHANNEL_UP, "a key");
  static const char *const bad_keys[] = {"{\"key\":\"menu\"}", "{\"key\":\"0x1234\"}",
    "{\"key\":\"1\"}", "{\"key\":\"red\"}", "{\"key\":5}", "{}"};
  for (size_t i = 0; i < sizeof bad_keys / sizeof bad_keys[0]; i++) {
    expect(call("POST", "/agent/key ", bad_keys[i], "bad_input") == 400, bad_keys[i]);
  }
  expect(call("POST", "/agent/message ", "{\"text\":\"Dinner\\nis ready\",\"by\":\"Claude\"}",
    "{\"shown\":true}") == 200, "a message");
  expect(!strcmp(asked.text, "Dinner is ready") && asked.seconds == 8, "one line for 8 seconds");
  char longest[400] = "{\"text\":\"";
  for (int i = 0; i < 101; i++) strcat(longest, "a");
  strcat(longest, "\"}");
  const char *const bad[] = {"{}", "{\"text\":\"\"}", "{\"text\":\"\\n\"}", longest,
    "{\"text\":\"a\",\"seconds\":4}", "{\"text\":\"a\",\"seconds\":21}"};
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    expect(call("POST", "/agent/message ", bad[i], "bad_input") == 400, bad[i]);
  }
}

static void test_refusal_codes(void) {
  static const struct {
    enum ui_agent_answer answer;
    int status;
    const char *code;
  } wanted[] = {
    {UI_AGENT_KIDS_MENU, 403, "kids_menu_open"}, {UI_AGENT_KIDS_OPEN, 403, "kids_menu_showing"},
    {UI_AGENT_BLOCKED, 403, "blocked"},
    {UI_AGENT_PRIVATE_SCREEN, 409, "private_screen"}, {UI_AGENT_KEY_REFUSED, 409, "key_refused"},
    {UI_AGENT_IN_STANDBY, 409, "box_in_standby"}, {UI_AGENT_IS_UPDATING, 409, "updating"},
    {UI_AGENT_GAME_OPEN, 409, "game_open"}, {UI_AGENT_NOTHING_PLAYS, 409, "nothing_plays"},
    {UI_AGENT_CANNOT_PAUSE, 409, "cannot_pause"}, {UI_AGENT_CANNOT_SKIP, 409, "cannot_skip"},
    {UI_AGENT_CANNOT_PLAY, 409, "cannot_play"}, {UI_AGENT_NO_CHANNEL, 404, "no_channel"},
    {UI_AGENT_NO_RECORDING, 404, "no_recording"}, {UI_AGENT_PLACE_GONE, 404, "place_gone"},
    {UI_AGENT_BUSY, 503, "box_busy"}, {UI_AGENT_OFF, 409, "agents_off"},
    {UI_AGENT_KEY_GONE, 401, "wrong_key"},
  };
  const int count = (int)(sizeof wanted / sizeof wanted[0]);
  expect(count == UI_AGENT_ANSWER_COUNT - 1, "each answer has a code");
  for (int i = 0; i < count; i++) {
    char code[64];
    snprintf(code, sizeof code, "\"code\":\"%s\"", wanted[i].code);
    given_answer = wanted[i].answer;
    expect(call("POST", "/agent/key ", "{\"key\":\"up\"}", code) == wanted[i].status, code);
  }
  given_answer = UI_AGENT_OK;
}

static void test_agents(void) {
  char *json = NULL;
  expect(call_agents("POST", "/agents ", "{\"name\":\"Claude Code\"}", &json) == 200, "a new key");
  cJSON *added = cJSON_Parse(json);
  char key[128] = "";
  char id[64] = "";
  snprintf(key, sizeof key, "%s", cJSON_GetObjectItem(added, "key")->valuestring);
  snprintf(id, sizeof id, "%s", cJSON_GetObjectItem(added, "id")->valuestring);
  cJSON_Delete(added);
  cJSON_free(json);
  expect(call_agents("GET", "/agents ", NULL, &json) == 200 && !strstr(json, key) &&
    !strstr(json, key + 10) && strstr(json, id) && strstr(json, "\"limit\":16"), "the list");
  cJSON_free(json);
  char body[256];
  snprintf(body, sizeof body, "{\"key\":\"%s\"}", key);
  expect(call_agents("POST", "/agents/check ", body, &json) == 200 && !strstr(json, key) &&
    strstr(json, "\"name\":\"Claude Code\",\"delete_allowed\":false,\"clock_set\":true"),
    "the key is right");
  cJSON_free(json);
  box_time = 0;
  expect(call_agents("POST", "/agents/check ", body, &json) == 200 &&
    strstr(json, "\"clock_set\":false"), "the key works before the box has the time");
  cJSON_free(json);
  box_time = 1766480000;
  expect(call_agents("POST", "/agents/check ", "{\"key\":\"ftb_agent_0\"}", &json) == 401 &&
    strstr(json, "wrong_key"), "a wrong key");
  cJSON_free(json);
  expect(call_agents("POST", "/agents/check ", NULL, &json) == 401, "no key");
  cJSON_free(json);
  expect(call_agents("POST", "/agents ", "{\"name\":\"Freetvbox\"}", &json) == 400 &&
    strstr(json, "\"code\":\"bad_input\""), "upstream name");
  cJSON_free(json);
  expect(call_agents("POST", "/agents ", "{\"name\":\"MightyBox\"}", &json) == 400 &&
    strstr(json, "\"code\":\"bad_input\""), "own name");
  cJSON_free(json);
  expect(call_agents("POST", "/agents ", "{\"name\":\"claude CODE\"}", &json) == 409 &&
    strstr(json, "\"code\":\"name_taken\""), "a name that is taken");
  cJSON_free(json);
  agent_access_set_enabled(0);
  expect(call_agents("POST", "/agents/check ", body, &json) == 409 && strstr(json, "agents_off"),
    "the key while off");
  cJSON_free(json);
  expect(call_agents("POST", "/agents ", "{\"name\":\"Codex\"}", &json) == 409 &&
    strstr(json, "Turn it on on the TV first"), "a new key while off");
  cJSON_free(json);
  char path[128];
  snprintf(path, sizeof path, "/agents/%sff ", id);
  expect(call_agents("DELETE", path, NULL, &json) == 404 && strstr(json, "no_agent"), "long id");
  cJSON_free(json);
  snprintf(path, sizeof path, "/agents/%s ", id);
  expect(call_agents("DELETE", path, NULL, &json) == 200 && strstr(json, "\"agents\":[]"),
    "a key goes while off");
  cJSON_free(json);
  expect(call_agents("DELETE", path, NULL, &json) == 404, "and only once");
  cJSON_free(json);
  expect(call_agents("PATCH", "/agents ", "{\"enabled\":true}", &json) == 404 &&
    !agent_access_enabled(), "no route turns it on");
  cJSON_free(json);
  agent_access_set_enabled(1);
}

static int call(const char *method, const char *path, const char *body, const char *wanted) {
  char *json = NULL;
  const struct agent_api_call asked_route = {method, path, body};
  const int status = agent_api_answer(&asked_route, &hooks, &json);
  if (!json || !strstr(json, wanted)) {
    printf("FAIL agent api: %s %s has no %s\n", path, json ? json : "nothing", wanted);
    failures++;
  }
  cJSON_free(json);
  return status;
}

static int call_agents(const char *method, const char *path, const char *body, char **json) {
  const struct agent_api_call asked_route = {method, path, body};
  return agents_api_answer(&asked_route, &hooks, json);
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL agent api: %s\n", what);
}
