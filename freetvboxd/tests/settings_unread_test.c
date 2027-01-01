#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "durable_save.h"
#include "monotonic.h"
#include "settings.h"

static int failures;
static char folder[] = "/tmp/settings-unread-XXXXXX";
static char path[128];

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static void put(const char *file, const char *text) {
  FILE *out = fopen(file, "w");
  fputs(text, out);
  fclose(out);
}

static int has(const char *file, const char *words) {
  char text[8192] = "";
  FILE *in = fopen(file, "r");
  if (!in) return 0;
  text[fread(text, 1, sizeof text - 1, in)] = '\0';
  fclose(in);
  return strstr(text, words) != NULL;
}

static int is_unreadable(const char *file) {
  struct stat found;
  if (lstat(file, &found)) return 0;
  return S_ISLNK(found.st_mode) || !(found.st_mode & 0777);
}

static void make_unreadable(const char *file) {
  durable_save_flush();
  unlink(file);
  if (!getuid()) {
    if (symlink(file, file)) perror("symlink");
    return;
  }
  put(file, "menu_sounds=1\n");
  chmod(file, 0);
}

static const char *beside(const char *ending) {
  static char name[160];
  snprintf(name, sizeof name, "%s.%s", path, ending);
  return name;
}

static void test_missing_file(void) {
  settings_load(path);
  settings_set_menu_sounds(1);
  durable_save_flush();
  expect(has(path, "menu_sounds=1\n"), "no file yet: the first change makes it");
  expect(access(beside("unread"), F_OK), "no file yet: nothing is set aside");
}

static void test_unreadable_file_is_set_aside(void) {
  make_unreadable(path);
  settings_load(path);
  durable_save_flush();
  expect(is_unreadable(path), "unreadable: a start changes nothing");
  settings_set_menu_sounds(1);
  durable_save_flush();
  expect(is_unreadable(beside("unread")), "unreadable: the first change sets the old file aside");
  expect(has(path, "menu_sounds=1\n"), "unreadable: the change is saved");
  settings_set_menu_sounds(0);
  durable_save_flush();
  expect(has(path, "menu_sounds=0\n"), "unreadable: the next change is saved as well");
  expect(access(beside("unread2"), F_OK) && !is_unreadable(beside("unread2")), "unreadable: set aside once");
}

static void test_file_that_reads_again(void) {
  settings_set_games_menu(1);
  settings_set_menu_sounds(0);
  settings_set_screensaver(1);
  make_unreadable(path);
  settings_load(path);
  unlink(path);
  put(path, "menu_sounds=1\nscreensaver=0\ngames_menu=1\n");
  settings_set_games_menu(0);
  durable_save_flush();
  expect(has(path, "menu_sounds=1\n") && has(path, "screensaver=0\n"),
    "reads again: the settings of the file come back");
  expect(has(path, "games_menu=0\n") && !settings_games_menu(), "reads again: the change stays");
  expect(settings_menu_sounds() && !settings_screensaver(), "reads again: the box uses them");
}

static void test_new_file_that_fails(void) {
  make_unreadable(path);
  settings_load(path);
  mkdir(beside("new"), 0700);
  settings_set_menu_sounds(1);
  durable_save_flush();
  expect(is_unreadable(path), "new file fails: the old file keeps its name");
  rmdir(beside("new"));
  settings_set_menu_sounds(0);
  durable_save_flush();
  expect(has(path, "menu_sounds=0\n"), "new file fails: the next change is saved");
  expect(is_unreadable(beside("unread2")), "new file fails: the old file stays beside the new one");
  unlink(beside("unread2"));
}

static void *answer_later(void *argument) {
  const int file = open(path, O_WRONLY);
  *(volatile int *)argument = 1;
  sleep(3);
  static const char text[] = "screensaver=0\n";
  if (write(file, text, sizeof text - 1) < 0) perror("write");
  close(file);
  return NULL;
}

static void test_slow_file(void) {
  settings_set_screensaver(1);
  make_unreadable(path);
  settings_load(path);
  unlink(path);
  if (mkfifo(path, 0600)) perror("mkfifo");
  volatile int is_reading = 0;
  pthread_t drive;
  pthread_create(&drive, NULL, answer_later, (void *)&is_reading);
  settings_set_menu_sounds(1);
  while (!is_reading) usleep(1000);
  const int64_t before = monotonic_ms();
  settings_set_games_menu(0);
  expect(monotonic_ms() - before < 1500, "slow file: a change does not wait for the drive");
  pthread_join(drive, NULL);
  durable_save_flush();
  expect(has(path, "menu_sounds=1\n") && has(path, "games_menu=0\n") && has(path, "screensaver=0\n"),
    "slow file: both changes and the old settings are saved");
}

static void test_no_free_name(void) {
  make_unreadable(path);
  put(beside("unread2"), "two");
  put(beside("unread3"), "three");
  settings_load(path);
  settings_set_menu_sounds(1);
  durable_save_flush();
  expect(is_unreadable(path), "no free name: the unreadable file stays");
  expect(is_unreadable(beside("unread")) && has(beside("unread2"), "two") && has(beside("unread3"), "three"),
    "no free name: the older files stay");
}

int main(void) {
  if (!mkdtemp(folder)) return 1;
  snprintf(path, sizeof path, "%s/settings.conf", folder);
  test_missing_file();
  test_unreadable_file_is_set_aside();
  test_file_that_reads_again();
  test_new_file_that_fails();
  test_slow_file();
  test_no_free_name();
  for (int i = 0; i < 3; i++) unlink(beside((const char *[]){"unread", "unread2", "unread3"}[i]));
  unlink(path);
  rmdir(folder);
  if (failures) return 1;
  printf("settings unread tests passed\n");
  return 0;
}
