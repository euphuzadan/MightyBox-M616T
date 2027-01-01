#include "game_art_pack.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "disk_flush.h"
#include "folder_reader.h"
#include "game_art_pack_files.h"
#include "large_file.h"
#include "monotonic.h"
#include "settings.h"

#define CHROOT_INCOMING "/var/cache/freetvbox-game-art"
#define NEXT_INCOMING "/var/cache/freetvbox-game-art-next"
#ifndef POLL_SECONDS
#define POLL_SECONDS 60
#endif
#ifndef CHECK_REST_MICROSECONDS
#define CHECK_REST_MICROSECONDS 50000
#endif
#ifndef UNREADABLE_LIMIT_SECONDS
#define UNREADABLE_LIMIT_SECONDS (3 * 60)
#endif
#ifndef UPDATE_TRIAL
#define UPDATE_TRIAL "/root/freetvbox/update/trial"
#endif
#ifdef __APPLE__
#define pthread_condattr_setclock(attributes, clock) 0
#define WAKE_CLOCK CLOCK_REALTIME
#else
#define WAKE_CLOCK CLOCK_MONOTONIC
#endif
#define TAG_TEXT 64
#define PATH_TEXT 256

static struct kit_download pack = KIT_DOWNLOAD(&game_art_kit_spec, GAME_ART_PACK_DIRECTORY,
  CHROOT_INCOMING, "GAME ART");
static pthread_mutex_t pack_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t keeper_wake;
static struct game_art_pack_checks checks;
static int verified[GAME_ART_PACK_FILE_COUNT];
static int suspect[GAME_ART_PACK_FILE_COUNT];
static int64_t unreadable_since_ms[GAME_ART_PACK_FILE_COUNT];
static int own_usable;
static int own_was_ready;
static int wake_pending;
static int others_removed;
static int waiting_known;
static int previous_handed_out;
static char next_tag[TAG_TEXT];
static char previous_pack[PATH_TEXT];

static void *keep_pack(void *argument);
static void start_wake(void);
static void wait_for_wake(void);
static void wake_keeper(void);
static void keep_pack_current(void);
static void check_suspects(void);
static int suspect_damaged(int index);
static int unreadable_too_long(int index);
static void clear_suspect(int index);
static int file_verified(int index);
static void mark_verified(int index);
static void mark_suspect(int index);
static int file_suspect(int index);
static int any_suspect(void);
static unsigned char *read_own(int index, size_t *size);
static unsigned char *read_from_previous(const char *name, size_t *size);
static int own_pack_whole(void);
static int own_pack_usable(void);
static int own_pack_for_games(void);
static int previous_pack_present(void);
static void find_previous_pack(void);
static void retire_other_packs(void);
static int others_may_go(void);
static int trial_open(void);
static void check_own_files(void);
static int next_unchecked(int index);
static int own_files_checked(void);
static void remove_other_packs(void);
static int pack_kept(const char *tag);
static int pack_folder_ready(const char *directory, const char *tag);

void game_art_pack_start(const struct game_art_pack_checks *when) {
  checks = *when;
  start_wake();
  mkdir(GAME_ART_PACK_ROOT, 0755);
  kit_start(&pack);
  own_usable = pack_folder_ready(GAME_ART_PACK_DIRECTORY, GAME_ART_PACK_TAG);
  find_previous_pack();
  pthread_t thread;
  if (pthread_create(&thread, NULL, keep_pack, NULL) == 0) pthread_detach(thread);
}

int game_art_pack_ready(void) {
  return !settings_game_simple() && game_art_pack_present();
}

int game_art_pack_present(void) {
  return own_pack_usable() || previous_pack_present();
}

const char *game_art_pack_folder(void) {
  if (own_pack_for_games()) return GAME_ART_PACK_DIRECTORY;
  pthread_mutex_lock(&pack_lock);
  const int previous = previous_pack[0] && !others_removed;
  previous_handed_out |= previous;
  pthread_mutex_unlock(&pack_lock);
  return previous ? previous_pack : GAME_ART_PACK_DIRECTORY;
}

unsigned char *game_art_pack_read_file(const char *name, size_t *size) {
  const int index = game_art_pack_index(name);
  if (index < 0) return NULL;
  unsigned char *bytes = own_pack_usable() ? read_own(index, size) : NULL;
  if (bytes) return bytes;
  return previous_pack_present() ? read_from_previous(name, size) : NULL;
}

static unsigned char *read_own(int index, size_t *size) {
  const char *name = game_art_pack_files[index].name;
  const int ready = kit_state(&pack) == KIT_READY;
  unsigned char *bytes = NULL;
  const enum game_art_pack_read result = game_art_pack_try_read(GAME_ART_PACK_DIRECTORY, name,
    !file_verified(index), &bytes, size);
  if (result == GAME_ART_PACK_READ_GOOD) {
    mark_verified(index);
    return bytes;
  }
  printf("FREETVBOXD GAME ART %s=%s\n",
    result == GAME_ART_PACK_READ_DAMAGED ? "FILE_REJECTED" : "FILE_UNREADABLE", name);
  if (!ready) return NULL;
  mark_suspect(index);
  wake_keeper();
  return NULL;
}

static unsigned char *read_from_previous(const char *name, size_t *size) {
  unsigned char *bytes = game_art_pack_read(previous_pack, name, 1, size);
  if (!bytes) printf("FREETVBOXD GAME ART NOT_IN_PREVIOUS=%s\n", name);
  return bytes;
}

static int own_pack_whole(void) {
  return kit_state(&pack) == KIT_READY && !any_suspect();
}

static int own_pack_usable(void) {
  const int ready = kit_state(&pack) == KIT_READY;
  pthread_mutex_lock(&pack_lock);
  own_usable |= ready;
  own_was_ready |= ready;
  const int usable = own_usable;
  pthread_mutex_unlock(&pack_lock);
  return usable;
}

static int own_pack_for_games(void) {
  own_pack_usable();
  pthread_mutex_lock(&pack_lock);
  const int for_games = own_was_ready;
  pthread_mutex_unlock(&pack_lock);
  return for_games;
}

static int previous_pack_present(void) {
  pthread_mutex_lock(&pack_lock);
  const int present = previous_pack[0] && !others_removed;
  pthread_mutex_unlock(&pack_lock);
  return present;
}

static void *keep_pack(void *argument) {
  (void)argument;
  for (;;) {
    keep_pack_current();
    wait_for_wake();
    check_own_files();
    retire_other_packs();
  }
  return NULL;
}

static void start_wake(void) {
  pthread_condattr_t attributes;
  pthread_condattr_init(&attributes);
  (void)pthread_condattr_setclock(&attributes, CLOCK_MONOTONIC);
  pthread_cond_init(&keeper_wake, &attributes);
  pthread_condattr_destroy(&attributes);
}

static void wait_for_wake(void) {
  struct timespec until;
  clock_gettime(WAKE_CLOCK, &until);
  until.tv_sec += POLL_SECONDS;
  pthread_mutex_lock(&pack_lock);
  while (!wake_pending) {
    if (pthread_cond_timedwait(&keeper_wake, &pack_lock, &until)) break;
  }
  wake_pending = 0;
  pthread_mutex_unlock(&pack_lock);
}

static void wake_keeper(void) {
  pthread_mutex_lock(&pack_lock);
  wake_pending = 1;
  pthread_cond_signal(&keeper_wake);
  pthread_mutex_unlock(&pack_lock);
}

static void keep_pack_current(void) {
  if (own_pack_usable()) check_suspects();
  kit_request(&pack);
}

static void check_suspects(void) {
  if (kit_state(&pack) != KIT_READY || !any_suspect()) return;
  int damaged = 0;
  for (int i = 0; i < GAME_ART_PACK_FILE_COUNT; i++) {
    if (file_suspect(i)) damaged |= suspect_damaged(i);
  }
  if (damaged) kit_reject_installed(&pack);
  else if (!any_suspect()) kit_accept_installed(&pack);
}

static int suspect_damaged(int index) {
  unsigned char *bytes = NULL;
  size_t size = 0;
  const enum game_art_pack_read result = game_art_pack_try_read(GAME_ART_PACK_DIRECTORY,
    game_art_pack_files[index].name, 1, &bytes, &size);
  free(bytes);
  if (result == GAME_ART_PACK_READ_GOOD) clear_suspect(index);
  if (result == GAME_ART_PACK_READ_FAILED) return unreadable_too_long(index);
  return result == GAME_ART_PACK_READ_DAMAGED;
}

static int unreadable_too_long(int index) {
  const int64_t now = monotonic_ms();
  if (!unreadable_since_ms[index]) unreadable_since_ms[index] = now;
  return now - unreadable_since_ms[index] >= UNREADABLE_LIMIT_SECONDS * 1000LL;
}

static void clear_suspect(int index) {
  unreadable_since_ms[index] = 0;
  pthread_mutex_lock(&pack_lock);
  suspect[index] = 0;
  verified[index] = 1;
  pthread_mutex_unlock(&pack_lock);
}

static int file_verified(int index) {
  pthread_mutex_lock(&pack_lock);
  const int known = verified[index];
  pthread_mutex_unlock(&pack_lock);
  return known;
}

static void mark_verified(int index) {
  pthread_mutex_lock(&pack_lock);
  verified[index] = 1;
  pthread_mutex_unlock(&pack_lock);
}

static void mark_suspect(int index) {
  pthread_mutex_lock(&pack_lock);
  suspect[index] = 1;
  verified[index] = 0;
  pthread_mutex_unlock(&pack_lock);
}

static int file_suspect(int index) {
  pthread_mutex_lock(&pack_lock);
  const int found = suspect[index];
  pthread_mutex_unlock(&pack_lock);
  return found;
}

static int any_suspect(void) {
  int found = 0;
  pthread_mutex_lock(&pack_lock);
  for (int i = 0; i < GAME_ART_PACK_FILE_COUNT; i++) found |= suspect[i];
  pthread_mutex_unlock(&pack_lock);
  return found;
}

static void find_previous_pack(void) {
  struct folder_reader *folder = folder_open(GAME_ART_PACK_ROOT);
  if (!folder) return;
  int64_t newest = 0;
  struct folder_entry entry;
  while (folder_next(folder, &entry) > 0) {
    char path[PATH_TEXT];
    const int length = snprintf(path, sizeof path, "%s/%s", GAME_ART_PACK_ROOT, entry.name);
    if (length >= (int)sizeof path || !strcmp(entry.name, GAME_ART_PACK_TAG)) continue;
    if (!pack_folder_ready(path, entry.name)) continue;
    const int64_t modified = large_file_modified(path);
    if (previous_pack[0] && modified <= newest) continue;
    newest = modified;
    strcpy(previous_pack, path);
  }
  folder_close(folder);
  if (!previous_pack[0]) return;
  pack.seed_directory = previous_pack;
  printf("FREETVBOXD GAME ART PREVIOUS=%s\n", previous_pack);
}

static void retire_other_packs(void) {
  if (!others_may_go() || !own_files_checked() || !others_may_go()) return;
  if (disk_flush(GAME_ART_PACK_DIRECTORY)) return;
  pthread_mutex_lock(&pack_lock);
  others_removed = !previous_handed_out;
  const int removing = others_removed;
  pthread_mutex_unlock(&pack_lock);
  if (removing) remove_other_packs();
}

static int others_may_go(void) {
  if (!own_pack_whole() || trial_open()) return 0;
  pthread_mutex_lock(&pack_lock);
  const int may_go = waiting_known && !others_removed && !previous_handed_out;
  pthread_mutex_unlock(&pack_lock);
  return may_go;
}

static int trial_open(void) {
  return !access(UPDATE_TRIAL, F_OK) || errno != ENOENT;
}

static void check_own_files(void) {
  int index = next_unchecked(0);
  if (index == GAME_ART_PACK_FILE_COUNT || !checks.may_run()) return;
  checks.run_last(1);
  while (index < GAME_ART_PACK_FILE_COUNT && kit_state(&pack) == KIT_READY && checks.may_run()) {
    size_t size = 0;
    free(read_own(index, &size));
    usleep(CHECK_REST_MICROSECONDS);
    index = next_unchecked(index + 1);
  }
  checks.run_last(0);
  if (own_files_checked()) printf("FREETVBOXD GAME ART CHECKED\n");
}

static int next_unchecked(int index) {
  while (index < GAME_ART_PACK_FILE_COUNT && (file_verified(index) || file_suspect(index))) index++;
  return index;
}

static int own_files_checked(void) {
  for (int i = 0; i < GAME_ART_PACK_FILE_COUNT; i++) if (!file_verified(i)) return 0;
  return 1;
}

static void remove_other_packs(void) {
  struct folder_reader *folder = folder_open(GAME_ART_PACK_ROOT);
  if (!folder) return;
  struct folder_entry entry;
  while (folder_next(folder, &entry) > 0) {
    if (pack_kept(entry.name)) continue;
    char path[PATH_TEXT];
    snprintf(path, sizeof path, "%s/%s", GAME_ART_PACK_ROOT, entry.name);
    kit_remove_tree(path);
  }
  folder_close(folder);
}

static int pack_kept(const char *tag) {
  if (!strcmp(tag, ".") || !strcmp(tag, "..") || !strcmp(tag, GAME_ART_PACK_TAG)) return 1;
  pthread_mutex_lock(&pack_lock);
  const int next = !strcmp(tag, next_tag);
  pthread_mutex_unlock(&pack_lock);
  return next;
}

void game_art_pack_keep_waiting(const char *tag) {
  pthread_mutex_lock(&pack_lock);
  snprintf(next_tag, sizeof next_tag, "%s", tag);
  waiting_known = 1;
  pthread_mutex_unlock(&pack_lock);
}

int game_art_pack_prefetch(const char *tag) {
  if (!tag[0] || !strcmp(tag, GAME_ART_PACK_TAG)) return 0;
  game_art_pack_keep_waiting(tag);
  char directory[PATH_TEXT];
  snprintf(directory, sizeof directory, "%s/%s", GAME_ART_PACK_ROOT, tag);
  if (pack_folder_ready(directory, tag)) return 0;
  const struct kit_spec spec = {"freetvbox-game-art", tag, "game-art.json", "game-art.sig", NULL,
    0, GAME_ART_PACK_FILE_BYTES_LIMIT, 1};
  struct kit_download next = KIT_DOWNLOAD(&spec, directory, NEXT_INCOMING, "GAME ART NEXT");
  next.seed_directory = own_pack_usable() || !previous_pack_present() ? GAME_ART_PACK_DIRECTORY
    : previous_pack;
  return kit_install_now(&next);
}

static int pack_folder_ready(const char *directory, const char *tag) {
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/kit.tag", directory);
  char found[64] = "";
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  if (!fgets(found, sizeof found, file)) found[0] = 0;
  fclose(file);
  found[strcspn(found, "\r\n")] = 0;
  return !strcmp(found, tag);
}
