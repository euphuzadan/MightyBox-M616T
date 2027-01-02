#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include "bluetooth.h"
#include "bt_keymap.h"
#include "bt_service.h"
#include "remote.h"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct ui_bluetooth state;
static unsigned generation;
static struct ui_game_pad game_pad;
static unsigned game_pad_generation;
static struct pad_links pad_links;
static int sender = -1;
static bluetooth_message_fn message_handler;

static void *listen_thread(void *argument);
static void handle_message(const char *message);
static void send_command(const char *command);
static enum ui_bluetooth_result result_of(const char *text);
static int parse_game_pad_state(const char *fields, struct ui_game_pad *pad);
static int parse_game_pad_found(const char *fields, struct ui_game_pad *pad);
static int parse_game_pad_saved(const char *fields, struct ui_game_pad *pad);
static int saved_row(const struct pad_links *links, int pad);
static enum ui_game_pad_result game_pad_result_of(const char *text);
static const char *result_text(enum ui_bluetooth_result result);
static int read_field(const char *message, const char *name, char *out, size_t size);

void bluetooth_start(void) {
  pthread_t thread;
  if (pthread_create(&thread, NULL, listen_thread, NULL) == 0) pthread_detach(thread);
}

void bluetooth_set_message_handler(bluetooth_message_fn handler) {
  message_handler = handler;
}

int bluetooth_queue_key(const char *message) {
  char verb[8];
  char name[16];
  char from[8] = "";
  if (sscanf(message, "%7s %15s %7s", verb, name, from) < 2) return 0;
  const int released = !strcmp(verb, "keyup");
  if (!released && strcmp(verb, "key")) return 0;
  const enum ui_key key = bt_keymap_key_by_name(name);
  int number = 0;
  sscanf(from, BT_PAD_KEY_SOURCE "%d", &number);
  if (key != UI_KEY_NONE) remote_push_bluetooth_key(key, released, number - 1);
  return 1;
}

int bluetooth_note_pad_buttons(const char *message) {
  const size_t prefix = strlen(BT_PAD_BUTTONS_MESSAGE);
  if (strncmp(message, BT_PAD_BUTTONS_MESSAGE, prefix)) return 0;
  unsigned buttons = 0;
  int number = 0;
  if (sscanf(message + prefix, "%d %x", &number, &buttons) != 2) return 1;
  if (number < 1 || number > PAD_PLAYERS) return 1;
  pthread_mutex_lock(&lock);
  pad_links.held[number - 1] = buttons;
  pthread_mutex_unlock(&lock);
  return 1;
}

void bluetooth_pad_links(struct pad_links *out) {
  pthread_mutex_lock(&lock);
  *out = pad_links;
  pthread_mutex_unlock(&lock);
}

void bluetooth_pair(void) {
  pthread_mutex_lock(&lock);
  state.pairing = state.available;
  state.connecting = 0;
  state.result = UI_BLUETOOTH_RESULT_NONE;
  generation++;
  pthread_mutex_unlock(&lock);
  send_command("pair");
}

void bluetooth_cancel_pairing(void) {
  send_command("cancel");
}

void bluetooth_forget(void) {
  send_command("forget");
}

void bluetooth_send_audio_command(const char *command) {
  send_command(command);
}

void bluetooth_send_pad_command(const char *command) {
  send_command(command);
}

unsigned bluetooth_copy(struct ui_bluetooth *out) {
  pthread_mutex_lock(&lock);
  *out = state;
  const unsigned copied = generation;
  pthread_mutex_unlock(&lock);
  return copied;
}

void bluetooth_search_game_pads(void) {
  pthread_mutex_lock(&lock);
  game_pad.searching = 1;
  game_pad.result = UI_GAME_PAD_RESULT_NONE;
  game_pad.found_count = 0;
  game_pad_generation++;
  pthread_mutex_unlock(&lock);
  send_command("pad-search");
}

void bluetooth_pair_game_pad(const char *address) {
  pthread_mutex_lock(&lock);
  game_pad.searching = 0;
  game_pad.pairing = 1;
  game_pad.result = UI_GAME_PAD_RESULT_NONE;
  game_pad_generation++;
  pthread_mutex_unlock(&lock);
  char command[BT_MESSAGE_BYTES];
  snprintf(command, sizeof command, "pad-pair %s", address);
  send_command(command);
}

void bluetooth_cancel_game_pad_search(void) {
  send_command("pad-cancel");
}

void bluetooth_forget_game_pad(const char *address) {
  char command[BT_MESSAGE_BYTES];
  snprintf(command, sizeof command, "pad-forget %s", address);
  send_command(command);
}

void bluetooth_swap_game_pads(void) {
  send_command("pad-swap");
}

unsigned bluetooth_game_pad_copy(struct ui_game_pad *out) {
  pthread_mutex_lock(&lock);
  *out = game_pad;
  for (int pad = 0; pad < PAD_PLAYERS; pad++) {
    const int row = saved_row(&pad_links, pad);
    if (row >= 0) out->pads[row].pressed = pad_links.held[pad] != 0;
  }
  const unsigned copied = game_pad_generation;
  pthread_mutex_unlock(&lock);
  return copied;
}

int bluetooth_parse_game_pad(const char *message, struct ui_game_pad *pad) {
  const size_t state_prefix = strlen(BT_PAD_STATE_MESSAGE);
  const size_t found_prefix = strlen(BT_PAD_FOUND_MESSAGE);
  if (!strncmp(message, BT_PAD_STATE_MESSAGE, state_prefix)) {
    return parse_game_pad_state(message + state_prefix - 1, pad);
  }
  const size_t saved_prefix = strlen(BT_PAD_SAVED_MESSAGE);
  if (!strncmp(message, BT_PAD_SAVED_MESSAGE, saved_prefix)) {
    return parse_game_pad_saved(message + saved_prefix, pad);
  }
  if (!strncmp(message, BT_PAD_FOUND_MESSAGE, found_prefix)) {
    return parse_game_pad_found(message + found_prefix, pad);
  }
  return 1;
}

int bluetooth_parse_pad_links(const char *message, struct pad_links *links) {
  const size_t prefix = strlen(BT_PAD_STATE_MESSAGE);
  char value[PAD_PLAYERS + 1];
  if (strncmp(message, BT_PAD_STATE_MESSAGE, prefix)) return 1;
  const char *fields = message + prefix - 1;
  if (!read_field(fields, "links", value, sizeof value) && strlen(value) == PAD_PLAYERS) {
    for (int pad = 0; pad < PAD_PLAYERS; pad++) links->connected[pad] = value[pad] == '1';
  }
  if (!read_field(fields, "numbers", value, sizeof value) && strlen(value) == PAD_PLAYERS) {
    for (int pad = 0; pad < PAD_PLAYERS; pad++) links->saved_number[pad] = value[pad] - '0';
  }
  return 0;
}

void bluetooth_status_json(char *out, size_t size) {
  struct ui_bluetooth shown;
  bluetooth_copy(&shown);
  const char *phase = !shown.running ? "off"
    : !shown.available ? "unavailable"
    : shown.pairing ? "pairing"
    : "ready";
  char battery[8] = "null";
  if (shown.battery >= 0) snprintf(battery, sizeof battery, "%d", shown.battery);
  snprintf(out, size,
    "{\"state\":\"%s\",\"paired\":%s,\"connected\":%s,\"battery\":%s,\"result\":\"%s\"}",
    phase, shown.paired ? "true" : "false", shown.connected ? "true" : "false", battery,
    result_text(shown.result));
}

int bluetooth_parse_state(const char *message, struct ui_bluetooth *out) {
  if (strncmp(message, "state ", 6)) return 1;
  char value[UI_TEXT];
  memset(out, 0, sizeof *out);
  out->running = 1;
  out->battery = -1;
  if (read_field(message, "available", value, sizeof value)) return 1;
  out->available = value[0] == '1';
  if (!read_field(message, "pairing", value, sizeof value)) out->pairing = value[0] == '1';
  if (!read_field(message, "connecting", value, sizeof value)) out->connecting = value[0] == '1';
  if (!read_field(message, "result", value, sizeof value)) out->result = result_of(value);
  if (!read_field(message, "paired", value, sizeof value)) out->paired = value[0] == '1';
  if (!read_field(message, "connected", value, sizeof value)) out->connected = value[0] == '1';
  if (!read_field(message, "battery", value, sizeof value)) sscanf(value, "%d", &out->battery);
  if (!read_field(message, "voice", value, sizeof value)) out->voice = value[0] == '1';
  const char *name = strstr(message, " name=");
  if (name) snprintf(out->name, sizeof out->name, "%s", name + 6);
  return 0;
}

static void *listen_thread(void *argument) {
  (void)argument;
  mkdir(BT_RUN_DIRECTORY, 0755);
  const int listener = socket(AF_UNIX, SOCK_DGRAM, 0);
  if (listener < 0) return NULL;
  struct sockaddr_un address = {.sun_family = AF_UNIX};
  snprintf(address.sun_path, sizeof address.sun_path, "%s/%s", BT_RUN_DIRECTORY, BT_UI_SOCKET);
  unlink(address.sun_path);
  if (bind(listener, (struct sockaddr *)&address, sizeof address)) {
    printf("FREETVBOXD BLUETOOTH SOCKET_FAILED\n");
    close(listener);
    return NULL;
  }
  chmod(address.sun_path, 0600);
  send_command("hello");
  char message[BT_MESSAGE_BYTES];
  for (;;) {
    const ssize_t got = recv(listener, message, sizeof message - 1, 0);
    if (got <= 0) continue;
    message[got] = 0;
    handle_message(message);
  }
  return NULL;
}

static void handle_message(const char *message) {
  if (message_handler && message_handler(message)) return;
  if (bluetooth_queue_key(message)) return;
  if (bluetooth_note_pad_buttons(message)) return;
  pthread_mutex_lock(&lock);
  const int game_pad_message = bluetooth_parse_game_pad(message, &game_pad) == 0;
  if (!bluetooth_parse_pad_links(message, &pad_links)) game_pad_generation++;
  pthread_mutex_unlock(&lock);
  if (game_pad_message) return;
  struct ui_bluetooth parsed;
  if (bluetooth_parse_state(message, &parsed)) return;
  pthread_mutex_lock(&lock);
  state = parsed;
  generation++;
  pthread_mutex_unlock(&lock);
}

static void send_command(const char *command) {
  pthread_mutex_lock(&lock);
  if (sender < 0) sender = socket(AF_UNIX, SOCK_DGRAM, 0);
  const int socket_fd = sender;
  pthread_mutex_unlock(&lock);
  if (socket_fd < 0) return;
  struct sockaddr_un address = {.sun_family = AF_UNIX};
  snprintf(address.sun_path, sizeof address.sun_path, "%s/%s", BT_RUN_DIRECTORY,
    BT_CONTROL_SOCKET);
  sendto(socket_fd, command, strlen(command), MSG_DONTWAIT, (struct sockaddr *)&address,
    sizeof address);
}

static int parse_game_pad_state(const char *fields, struct ui_game_pad *pad) {
  char value[UI_TEXT];
  if (read_field(fields, "searching", value, sizeof value)) return 1;
  pad->searching = value[0] == '1';
  if (!read_field(fields, "pairing", value, sizeof value)) pad->pairing = value[0] == '1';
  int saved = 0;
  if (!read_field(fields, "saved", value, sizeof value)) sscanf(value, "%d", &saved);
  pad->saved = saved < 0 ? 0 : saved > UI_GAME_PADS ? UI_GAME_PADS : saved;
  if (!read_field(fields, "result", value, sizeof value)) pad->result = game_pad_result_of(value);
  int found = 0;
  if (!read_field(fields, "found", value, sizeof value)) sscanf(value, "%d", &found);
  pad->found_count = found < 0 ? 0 : found > UI_GAME_PAD_FOUND_LIMIT ? UI_GAME_PAD_FOUND_LIMIT
    : found;
  return 0;
}

static int parse_game_pad_found(const char *fields, struct ui_game_pad *pad) {
  int index = -1;
  char address[UI_ADDRESS_TEXT];
  if (sscanf(fields, "%d %17s", &index, address) != 2) return 1;
  if (index < 0 || index >= UI_GAME_PAD_FOUND_LIMIT) return 0;
  struct ui_game_pad_found *found = &pad->found[index];
  snprintf(found->address, sizeof found->address, "%s", address);
  const char *name = strstr(fields, " name=");
  snprintf(found->name, sizeof found->name, "%s", name ? name + 6 : "");
  return 0;
}

static int parse_game_pad_saved(const char *fields, struct ui_game_pad *pad) {
  int index = -1;
  char address[UI_ADDRESS_TEXT];
  char value[UI_TEXT];
  if (sscanf(fields, "%d %17s", &index, address) != 2) return 1;
  if (index < 0 || index >= UI_GAME_PADS) return 0;
  struct ui_saved_game_pad *saved = &pad->pads[index];
  snprintf(saved->address, sizeof saved->address, "%s", address);
  if (!read_field(fields, "connected", value, sizeof value)) saved->connected = value[0] == '1';
  const char *name = strstr(fields, " name=");
  snprintf(saved->name, sizeof saved->name, "%s", name ? name + 6 : "");
  return 0;
}

static int saved_row(const struct pad_links *links, int pad) {
  const int number = links->saved_number[pad];
  return links->saved_number[!pad] ? number - 1 : number ? 0 : -1;
}

static enum ui_game_pad_result game_pad_result_of(const char *text) {
  if (!strcmp(text, "paired")) return UI_GAME_PAD_RESULT_PAIRED;
  if (!strcmp(text, "failed")) return UI_GAME_PAD_RESULT_FAILED;
  if (!strcmp(text, "not_found")) return UI_GAME_PAD_RESULT_NOT_FOUND;
  if (!strcmp(text, "remote_busy")) return UI_GAME_PAD_RESULT_REMOTE_BUSY;
  return UI_GAME_PAD_RESULT_NONE;
}

static enum ui_bluetooth_result result_of(const char *text) {
  if (!strcmp(text, "paired")) return UI_BLUETOOTH_RESULT_PAIRED;
  if (!strcmp(text, "not_found")) return UI_BLUETOOTH_RESULT_NOT_FOUND;
  if (!strcmp(text, "failed")) return UI_BLUETOOTH_RESULT_FAILED;
  return UI_BLUETOOTH_RESULT_NONE;
}

static const char *result_text(enum ui_bluetooth_result result) {
  static const char *const names[] = {"none", "paired", "not_found", "failed"};
  return names[result];
}

static int read_field(const char *message, const char *name, char *out, size_t size) {
  char pattern[32];
  snprintf(pattern, sizeof pattern, " %s=", name);
  const char *start = strstr(message, pattern);
  if (!start) return 1;
  start += strlen(pattern);
  const size_t length = strcspn(start, " ");
  if (length >= size) return 1;
  memcpy(out, start, length);
  out[length] = 0;
  return 0;
}
