#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "settings_lock.h"

static int failures;
static char lock_file[256];

static void expect(int condition, const char *test, const char *what);
static void test_valid_pins(void);
static void test_hash(void);
static void test_wait_after(void);
static void test_off_by_default(void);
static void test_set_and_check(void);
static void test_file_keeps_no_pin(void);
static void test_lockout(void);
static void test_lockout_survives_restart(void);
static void test_clear(void);
static void test_pin_id(void);
static void test_bad_file(void);
static void test_unreadable_file(void);
static void test_read_error(void);
static void test_read_only_folder(void);
static void read_file(char *out, size_t size);
static void write_file(const char *text);

int main(void) {
  snprintf(lock_file, sizeof lock_file, "/tmp/settings_lock_test.%d", (int)getpid());
  test_valid_pins();
  test_hash();
  test_wait_after();
  test_off_by_default();
  test_set_and_check();
  test_file_keeps_no_pin();
  test_lockout();
  test_lockout_survives_restart();
  test_clear();
  test_pin_id();
  test_bad_file();
  test_unreadable_file();
  test_read_error();
  test_read_only_folder();
  unlink(lock_file);
  if (failures) {
    printf("settings_lock_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("settings_lock_test: all passed\n");
  return 0;
}

static void test_valid_pins(void) {
  expect(settings_lock_valid_pin("0000"), "valid", "four zeros");
  expect(settings_lock_valid_pin("4821"), "valid", "four digits");
  expect(!settings_lock_valid_pin("482"), "valid", "three digits");
  expect(!settings_lock_valid_pin("48210"), "valid", "five digits");
  expect(!settings_lock_valid_pin("48a1"), "valid", "a letter");
  expect(!settings_lock_valid_pin(""), "valid", "empty");
  expect(!settings_lock_valid_pin(NULL), "valid", "missing");
}

static void test_hash(void) {
  uint8_t salt[SETTINGS_LOCK_SALT_BYTES] = {0};
  uint8_t other_salt[SETTINGS_LOCK_SALT_BYTES] = {1};
  char first[SETTINGS_LOCK_HASH_HEX + 1];
  char again[SETTINGS_LOCK_HASH_HEX + 1];
  char other_pin[SETTINGS_LOCK_HASH_HEX + 1];
  char salted[SETTINGS_LOCK_HASH_HEX + 1];
  settings_lock_hash(salt, "1234", first);
  settings_lock_hash(salt, "1234", again);
  settings_lock_hash(salt, "1235", other_pin);
  settings_lock_hash(other_salt, "1234", salted);
  expect(strlen(first) == SETTINGS_LOCK_HASH_HEX, "hash", "64 hex characters");
  expect(!strcmp(first, again), "hash", "same salt and PIN give the same hash");
  expect(strcmp(first, other_pin) != 0, "hash", "another PIN gives another hash");
  expect(strcmp(first, salted) != 0, "hash", "another salt gives another hash");
  expect(!strstr(first, "1234"), "hash", "the PIN is not in the hash");
}

static void test_wait_after(void) {
  expect(settings_lock_wait_after(0) == 0, "wait", "no wait before a wrong PIN");
  expect(settings_lock_wait_after(4) == 0, "wait", "no wait after 4 wrong PINs");
  expect(settings_lock_wait_after(5) == 60, "wait", "1 minute after 5 wrong PINs");
  expect(settings_lock_wait_after(6) == 120, "wait", "2 minutes after 6");
  expect(settings_lock_wait_after(7) == 240, "wait", "4 minutes after 7");
  expect(settings_lock_wait_after(8) == 480, "wait", "8 minutes after 8");
  expect(settings_lock_wait_after(9) == 900, "wait", "15 minutes after 9");
  expect(settings_lock_wait_after(40) == 900, "wait", "never longer than 15 minutes");
  expect(settings_lock_wait_after(1000000) == 900, "wait", "a huge count stays at 15 minutes");
}

static void test_off_by_default(void) {
  unlink(lock_file);
  settings_lock_load(lock_file, 100);
  struct settings_lock_state state;
  settings_lock_state(100, &state);
  int wait = -1;
  expect(!state.on, "off", "no file means no lock");
  expect(settings_lock_check("1234", 100, &wait) == SETTINGS_LOCK_OFF, "off", "check says off");
}

static void test_set_and_check(void) {
  const unsigned before = settings_lock_generation();
  expect(settings_lock_set("12a4") == -1, "set", "a bad PIN is refused");
  expect(settings_lock_generation() == before, "set", "a refused PIN changes nothing");
  expect(settings_lock_set("2468") == 0, "set", "a good PIN is saved");
  expect(settings_lock_generation() != before, "set", "saving moves the generation");
  struct settings_lock_state state;
  settings_lock_state(100, &state);
  expect(state.on, "set", "the lock is on");
  int wait = -1;
  expect(settings_lock_check("2468", 100, &wait) == SETTINGS_LOCK_RIGHT, "set", "right PIN");
  expect(wait == 0, "set", "no wait after the right PIN");
  expect(settings_lock_check("2469", 100, &wait) == SETTINGS_LOCK_WRONG, "set", "wrong PIN");
  expect(settings_lock_check("24", 100, &wait) == SETTINGS_LOCK_WRONG, "set", "short PIN");
  settings_lock_load(lock_file, 200);
  expect(settings_lock_check("2468", 200, &wait) == SETTINGS_LOCK_RIGHT, "set",
    "the PIN works after a restart");
}

static int holds_value(const char *text, const char *value) {
  const size_t length = strlen(value);
  for (const char *at = strstr(text, value); at; at = strstr(at + 1, value)) {
    const int starts = at == text || !isxdigit((unsigned char)at[-1]);
    if (starts && !isxdigit((unsigned char)at[length])) return 1;
  }
  return 0;
}

static void test_file_keeps_no_pin(void) {
  settings_lock_set("8642");
  char text[512];
  read_file(text, sizeof text);
  expect(!holds_value(text, "8642"), "file", "the file never holds the PIN");
  expect(strstr(text, "salt=") && strstr(text, "hash="), "file", "salt and hash are stored");
  struct stat info;
  expect(stat(lock_file, &info) == 0 && (info.st_mode & 0777) == 0600, "file",
    "only root can read the file");
  char other[512];
  settings_lock_set("8642");
  read_file(other, sizeof other);
  expect(strcmp(text, other) != 0, "file", "each save gets a new salt");
}

static void test_lockout(void) {
  settings_lock_set("1357");
  int wait = -1;
  for (int i = 0; i < 4; i++) settings_lock_check("0000", 1000, &wait);
  expect(wait == 0, "lockout", "no wait after 4 wrong PINs");
  expect(settings_lock_check("0000", 1000, &wait) == SETTINGS_LOCK_WRONG, "lockout",
    "the fifth wrong PIN is still wrong");
  expect(wait == 60, "lockout", "the fifth wrong PIN starts a 1 minute wait");
  expect(settings_lock_check("1357", 1030, &wait) == SETTINGS_LOCK_WAIT, "lockout",
    "the right PIN waits too");
  expect(wait == 30, "lockout", "30 seconds are left");
  struct settings_lock_state state;
  settings_lock_state(1030, &state);
  expect(state.failures == 5, "lockout", "a check during the wait is not counted");
  expect(settings_lock_check("0000", 1060, &wait) == SETTINGS_LOCK_WRONG, "lockout",
    "a wrong PIN after the wait counts");
  expect(wait == 120, "lockout", "the next wait is 2 minutes");
  expect(settings_lock_check("1357", 1180, &wait) == SETTINGS_LOCK_RIGHT, "lockout",
    "the right PIN works after the wait");
  settings_lock_state(1180, &state);
  expect(state.failures == 0 && state.wait_seconds == 0, "lockout", "the right PIN resets");
}

static void test_lockout_survives_restart(void) {
  settings_lock_set("1357");
  int wait = -1;
  for (int i = 0; i < 5; i++) settings_lock_check("0000", 5000, &wait);
  settings_lock_check("0000", 5060, &wait);
  settings_lock_load(lock_file, 10);
  struct settings_lock_state state;
  settings_lock_state(10, &state);
  expect(state.failures == 6, "restart", "the wrong PIN count is kept");
  expect(state.wait_seconds == 120, "restart", "a restart starts the wait again");
  expect(settings_lock_check("1357", 20, &wait) == SETTINGS_LOCK_WAIT, "restart",
    "pulling the plug does not skip the wait");
}

static void test_clear(void) {
  settings_lock_set("1357");
  int wait = -1;
  for (int i = 0; i < 5; i++) settings_lock_check("0000", 300, &wait);
  const unsigned before = settings_lock_generation();
  expect(settings_lock_clear() == 0, "clear", "the lock turns off");
  expect(settings_lock_generation() != before, "clear", "turning off moves the generation");
  expect(access(lock_file, F_OK) != 0, "clear", "the file is deleted");
  struct settings_lock_state state;
  settings_lock_state(300, &state);
  expect(!state.on && !state.failures && !state.wait_seconds, "clear", "nothing is left");
  expect(settings_lock_clear() == 0, "clear", "turning off twice is fine");
  settings_lock_set("1357");
  expect(settings_lock_check("1357", 300, &wait) == SETTINGS_LOCK_RIGHT, "clear",
    "a new PIN has no wait from before");
}

static void test_pin_id(void) {
  struct settings_lock_state first;
  struct settings_lock_state again;
  int wait = 0;
  settings_lock_clear();
  settings_lock_state(0, &first);
  expect(!first.pin_id[0], "pin id", "none with no PIN");
  settings_lock_set("4821");
  settings_lock_state(0, &first);
  expect(strlen(first.pin_id) == SETTINGS_LOCK_PIN_ID_HEX, "pin id", "a PIN has one");
  settings_lock_check("1111", 0, &wait);
  settings_lock_check("4821", 0, &wait);
  settings_lock_load(lock_file, 0);
  settings_lock_state(0, &again);
  expect(!strcmp(first.pin_id, again.pin_id), "pin id", "a wrong PIN and a restart keep it");
  char text[512];
  read_file(text, sizeof text);
  expect(!strstr(text, first.pin_id), "pin id", "it is no part of the salt or the hash");
  settings_lock_set("4821");
  settings_lock_state(0, &again);
  expect(strcmp(first.pin_id, again.pin_id) != 0, "pin id", "a new PIN has a new one");
  settings_lock_clear();
}

static void test_bad_file(void) {
  write_file("salt=zz\nhash=1234\nfailures=3\n");
  settings_lock_load(lock_file, 0);
  struct settings_lock_state state;
  settings_lock_state(0, &state);
  expect(!state.on, "bad file", "a damaged file means no lock");
  write_file("hash=0000000000000000000000000000000000000000000000000000000000000000\n");
  settings_lock_load(lock_file, 0);
  settings_lock_state(0, &state);
  expect(!state.on, "bad file", "a hash with no salt means no lock");
}

static void test_unreadable_file(void) {
  char kept[300];
  snprintf(kept, sizeof kept, "%s.kept", lock_file);
  settings_lock_set("2468");
  rename(lock_file, kept);
  expect(!symlink(lock_file, lock_file), "unreadable", "a file that does not open is there");
  settings_lock_load(lock_file, 0);
  struct settings_lock_state state;
  settings_lock_state(0, &state);
  expect(state.on, "unreadable", "the lock stays on");
  int wait = -1;
  for (int i = 0; i < 6; i++) {
    expect(settings_lock_check("2468", 0, &wait) == SETTINGS_LOCK_WRONG && !wait, "unreadable",
      "no PIN opens it, and no try is counted");
  }
  struct stat info;
  expect(!lstat(lock_file, &info) && S_ISLNK(info.st_mode), "unreadable",
    "no wrong PIN writes over the file");
  const unsigned before = settings_lock_generation();
  rename(kept, lock_file);
  expect(settings_lock_check("1111", 0, &wait) == SETTINGS_LOCK_WRONG, "unreadable",
    "a wrong PIN stays wrong once the file reads again");
  expect(settings_lock_generation() != before, "unreadable", "the generation moves");
  expect(settings_lock_check("2468", 0, &wait) == SETTINGS_LOCK_RIGHT, "unreadable",
    "the right PIN opens it without a restart");
  settings_lock_state(0, &state);
  expect(state.pin_id[0], "unreadable", "the PIN has its id again");
}

static void test_read_error(void) {
  unlink(lock_file);
  mkdir(lock_file, 0700);
  settings_lock_load(lock_file, 0);
  struct settings_lock_state state;
  settings_lock_state(0, &state);
  expect(state.on, "read error", "the lock stays on");
  expect(settings_lock_clear() == 0, "read error", "a reset of the PIN always turns it off");
  int wait = -1;
  settings_lock_state(0, &state);
  expect(!state.on && settings_lock_check("1111", 0, &wait) == SETTINGS_LOCK_OFF, "read error",
    "the lock is off until the next start");
  rmdir(lock_file);
  expect(settings_lock_set("1357") == 0, "read error", "a new PIN is saved");
  settings_lock_load(lock_file, 0);
  expect(settings_lock_check("1357", 0, &wait) == SETTINGS_LOCK_RIGHT, "read error",
    "the new PIN works after a restart");
}

static void test_read_only_folder(void) {
  char folder[256];
  char file[300];
  snprintf(folder, sizeof folder, "%s.folder", lock_file);
  snprintf(file, sizeof file, "%s/settings-lock", folder);
  mkdir(folder, 0700);
  settings_lock_load(file, 0);
  expect(settings_lock_set("1357") == 0, "read-only", "a PIN is saved in the folder");
  chmod(folder, 0500);
  int wait = -1;
  expect(settings_lock_check("0000", 0, &wait) == SETTINGS_LOCK_WRONG, "read-only",
    "a wrong PIN is still wrong when the count cannot be saved");
  struct settings_lock_state state;
  settings_lock_state(0, &state);
  expect(state.failures == 1, "read-only", "the wrong PIN still counts");
  expect(settings_lock_clear() == -1, "read-only", "turning off reports the failure");
  settings_lock_state(0, &state);
  expect(state.on, "read-only", "the lock stays on when the file cannot be deleted");
  chmod(folder, 0700);
  expect(settings_lock_clear() == 0, "read-only", "turning off works once the folder is writable");
  rmdir(folder);
  settings_lock_load(lock_file, 0);
}

static void read_file(char *out, size_t size) {
  FILE *file = fopen(lock_file, "r");
  const size_t got = file ? fread(out, 1, size - 1, file) : 0;
  out[got] = 0;
  if (file) fclose(file);
}

static void write_file(const char *text) {
  FILE *file = fopen(lock_file, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("settings_lock_test %s: %s\n", test, what);
}
