#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "guide_api.h"
#include "mcp_actions.h"
#include "mcp_guide.h"
#include "mcp_text.h"
#include "screen_picture.h"

#define PLAY_SECONDS 45
#define SCREEN_SECONDS 15
#define VOLUME_STEP_MS 150
#define USUAL_STEPS 2
#define USUAL_MESSAGE_SECONDS 8
#define MESSAGE_CHARACTERS 100
#define MESSAGE_BYTES (MESSAGE_CHARACTERS * 4 + 16)
#define MINUTE 60
#define STREAM_ID_PREFIX "stream-"
#define STREAM_ID_DIGITS 16

static pthread_mutex_t picture_lock = PTHREAD_MUTEX_INITIALIZER;

static void add_state(cJSON *output, const cJSON *state);
static void add_playing(cJSON *output, const cJSON *answer);
static void add_minutes(cJSON *json, const char *name, const cJSON *from, const char *seconds);
static int add_picture(struct mcp_call *call);
static int encode_picture(struct mcp_call *call, const struct upstream_response *screen);
static int one_target(struct mcp_call *call);
static cJSON *play_order(struct mcp_call *call);
static int add_channel(struct mcp_call *call, cJSON *order);
static int add_recording(struct mcp_call *call, cJSON *order);
static int add_own_stream(struct mcp_call *call, cJSON *order);
static int is_locked(const struct mcp_call *call, const char *kind, const char *uuid);
static int refuse_play(struct mcp_call *call, const struct api_answer *answer);
static int change_volume(struct mcp_call *call, const char *key, int steps);
static int press_volume(struct mcp_call *call, const char *key, int waits);
static int stand_by(struct mcp_call *call, int tv);
static int wake(struct mcp_call *call, int tv);
static int change_timer(struct mcp_call *call, int minutes);

int mcp_tv_state(struct mcp_call *call) {
  struct api_answer state = {0, NULL};
  int refused = mcp_ask_box(call, "GET", "/agent/state", NULL, SCREEN_SECONDS, &state);
  if (!refused) add_state(call->output, state.json);
  if (!refused && mcp_switch(call, "picture", 0)) {
    if (strcmp(mcp_string_of(state.json, "power"), "standby")) refused = add_picture(call);
    else {
      cJSON_AddStringToObject(call->output, "note",
        "The box is in standby, so there is no picture.");
    }
  }
  api_answer_free(&state);
  return refused;
}

int mcp_play_on_tv(struct mcp_call *call) {
  if (one_target(call)) return 1;
  cJSON *order = play_order(call);
  if (!order) return 1;
  struct api_answer answer = {0, NULL};
  const int status = mcp_try_box(call, "POST", "/agent/play", order, PLAY_SECONDS, &answer);
  const int refused = status == 200 ? 0 : refuse_play(call, &answer);
  if (!refused) {
    add_playing(call->output, answer.json);
    cJSON_AddBoolToObject(call->output, "woke", mcp_true_of(answer.json, "woke"));
    mcp_add_text(call->output, "replaced", mcp_string_of(answer.json, "replaced"),
      MCP_TITLE_CHARACTERS);
  }
  api_answer_free(&answer);
  return refused;
}

int mcp_control_playback(struct mcp_call *call) {
  const char *wanted = mcp_text(call, "do");
  const int skips = !strcmp(wanted, "skip");
  const int up = !strcmp(wanted, "volume_up");
  const int down = !strcmp(wanted, "volume_down");
  if (skips != mcp_has(call, "seconds") || (skips && !mcp_whole(call, "seconds", 0))) {
    return mcp_refuse_field(call, "seconds", "goes with skip, only with skip, and is not 0.");
  }
  if (mcp_has(call, "steps") && !up && !down) {
    return mcp_refuse_field(call, "steps", "goes only with volume_up and volume_down.");
  }
  if (up || down) {
    return change_volume(call, up ? "volup" : "voldown", mcp_whole(call, "steps", USUAL_STEPS));
  }
  if (!strcmp(wanted, "mute")) return change_volume(call, "mute", 1);
  cJSON *order = cJSON_CreateObject();
  cJSON_AddStringToObject(order, "do", wanted);
  if (skips) cJSON_AddNumberToObject(order, "seconds", mcp_whole(call, "seconds", 0));
  struct api_answer answer = {0, NULL};
  const int refused = mcp_ask_box(call, "POST", "/agent/playback", order, SCREEN_SECONDS,
    &answer);
  if (!refused) add_playing(call->output, answer.json);
  api_answer_free(&answer);
  return refused;
}

int mcp_set_power(struct mcp_call *call) {
  const char *state = mcp_text(call, "state");
  const int has_timer = mcp_has(call, "sleep_timer_minutes");
  const int minutes = mcp_whole(call, "sleep_timer_minutes", 0);
  const int standby = !strcmp(state, "standby");
  const int tv = mcp_switch(call, "tv", 1);
  if (!state[0] && !has_timer) {
    return mcp_refuse_field(call, "state", "or sleep_timer_minutes is needed.");
  }
  if (!state[0] && mcp_has(call, "tv")) return mcp_refuse_field(call, "tv", "needs state.");
  if (standby && minutes) {
    return mcp_refuse_field(call, "sleep_timer_minutes", "cannot go with state standby.");
  }
  if (standby && stand_by(call, tv)) return 1;
  if (state[0] && !standby && wake(call, tv)) return 1;
  return has_timer ? change_timer(call, minutes) : 0;
}

int mcp_show_message(struct mcp_call *call) {
  char text[MESSAGE_BYTES];
  mcp_text_clean(mcp_text(call, "text"), MESSAGE_CHARACTERS, MCP_TEXT_ONE_LINE, text,
    sizeof text);
  if (!text[0]) return mcp_refuse_field(call, "text", "has no letters to show.");
  if (mcp_over_limit(call, MCP_LIMIT_MESSAGES)) return 1;
  cJSON *body = cJSON_CreateObject();
  cJSON_AddStringToObject(body, "text", text);
  cJSON_AddNumberToObject(body, "seconds", mcp_whole(call, "seconds", USUAL_MESSAGE_SECONDS));
  cJSON_AddStringToObject(body, "by", call->agent->name);
  struct api_answer answer = {0, NULL};
  const int refused = mcp_ask_box(call, "POST", "/agent/message", body, SCREEN_SECONDS, &answer);
  if (!refused) cJSON_AddTrueToObject(call->output, "shown");
  api_answer_free(&answer);
  return refused;
}

int mcp_press_key(struct mcp_call *call) {
  if (mcp_over_limit(call, MCP_LIMIT_KEYS)) return 1;
  cJSON *body = cJSON_CreateObject();
  cJSON_AddStringToObject(body, "key", mcp_text(call, "key"));
  struct api_answer answer = {0, NULL};
  const int refused = mcp_ask_box(call, "POST", "/agent/key", body, SCREEN_SECONDS, &answer);
  if (!refused) cJSON_AddStringToObject(call->output, "pressed", mcp_text(call, "key"));
  api_answer_free(&answer);
  return refused;
}

static void add_state(cJSON *output, const cJSON *state) {
  const cJSON *pressed = cJSON_GetObjectItemCaseSensitive(state, "pressed_seconds_ago");
  const double timer = mcp_number_of(state, "sleep_timer_minutes_left");
  mcp_add_text(output, "power", mcp_string_of(state, "power"), MCP_TITLE_CHARACTERS);
  mcp_add_text(output, "screen", mcp_string_of(state, "screen"), MCP_TITLE_CHARACTERS);
  add_playing(output, state);
  mcp_add_true(output, "kids_menu_open", mcp_true_of(state, "kids_menu"));
  mcp_add_true(output, "kids_menu_locked", mcp_true_of(state, "kids_menu_locked"));
  mcp_add_true(output, "game_open", mcp_true_of(state, "game_open"));
  if (timer > 0) cJSON_AddNumberToObject(output, "sleep_timer_minutes_left", timer);
  if (cJSON_IsNumber(pressed)) {
    cJSON_AddNumberToObject(output, "pressed_seconds_ago", pressed->valuedouble);
  }
}

static void add_playing(cJSON *output, const cJSON *answer) {
  static const char *const texts[] = {"kind", "state", "message", "title", "channel",
    "channel_name", "recording_id"};
  const cJSON *playing = cJSON_GetObjectItemCaseSensitive(answer, "playing");
  if (!cJSON_IsObject(playing)) {
    cJSON_AddNullToObject(output, "playing");
    return;
  }
  cJSON *json = cJSON_AddObjectToObject(output, "playing");
  for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
    mcp_add_text(json, texts[i], mcp_string_of(playing, texts[i]), MCP_TITLE_CHARACTERS);
  }
  const double number = mcp_number_of(playing, "number");
  if (number > 0) cJSON_AddNumberToObject(json, "number", number);
  cJSON_AddBoolToObject(json, "paused", mcp_true_of(playing, "paused"));
  add_minutes(json, "position_minutes", playing, "position_seconds");
  add_minutes(json, "length_minutes", playing, "length_seconds");
  add_minutes(json, "minutes_behind_live", playing, "behind_live_seconds");
}

static void add_minutes(cJSON *json, const char *name, const cJSON *from, const char *seconds) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(from, seconds);
  if (!cJSON_IsNumber(item)) return;
  cJSON_AddNumberToObject(json, name,
    trunc(mcp_number_of(from, seconds) / MINUTE * 10) / 10.0);
}

static int add_picture(struct mcp_call *call) {
  if (mcp_over_limit(call, MCP_LIMIT_PICTURES)) return 1;
  pthread_mutex_lock(&picture_lock);
  struct upstream_response screen = {0, NULL, 0};
  const int status = mcp_fetch_box(call, "/agent/screen.bmp", SCREEN_SECONDS, &screen);
  int refused;
  if (status == 200) refused = encode_picture(call, &screen);
  else {
    struct api_answer answer = {status, status ? cJSON_Parse(screen.body) : NULL};
    refused = mcp_refuse_answer(call, &answer);
    api_answer_free(&answer);
  }
  upstream_response_free(&screen);
  pthread_mutex_unlock(&picture_lock);
  return refused;
}

static int encode_picture(struct mcp_call *call, const struct upstream_response *screen) {
  uint8_t *jpeg = malloc(SCREEN_PICTURE_BYTES);
  const size_t size = jpeg ? screen_picture_jpeg((const uint8_t *)screen->body, screen->size, jpeg,
    SCREEN_PICTURE_BYTES) : 0;
  call->picture = size ? mcp_base64(jpeg, size) : NULL;
  free(jpeg);
  return call->picture ? 0 : mcp_refuse_with(call, "no_picture",
    "The box could not make a picture. Call tv_state without picture.");
}

static int one_target(struct mcp_call *call) {
  static const char *const names[] = {"channel", "recording_id", "stream_id", "media_place",
    "game"};
  int count = 0;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) count += mcp_has(call, names[i]);
  if (count != 1) {
    return mcp_refuse_with(call, "bad_input", "Give exactly one of channel, recording_id, "
      "stream_id, media_place with media_path, or game.");
  }
  if (mcp_has(call, "media_place") != mcp_has(call, "media_path")) {
    return mcp_refuse_field(call, "media_path", "and media_place go together.");
  }
  if (!mcp_switch(call, "from_start", 0)) return 0;
  return mcp_has(call, "recording_id") || mcp_has(call, "media_place") ? 0
    : mcp_refuse_field(call, "from_start", "goes only with recording_id or media.");
}

static cJSON *play_order(struct mcp_call *call) {
  cJSON *order = cJSON_CreateObject();
  int refused = 0;
  if (mcp_has(call, "channel")) refused = add_channel(call, order);
  else if (mcp_has(call, "recording_id")) refused = add_recording(call, order);
  else if (mcp_has(call, "stream_id")) refused = add_own_stream(call, order);
  else if (mcp_has(call, "game")) cJSON_AddStringToObject(order, "game", mcp_text(call, "game"));
  else {
    cJSON *media = cJSON_AddObjectToObject(order, "media");
    cJSON_AddStringToObject(media, "place", mcp_text(call, "media_place"));
    cJSON_AddStringToObject(media, "path", mcp_text(call, "media_path"));
  }
  cJSON_AddBoolToObject(order, "from_start", mcp_switch(call, "from_start", 0));
  cJSON_AddStringToObject(order, "by", call->agent->name);
  if (!refused) return order;
  cJSON_Delete(order);
  return NULL;
}

static int add_channel(struct mcp_call *call, cJSON *order) {
  cJSON *channels = guide_api_channels();
  const cJSON *channel = NULL;
  int refused = channels ? mcp_take_channel(call, channels, &channel)
    : mcp_refuse(call, "recorder_silent");
  const char *uuid = mcp_string_of(channel, "uuid");
  if (!refused && is_locked(call, "channel", uuid)) refused = mcp_refuse(call, "blocked");
  if (!refused) cJSON_AddStringToObject(order, "channel", uuid);
  cJSON_Delete(channels);
  return refused;
}

static int add_recording(struct mcp_call *call, cJSON *order) {
  const char *uuid = mcp_text(call, "recording_id");
  if (!mcp_is_uuid(uuid)) {
    return mcp_refuse_field(call, "recording_id", "must be a recording_id from list_recordings.");
  }
  if (is_locked(call, "recording", uuid)) return mcp_refuse(call, "blocked");
  cJSON_AddStringToObject(order, "recording", uuid);
  return 0;
}

static int add_own_stream(struct mcp_call *call, cJSON *order) {
  const char *id = mcp_text(call, "stream_id");
  const size_t prefix = strlen(STREAM_ID_PREFIX);
  const int shaped = !strncmp(id, STREAM_ID_PREFIX, prefix) &&
    strlen(id) == prefix + STREAM_ID_DIGITS &&
    strspn(id + prefix, "0123456789abcdef") == STREAM_ID_DIGITS;
  if (!shaped) return mcp_refuse_field(call, "stream_id", "must be a stream_id from add_stream.");
  cJSON_AddStringToObject(order, "channel", id);
  return 0;
}

static int is_locked(const struct mcp_call *call, const char *kind, const char *uuid) {
  char path[96];
  snprintf(path, sizeof path, "/parental/locked?%s=%s", kind, uuid);
  cJSON *answer = mcp_peek_box(call, path);
  const int open = cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(answer, "locked"));
  cJSON_Delete(answer);
  return !open;
}

static int refuse_play(struct mcp_call *call, const struct api_answer *answer) {
  const char *code = mcp_string_of(answer->json, "code");
  if (!strcmp(code, "no_channel") && mcp_has(call, "stream_id")) {
    return mcp_refuse(call, "no_stream");
  }
  if (strcmp(code, "cannot_play")) return mcp_refuse_answer(call, answer);
  char refusal[64] = "";
  char message[128];
  mcp_text_clean(mcp_string_of(answer->json, "refusal"), 40, MCP_TEXT_ONE_LINE, refusal,
    sizeof refusal);
  snprintf(message, sizeof message, "The box cannot play this%s%s%s.", refusal[0] ? " (" : "",
    refusal, refusal[0] ? ")" : "");
  return mcp_refuse_with(call, "cannot_play", message);
}

static int change_volume(struct mcp_call *call, const char *key, int steps) {
  for (int i = 0; i < steps; i++) {
    if (i) usleep(VOLUME_STEP_MS * 1000);
    if (i && mcp_key_refused(call)) return 1;
    if (press_volume(call, key, i == steps - 1)) return 1;
  }
  cJSON_AddTrueToObject(call->output, "sent");
  return 0;
}

static int press_volume(struct mcp_call *call, const char *key, int waits) {
  char path[32];
  struct upstream_response pressed = {0, NULL, 0};
  snprintf(path, sizeof path, "/key/%s%s", key, waits ? "/answer" : "");
  const int status = mcp_fetch_box(call, path, SCREEN_SECONDS, &pressed);
  upstream_response_free(&pressed);
  if (status == 200) return 0;
  return mcp_refuse(call, status ? "no_volume" : "box_busy");
}

static int stand_by(struct mcp_call *call, int tv) {
  cJSON *body = cJSON_CreateObject();
  cJSON_AddBoolToObject(body, "tv", tv);
  struct api_answer answer = {0, NULL};
  const int refused = mcp_ask_box(call, "POST", "/agent/standby", body, SCREEN_SECONDS, &answer);
  const double seconds = mcp_number_of(answer.json, "in_seconds");
  if (!refused) cJSON_AddStringToObject(call->output, "power", seconds > 0 ? "on" : "standby");
  if (!refused && seconds > 0) {
    cJSON_AddNumberToObject(call->output, "standby_in_seconds", seconds);
  }
  api_answer_free(&answer);
  return refused;
}

static int wake(struct mcp_call *call, int tv) {
  struct api_answer answer = {0, NULL};
  int refused = mcp_ask_box(call, "GET", "/agent/state", NULL, SCREEN_SECONDS, &answer);
  if (!refused && mcp_true_of(answer.json, "kids_menu_locked")) {
    refused = mcp_refuse(call, "kids_menu_open");
  }
  if (!refused) refused = mcp_key_refused(call);
  if (!refused) {
    refused = mcp_ask_box(call, "GET", tv ? "/power/wake?tv=1" : "/power/wake?tv=0", NULL,
      SCREEN_SECONDS, &answer);
  }
  if (!refused) cJSON_AddStringToObject(call->output, "power", "on");
  api_answer_free(&answer);
  return refused;
}

static int change_timer(struct mcp_call *call, int minutes) {
  struct api_answer answer = {0, NULL};
  int refused = mcp_ask_box(call, "GET", "/agent/state", NULL, SCREEN_SECONDS, &answer);
  if (!refused && minutes && !strcmp(mcp_string_of(answer.json, "power"), "standby")) {
    refused = mcp_refuse(call, "box_in_standby");
  }
  if (!refused) refused = mcp_key_refused(call);
  if (!refused) {
    cJSON *body = minutes ? cJSON_CreateObject() : NULL;
    if (body) cJSON_AddNumberToObject(body, "minutes", minutes);
    refused = mcp_ask_box(call, minutes ? "POST" : "DELETE", "/sleep-timer", body, SCREEN_SECONDS,
      &answer);
  }
  if (!refused) {
    cJSON_AddNumberToObject(call->output, "sleep_timer_minutes_left",
      mcp_number_of(answer.json, "minutes_left"));
  }
  api_answer_free(&answer);
  return refused;
}
