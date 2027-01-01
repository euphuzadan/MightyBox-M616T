#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>
#include "game_art_kit_fixture.h"
#include "game_art_pack.h"
#include "game_art_pack_files.h"
#include "monotonic.h"
#include "settings.h"
#include "updates.h"

#define CHROOT_INCOMING "/var/cache/freetvbox-game-art"
#define INCOMING ALPINE_ROOT CHROOT_INCOMING
#define OWN GAME_ART_PACK_DIRECTORY
#define OLD GAME_ART_PACK_ROOT "/game-art-0ld0ld00"
#define NEXT_TAG "game-art-ne87ne87"
#define NEXT GAME_ART_PACK_ROOT "/" NEXT_TAG
#define FIXED ALPINE_ROOT "/fixed-kit"
#define SEED REPAIR_ROOT "/seed"
#define RESERVE_BYTES (64LL * 1024 * 1024)
#define COMMAND_TEXT 700
#define PATH_TEXT 300
#define CUT_EXIT 77
#define CUT_LIMIT 40
#define LOG REPAIR_ROOT "/log"
#define LOG_BYTES 4096
#define TIMES_LIMIT 64

static int failures;
static volatile int online = 1;
static volatile int odd_descriptor;
static volatile int bad_on_host = -1;
static volatile int slow_host_us;
static volatile int files_fetched;
static volatile int descriptors_fetched;
static volatile int fetch_count[GAME_ART_PACK_FILE_COUNT];
static int64_t descriptor_at_ms[TIMES_LIMIT];
static volatile int busy;
static volatile int runs_last;
static volatile int last_calls;
static atomic_int hold_keeper;
static atomic_int keeper_held;
static int kept_output;
static long long free_bytes = 1LL << 40;
static int cut_at;
static int steps;

static void test_trial_keeps_the_older_pack(void);
static void test_waiting_pack_stays_after_a_restart(void);
static void test_file_that_never_passes_the_table(void);
static void test_file_that_is_always_bad_on_the_host(void);
static void test_bad_file_without_internet(void);
static void test_half_pack_without_internet(void);
static void test_late_reads_of_one_game_start(void);
static void test_short_disk_error(void);
static void test_long_disk_error(void);
static void test_tag_that_does_not_read_at_start(void);
static void test_all_files_bad_on_a_full_disk(void);
static void test_file_that_only_the_game_program_reads(void);
static void test_no_check_on_a_busy_box(void);
static void test_bad_file_beside_an_older_pack(void);
static void test_empty_tag(void);
static void test_lost_network_after_rejections(void);
static void test_mixed_orders(void);
static void test_power_cut_in_a_repair(void);
static void test_power_cut_in_a_new_tag(void);
static void mixed_order(unsigned seed);
static int run_cut(void (*work)(void), int step);
static void repair_two_files(void);
static void install_new_tag(void);
static int fixed_kit_usable(void);
static struct kit_download fixed_kit(void);
static void begin(void);
static void make_own(void);
static void make_older(const char *folder, const char *tag);
static void damage(const char *folder, int index);
static void cut_short(int index);
static void make_unreadable(int index);
static void make_readable(int index);
static int reads(int index);
static int whole(const char *folder, int index);
static int whole_files(const char *folder);
static int wait_for(int (*condition)(void), int seconds);
static int older_gone(void);
static int three_descriptors(void);
static int six_descriptors(void);
static int idle(void);
static void capture_output(void);
static void return_output(void);
static int failed_on_disk(void);
static int keeper_is_held(void);
static int pack_paints(void);
static void run_last(int last);
static const struct game_art_pack_checks checks = {idle, run_last};
static int all_whole(void);
static int fetched_total(int index);
static int exists(const char *path);
static void own_path(int index, char *out);
static void write_text(const char *path, const char *text);
static void shell(const char *command);
static void step(void);
static void run_apart(void (*scenario)(void), const char *name);
static void expect(int condition, const char *what);

int main(int count, char **arguments) {
  const struct {
    void (*run)(void);
    const char *name;
  } scenarios[] = {
    {test_trial_keeps_the_older_pack, "trial"},
    {test_waiting_pack_stays_after_a_restart, "waiting"},
    {test_file_that_never_passes_the_table, "table"},
    {test_file_that_is_always_bad_on_the_host, "host"},
    {test_bad_file_without_internet, "offline"},
    {test_half_pack_without_internet, "half"},
    {test_late_reads_of_one_game_start, "late"},
    {test_short_disk_error, "short-error"},
    {test_long_disk_error, "long-error"},
    {test_tag_that_does_not_read_at_start, "tag-error"},
    {test_all_files_bad_on_a_full_disk, "full-disk"},
    {test_file_that_only_the_game_program_reads, "game-file"},
    {test_no_check_on_a_busy_box, "busy"},
    {test_bad_file_beside_an_older_pack, "older-beside"},
    {test_empty_tag, "empty-tag"},
    {test_lost_network_after_rejections, "network"},
    {test_mixed_orders, "mixed"},
    {test_power_cut_in_a_repair, "cut-repair"},
    {test_power_cut_in_a_new_tag, "cut-new-tag"},
  };
  for (size_t i = 0; i < sizeof scenarios / sizeof *scenarios; i++) {
    if (count > 1 && strcmp(arguments[1], scenarios[i].name)) continue;
    run_apart(scenarios[i].run, scenarios[i].name);
  }
  shell("rm -rf " REPAIR_ROOT);
  printf(failures ? "game_art_repair_test: %d failures\n" : "game_art_repair_test: ok\n", failures);
  return failures != 0;
}

static void test_trial_keeps_the_older_pack(void) {
  make_own();
  make_older(OLD, "game-art-0ld0ld00");
  write_text(UPDATE_TRIAL, "1.0.16\n");
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  sleep(4);
  expect(exists(OLD "/kit.tag") && whole(OLD, 1), "the older pack stays while a trial is open");
  expect(reads(0) && !strcmp(game_art_pack_folder(), OWN), "the own pack paints in the trial");
  unlink(UPDATE_TRIAL);
  expect(wait_for(older_gone, 10), "the older pack goes after the trial");
  expect(reads(0) && reads(1), "the games stay painted");
}

static void test_waiting_pack_stays_after_a_restart(void) {
  make_own();
  make_older(OLD, "game-art-0ld0ld00");
  make_older(NEXT, NEXT_TAG);
  game_art_pack_start(&checks);
  sleep(3);
  expect(exists(OLD) && exists(NEXT), "nothing goes before the waiting update is known");
  game_art_pack_keep_waiting(NEXT_TAG);
  expect(wait_for(older_gone, 10), "the older pack goes");
  sleep(2);
  expect(exists(NEXT "/kit.tag"), "the waiting pack stays");
}

static void test_file_that_never_passes_the_table(void) {
  odd_descriptor = 1;
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  for (int i = 0; i < 600 && descriptors_fetched < 4; i++) {
    reads(0);
    usleep(100000);
  }
  expect(descriptors_fetched == 4, "the pack is asked for again");
  expect(files_fetched <= GAME_ART_PACK_FILE_COUNT + 3, "no other file is fetched again");
  expect(descriptor_at_ms[1] - descriptor_at_ms[0] >= KIT_RETRY_SECONDS * 1000,
    "a rejected pack waits before the next fetch");
  expect(descriptor_at_ms[2] - descriptor_at_ms[1] >= 2 * KIT_RETRY_SECONDS * 1000,
    "the second wait is twice as long");
  expect(descriptor_at_ms[3] - descriptor_at_ms[2] >= 4 * KIT_RETRY_SECONDS * 1000,
    "the third wait is four times as long");
  expect(reads(1) && reads(2), "the other files paint");
}

static void test_file_that_is_always_bad_on_the_host(void) {
  bad_on_host = 5;
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  expect(wait_for(three_descriptors, 20), "the pack is asked for again");
  expect(descriptor_at_ms[1] - descriptor_at_ms[0] >= KIT_RETRY_SECONDS * 1000,
    "a rejected file waits before the next fetch");
  expect(descriptor_at_ms[2] - descriptor_at_ms[1] >= 2 * KIT_RETRY_SECONDS * 1000,
    "the second wait is twice as long");
  expect(fetched_total(4) == 1, "the good files are fetched once");
  bad_on_host = -1;
  expect(wait_for(all_whole, 30) && reads(5), "a repaired host gives the whole pack");
}

static void test_bad_file_without_internet(void) {
  make_own();
  mkdir(OWN "/cut", 0755);
  write_text(OWN "/cut/cover", "cover");
  damage(OWN, 7);
  online = 0;
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  expect(!reads(7), "a damaged file is not used");
  sleep(2 * KIT_RETRY_SECONDS);
  expect(whole_files(OWN) == GAME_ART_PACK_FILE_COUNT - 1, "the good files stay");
  expect(game_art_pack_present() && reads(0) && reads(8), "the good files paint");
  expect(!strcmp(game_art_pack_folder(), OWN), "a game starts on the own folder");
  online = 1;
  expect(wait_for(all_whole, 40), "the bad file is replaced with internet");
  expect(files_fetched == 1 && fetched_total(7) == 1, "only the bad file is fetched");
  expect(exists(OWN "/cut/cover"), "the cut covers stay");
  sleep(2);
  expect(reads(7), "the new file paints");
}

static void test_half_pack_without_internet(void) {
  make_own();
  make_older(OLD, "game-art-0ld0ld00");
  char path[PATH_TEXT];
  for (int i = 1; i < GAME_ART_PACK_FILE_COUNT; i += 2) {
    own_path(i, path);
    unlink(path);
  }
  online = 0;
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  sleep(2);
  expect(reads(0) && reads(2), "the files that are there paint");
  expect(reads(1), "the older pack gives a missing file");
  expect(!reads(3), "a file that is in no pack is left out");
  online = 1;
  expect(wait_for(all_whole, 30), "the missing files arrive");
  expect(files_fetched == GAME_ART_PACK_FILE_COUNT / 2 - 1, "only the missing files are fetched");
  expect(wait_for(older_gone, 20), "then the older pack goes");
}

static void test_late_reads_of_one_game_start(void) {
  make_own();
  damage(OWN, 3);
  slow_host_us = 500000;
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  for (int i = 0; i < 100 && files_fetched < 1; i++) {
    reads(3);
    reads(4);
    reads(5);
    usleep(100000);
  }
  expect(files_fetched == 1, "the bad file is fetched");
  for (int i = 0; i < 6 * KIT_RETRY_SECONDS * 10; i++) {
    reads(3);
    expect(reads(4) && reads(5), "the other files paint all the time");
    usleep(100000);
  }
  expect(files_fetched == 1, "late reads start no second fetch");
  expect(reads(3), "the fresh file stays");
}

static void test_short_disk_error(void) {
  make_own();
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  for (int round = 0; round < 3; round++) {
    make_unreadable(2);
    expect(!reads(2), "an unreadable file is not used");
    sleep(2);
    expect(!reads(2) && reads(4), "the other files paint");
    make_readable(2);
    expect(reads(2), "the file paints as soon as it reads again");
    sleep(2);
  }
  expect(!files_fetched && !descriptors_fetched, "a short disk error starts no fetch");
}

static void test_long_disk_error(void) {
  make_own();
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  make_unreadable(2);
  reads(2);
  expect(wait_for(all_whole, 30), "a file that stays unreadable is replaced");
  expect(files_fetched == 1, "and only that file");
}

static void test_tag_that_does_not_read_at_start(void) {
  make_own();
  unlink(OWN "/kit.tag");
  expect(!symlink("/", OWN "/kit.tag"), "a link to a folder gives a read error");
  capture_output();
  hold_keeper = 1;
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  const int refused = wait_for(failed_on_disk, 60) && wait_for(keeper_is_held, 60);
  write_text(OWN "/kit.tag.new", GAME_ART_PACK_TAG "\n");
  expect(!renameat(AT_FDCWD, OWN "/kit.tag.new", AT_FDCWD, OWN "/kit.tag"), "the tag reads again");
  return_output();
  hold_keeper = 0;
  expect(refused, "a tag that does not read stops the install");
  expect(wait_for(pack_paints, 60), "the pack paints as soon as its tag reads again");
  sleep(KIT_RETRY_SECONDS + 2 * POLL_SECONDS);
  expect(!files_fetched && !descriptors_fetched, "nothing is fetched");
}

static void test_all_files_bad_on_a_full_disk(void) {
  make_own();
  for (int i = 0; i < GAME_ART_PACK_FILE_COUNT; i++) damage(OWN, i);
  free_bytes = RESERVE_BYTES + GAME_ART_PACK_FILE_BYTES_LIMIT + 1;
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  reads(0);
  expect(wait_for(all_whole, 40), "each file is replaced one by one");
  expect(files_fetched == GAME_ART_PACK_FILE_COUNT, "each file is fetched once");
}

static void test_file_that_only_the_game_program_reads(void) {
  make_own();
  const int first = game_art_pack_index("sprites-snake-1080.jpg");
  const int second = game_art_pack_index("fields-ground-snow.jpg");
  damage(OWN, first);
  damage(OWN, second);
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  expect(wait_for(all_whole, 40), "files that only the game program reads are replaced");
  expect(files_fetched == 2 && fetched_total(first) == 1 && fetched_total(second) == 1,
    "and only those files, in one fetch");
  expect(descriptors_fetched == 1, "one round is enough for two bad files");
}

static void test_no_check_on_a_busy_box(void) {
  make_own();
  make_older(OLD, "game-art-0ld0ld00");
  damage(OWN, game_art_pack_index("sprites-snake-1080.jpg"));
  busy = 1;
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  sleep(2 * KIT_RETRY_SECONDS + 2);
  expect(!last_calls && !descriptors_fetched && exists(OLD), "a busy box checks nothing");
  busy = 0;
  expect(wait_for(all_whole, 40), "the check runs when the box is idle");
  expect(wait_for(older_gone, 20), "then the older pack goes");
  sleep(1);
  expect(last_calls && !runs_last, "the low priority ends with the check");
}

static void test_bad_file_beside_an_older_pack(void) {
  make_own();
  make_older(OLD, "game-art-0ld0ld00");
  write_text(UPDATE_TRIAL, "1.0.16\n");
  damage(OWN, 3);
  online = 0;
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  expect(!reads(3), "the bad file is not used");
  sleep(2);
  expect(!strcmp(game_art_pack_folder(), OWN), "a game starts on the own pack");
  unlink(UPDATE_TRIAL);
  online = 1;
  expect(wait_for(all_whole, 40) && wait_for(older_gone, 20),
    "the older pack goes after the repair");
}

static void test_empty_tag(void) {
  make_own();
  write_text(OWN "/kit.tag", "");
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  for (int i = 0; i < 200 && !reads(0); i++) usleep(100000);
  expect(reads(0) && reads(1), "the pack paints again");
  expect(!files_fetched, "no file is fetched when all files are good");
}

static void test_lost_network_after_rejections(void) {
  bad_on_host = 5;
  game_art_pack_start(&checks);
  game_art_pack_keep_waiting("");
  expect(wait_for(three_descriptors, 60), "three rejections");
  online = 0;
  expect(wait_for(six_descriptors, 60), "the pack is asked for with no network");
  expect(descriptor_at_ms[5] - descriptor_at_ms[4] < 2 * KIT_RETRY_SECONDS * 1000,
    "a lost network has the short wait");
}

static void test_mixed_orders(void) {
  for (unsigned seed = 1; seed <= 4; seed++) {
    begin();
    fflush(stdout);
    const pid_t child = fork();
    if (!child) {
      failures = 0;
      mixed_order(seed);
      fflush(stdout);
      _exit(failures > 0);
    }
    int status = 0;
    waitpid(child, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status)) {
      failures++;
      printf("FAIL mixed order with seed %u\n", seed);
    }
  }
}

static void mixed_order(unsigned seed) {
  srand(seed);
  int unreadable = 0;
  make_own();
  make_older(OLD, "game-art-0ld0ld00");
  game_art_pack_start(&checks);
  for (int i = 0; i < 60; i++) {
    const int choice = rand() % 10;
    if (choice == 0) cut_short(10 + rand() % 3);
    if (choice == 1) online = !online;
    if (choice == 2 && !unreadable) make_unreadable(20);
    if (choice == 3 && unreadable) make_readable(20);
    if (choice == 2) unreadable = 1;
    if (choice == 3) unreadable = 0;
    if (choice == 4) write_text(UPDATE_TRIAL, "1.0.16\n");
    if (choice == 5) unlink(UPDATE_TRIAL);
    if (choice == 6) game_art_pack_keep_waiting("");
    if (choice == 7) bad_on_host = bad_on_host < 0 ? 11 : -1;
    if (choice == 8) reads(10 + rand() % 3);
    if (choice == 9) busy = !busy;
    const int trial = exists(UPDATE_TRIAL);
    expect(reads(0) && reads(30), "a good file always paints");
    if (trial) expect(exists(OWN "/kit.tag"), "the own pack stays");
    usleep(150000);
  }
  unlink(UPDATE_TRIAL);
  if (unreadable) make_readable(20);
  online = 1;
  busy = 0;
  bad_on_host = -1;
  game_art_pack_keep_waiting("");
  for (int i = 0; i < 200 && !all_whole(); i++) {
    for (int file = 10; file < 13; file++) reads(file);
    usleep(300000);
  }
  expect(all_whole(), "the pack is whole at the end");
  expect(fetched_total(0) == 0 && fetched_total(30) == 0, "no good file is fetched");
}

static void test_power_cut_in_a_repair(void) {
  int step_count = 1;
  for (; step_count <= CUT_LIMIT; step_count++) {
    begin();
    make_own();
    damage(OWN, 3);
    damage(OWN, 9);
    const int finished = !run_cut(repair_two_files, step_count);
    expect(exists(OWN "/kit.tag") && whole_files(OWN) >= GAME_ART_PACK_FILE_COUNT - 2,
      "each good file is there after a power cut in a repair");
    if (finished) break;
    expect(!run_cut(repair_two_files, 0) && all_whole(), "the next start ends the repair");
  }
  expect(step_count > 6 && step_count <= CUT_LIMIT, "each step of a repair was cut");
}

static void test_power_cut_in_a_new_tag(void) {
  int step_count = 1;
  for (; step_count <= CUT_LIMIT; step_count++) {
    begin();
    make_own();
    shell("mv " OWN " " FIXED " && cp -R " GAME_ART_PACK_HOST_DIRECTORY " " SEED);
    damage(SEED, 3);
    damage(SEED, 9);
    write_text(FIXED "/kit.tag", "game-art-0ld0ld00\n");
    damage(FIXED, 3);
    damage(FIXED, 9);
    const int finished = !run_cut(install_new_tag, step_count);
    expect(fixed_kit_usable(), "a kit is usable after a power cut in an install");
    if (finished) break;
  }
  expect(step_count > 8 && step_count <= CUT_LIMIT, "each step of an install was cut");
  expect(whole_files(FIXED) == GAME_ART_PACK_FILE_COUNT, "the new kit is whole");
}

static int run_cut(void (*work)(void), int step) {
  fflush(stdout);
  const pid_t child = fork();
  if (!child) {
    cut_at = step;
    work();
    _exit(0);
  }
  int status = 0;
  waitpid(child, &status, 0);
  if (!WIFEXITED(status) || (WEXITSTATUS(status) && WEXITSTATUS(status) != CUT_EXIT)) {
    expect(0, "the cut process ends as planned");
  }
  return WIFEXITED(status) && WEXITSTATUS(status) == CUT_EXIT;
}

static void repair_two_files(void) {
  struct kit_download own = KIT_DOWNLOAD(&game_art_kit_spec, OWN, CHROOT_INCOMING, "TEST ART");
  kit_start(&own);
  kit_install_now(&own);
}

static void install_new_tag(void) {
  struct kit_download kit = fixed_kit();
  kit_start(&kit);
  kit_install_now(&kit);
}

static int fixed_kit_usable(void) {
  struct kit_download kit = fixed_kit();
  kit_start(&kit);
  return kit_usable(&kit);
}

static struct kit_download fixed_kit(void) {
  struct kit_download kit = KIT_DOWNLOAD(&game_art_kit_spec, FIXED, CHROOT_INCOMING, "TEST KIT");
  kit.seed_directory = SEED;
  return kit;
}

static void begin(void) {
  shell("rm -rf " REPAIR_ROOT " && mkdir -p " GAME_ART_PACK_ROOT " " ALPINE_ROOT "/var/cache");
}

static void make_own(void) {
  shell("mkdir -p " OWN " && cp " GAME_ART_PACK_HOST_DIRECTORY "/* " OWN "/");
  write_text(OWN "/kit.tag", GAME_ART_PACK_TAG "\n");
}

static void make_older(const char *folder, const char *tag) {
  char command[COMMAND_TEXT];
  snprintf(command, sizeof command, "mkdir -p %s && cp " GAME_ART_PACK_HOST_DIRECTORY "/%s %s/",
    folder, game_art_pack_files[1].name, folder);
  shell(command);
  snprintf(command, sizeof command, "%s/kit.tag", folder);
  write_text(command, tag);
}

static void damage(const char *folder, int index) {
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/%s", folder, game_art_pack_files[index].name);
  FILE *file = fopen(path, "r+");
  if (!file) return;
  fputs("damaged", file);
  fclose(file);
}

static void cut_short(int index) {
  char path[PATH_TEXT];
  own_path(index, path);
  write_text(path, "damaged");
}

static void make_unreadable(int index) {
  char path[PATH_TEXT];
  char kept[PATH_TEXT + 8];
  own_path(index, path);
  snprintf(kept, sizeof kept, "%s.kept", path);
  renameat(AT_FDCWD, path, AT_FDCWD, kept);
  expect(!symlink("/", path), "a link to a folder gives a read error");
}

static void make_readable(int index) {
  char path[PATH_TEXT];
  char kept[PATH_TEXT + 8];
  own_path(index, path);
  snprintf(kept, sizeof kept, "%s.kept", path);
  renameat(AT_FDCWD, kept, AT_FDCWD, path);
}

static int reads(int index) {
  size_t size = 0;
  unsigned char *bytes = game_art_pack_read_file(game_art_pack_files[index].name, &size);
  const int found = bytes && size == (size_t)game_art_pack_files[index].bytes;
  free(bytes);
  return found;
}

static int whole(const char *folder, int index) {
  size_t size = 0;
  unsigned char *bytes = game_art_pack_read(folder, game_art_pack_files[index].name, 1, &size);
  free(bytes);
  return bytes != NULL;
}

static int whole_files(const char *folder) {
  int count = 0;
  for (int i = 0; i < GAME_ART_PACK_FILE_COUNT; i++) count += whole(folder, i);
  return count;
}

static int wait_for(int (*condition)(void), int seconds) {
  for (int i = 0; i < seconds * 10; i++) {
    if (condition()) return 1;
    usleep(100000);
  }
  return condition();
}

static int older_gone(void) {
  return !exists(OLD);
}

static int three_descriptors(void) {
  return descriptors_fetched >= 3;
}

static int six_descriptors(void) {
  return descriptors_fetched >= 6;
}

static int all_whole(void) {
  return whole_files(OWN) == GAME_ART_PACK_FILE_COUNT && exists(OWN "/kit.tag");
}

static int fetched_total(int index) {
  return fetch_count[index];
}

static int exists(const char *path) {
  return !access(path, F_OK);
}

static void own_path(int index, char *out) {
  snprintf(out, PATH_TEXT, OWN "/%s", game_art_pack_files[index].name);
}

static void write_text(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}

static void shell(const char *command) {
  expect(!system(command), command);
}

static void step(void) {
  if (cut_at && ++steps == cut_at) _exit(CUT_EXIT);
}

static void run_apart(void (*scenario)(void), const char *name) {
  begin();
  fflush(stdout);
  const pid_t child = fork();
  if (!child) {
    failures = 0;
    scenario();
    fflush(stdout);
    _exit(failures > 100 ? 100 : failures);
  }
  int status = 0;
  waitpid(child, &status, 0);
  const int failed = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
  printf("game_art_repair_test %s: %s\n", name, failed ? "FAILED" : "ok");
  failures += failed;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

int test_rename(const char *from, const char *to) {
  step();
  const int failed = renameat(AT_FDCWD, from, AT_FDCWD, to);
  const int reason = errno;
  step();
  errno = reason;
  return failed;
}

int disk_flush(const char *path) {
  (void)path;
  step();
  return 0;
}

int statvfs(const char *path, struct statvfs *out) {
  (void)path;
  memset(out, 0, sizeof *out);
  out->f_frsize = 1024;
  out->f_bavail = (fsblkcnt_t)(free_bytes / 1024);
  return 0;
}

static int idle(void) {
  if (hold_keeper) keeper_held = 1;
  while (hold_keeper) usleep(10000);
  return !busy;
}

static void capture_output(void) {
  fflush(stdout);
  kept_output = dup(STDOUT_FILENO);
  const int file = open(LOG, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  expect(file >= 0 && dup2(file, STDOUT_FILENO) >= 0, "the output goes to the log");
  close(file);
}

static void return_output(void) {
  fflush(stdout);
  dup2(kept_output, STDOUT_FILENO);
  close(kept_output);
  shell("cat " LOG);
}

static int failed_on_disk(void) {
  char text[LOG_BYTES] = "";
  fflush(stdout);
  FILE *file = fopen(LOG, "r");
  if (!file) return 0;
  const size_t used = fread(text, 1, sizeof text - 1, file);
  fclose(file);
  text[used] = 0;
  return strstr(text, "FAILED disk") != NULL;
}

static int keeper_is_held(void) {
  return keeper_held;
}

static int pack_paints(void) {
  return reads(0) && reads(1);
}

static void run_last(int last) {
  runs_last = last;
  last_calls++;
}

int settings_game_simple(void) {
  return 0;
}

int updates_clock_synced(void) {
  return 1;
}

int updates_read_kit_key(uint8_t key[ED25519_PUBLIC_KEY_BYTES]) {
  update_parse_hex(fixture_public_key, key, ED25519_PUBLIC_KEY_BYTES);
  return 0;
}

int updates_fetch_release_file(const char *chroot_directory, const char *tag, const char *name,
  long limit) {
  (void)tag;
  (void)limit;
  step();
  char path[PATH_TEXT];
  snprintf(path, sizeof path, ALPINE_ROOT "%s/%s", chroot_directory, name);
  if (!strcmp(name, "game-art.json")) {
    if (descriptors_fetched < TIMES_LIMIT) descriptor_at_ms[descriptors_fetched] = monotonic_ms();
    descriptors_fetched++;
  }
  if (!online) return -1;
  if (!strcmp(name, "game-art.json")) {
    write_text(path, odd_descriptor ? fixture_game_art_odd_kit : fixture_game_art_kit);
    return 0;
  }
  if (!strcmp(name, "game-art.sig")) {
    write_text(path, odd_descriptor ? fixture_game_art_odd_kit_signature
      : fixture_game_art_kit_signature);
    return 0;
  }
  if (slow_host_us) usleep((useconds_t)slow_host_us);
  const int index = game_art_pack_index(name);
  files_fetched++;
  fetch_count[index]++;
  if (index == bad_on_host || (odd_descriptor && !index)) {
    write_text(path, "odd\n");
    return 0;
  }
  char command[COMMAND_TEXT];
  snprintf(command, sizeof command, "cp " GAME_ART_PACK_HOST_DIRECTORY "/%s %s", name, path);
  return system(command) ? -1 : 0;
}
