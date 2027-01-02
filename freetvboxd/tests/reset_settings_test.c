#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sys/mount.h>
#endif
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "developer_access.h"
#include "folder_reader.h"
#include "pairing.h"
#include "reset_settings.h"
#include "tvheadend_logins_rules.h"

#define POWER_LOST 42
#define PATH_BYTES 600
#define VERSION "1.2.3"
#define OLD_PASSWORD "old-password-of-a-paired-computer"
#define COMPUTER_KEY "ssh-ed25519 " \
  "AAAAC3NzaC1lZDI1NTE5AAAAIEgtKG8vw9p6TVOMPZx7Fsh9C02vbS3Ey4LF5xxa/maq freetvbox-installer"
#define DEVELOPER_KEY "ssh-ed25519 " \
  "AAAAC3NzaC1lZDI1NTE5AAAAIEyC0QsIwjRh/CkBeSI4UZFXGDt7plmbdDMIsv4rHCSm laptop"

int unlinkat_with_faults(int folder, const char *name, int flags);
int openat_with_faults(int folder, const char *name, int flags, ...);
ssize_t write_with_faults(int fd, const void *bytes, size_t size);
int fsync_with_faults(int fd);
int renameat_with_faults(int folder, const char *name, int new_folder, const char *new_name);
int mkdirat_with_faults(int folder, const char *name, mode_t mode);
int folder_next_with_faults(struct folder_reader *folder, struct folder_entry *entry);
#define unlinkat unlinkat_with_faults
#define openat openat_with_faults
#define write write_with_faults
#define fsync fsync_with_faults
#define renameat renameat_with_faults
#define mkdirat mkdirat_with_faults
#define folder_next folder_next_with_faults
#ifndef __linux__
int fstat_with_disks(int fd, struct stat *facts);
#define fstat fstat_with_disks
#endif
#include "reset_settings.c"
#undef unlinkat
#undef openat
#undef write
#undef fsync
#undef renameat
#undef mkdirat
#undef folder_next
#undef fstat

static int failures;
static int removals_left = -1;
static int changes_left = -1;
static const char *stuck_name;
static int entries_before_error = -1;
static char box[PATH_BYTES / 2];
static pid_t ended[8];
static int ended_count;

static void test_nothing_without_a_request(void);
static void test_clears_and_keeps(void);
static void test_late_saves_are_cleared(void);
static void test_power_loss_at_every_step(void);
static void test_power_loss_at_every_change_of_a_request(void);
static void test_power_loss_at_every_change_of_a_revoke(void);
static void test_power_loss_at_every_change_of_the_start(void);
static void test_half_written_files_are_cleared(void);
static void test_failed_removal_is_tried_again(void);
static void test_folder_with_a_read_error_is_tried_again(void);
static void test_gives_up_after_three_attempts(void);
static void test_power_loss_counts_as_an_attempt(void);
static void test_marker_that_stays_clears_once(void);
static void test_linked_parent_is_replaced(void);
static void test_another_version_drops_it(void);
static void test_unreadable_marker_is_dropped(void);
static void test_linked_folder_stays_untouched(void);
static void test_linked_child_stays_untouched(void);
static void test_other_disk_stays_untouched(void);
static void test_failure_names_the_cause(void);
static void test_admin_password_is_replaced(void);
static void test_game_files_stay(void);
static void test_linked_games_folder_stays(void);
static void test_request_needs_the_disk(void);
static void test_computers_lose_access_at_once(void);
static void test_web_app_loses_access_at_once(void);
static void test_sessions_end(void);
static int finish_with_power_loss_after(int removals);
static int with_power_loss_before_change(int change, int (*run)(void));
static int request_reset(void);
static int revoke_access(void);
static int finish_reset(void);
static void check_admin_password(const char *test);
static void count_change(void);
static void check_cleared_and_kept(const char *test);
static void fill_box(void);
static void empty_box(void);
static void path_of(char *out, const char *name);
static void put(const char *name);
static void put_text(const char *name, const char *text);
static void make_folders(const char *path);
static int present(const char *name);
static void replace_with_link(const char *name);
static void read_first_line(const char *name, char *out, size_t size);
static void put_process(int pid, const char *name, int parent);
static void note_ended(pid_t pid);
static int was_ended(pid_t pid);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  snprintf(box, sizeof box, "/tmp/reset-settings-test-%d", (int)getpid());
  test_nothing_without_a_request();
  test_clears_and_keeps();
  test_late_saves_are_cleared();
  test_power_loss_at_every_step();
  test_power_loss_at_every_change_of_a_request();
  test_power_loss_at_every_change_of_a_revoke();
  test_power_loss_at_every_change_of_the_start();
  test_half_written_files_are_cleared();
  test_failed_removal_is_tried_again();
  test_folder_with_a_read_error_is_tried_again();
  test_gives_up_after_three_attempts();
  test_power_loss_counts_as_an_attempt();
  test_marker_that_stays_clears_once();
  test_linked_parent_is_replaced();
  test_another_version_drops_it();
  test_unreadable_marker_is_dropped();
  test_linked_folder_stays_untouched();
  test_linked_child_stays_untouched();
  test_other_disk_stays_untouched();
  test_failure_names_the_cause();
  test_admin_password_is_replaced();
  test_game_files_stay();
  test_linked_games_folder_stays();
  test_request_needs_the_disk();
  test_computers_lose_access_at_once();
  test_web_app_loses_access_at_once();
  test_sessions_end();
  empty_box();
  if (failures) return 1;
  printf("reset_settings_test: all passed\n");
  return 0;
}

static void count_change(void) {
  if (changes_left == 0) _exit(POWER_LOST);
  if (changes_left > 0) changes_left--;
}

int openat_with_faults(int folder, const char *name, int flags, ...) {
  if (!(flags & O_CREAT)) return openat(folder, name, flags);
  va_list arguments;
  va_start(arguments, flags);
  const int mode = va_arg(arguments, int);
  va_end(arguments);
  count_change();
  return openat(folder, name, flags, mode);
}

ssize_t write_with_faults(int fd, const void *bytes, size_t size) {
  count_change();
  return write(fd, bytes, size);
}

int fsync_with_faults(int fd) {
  count_change();
  return fsync(fd);
}

int renameat_with_faults(int folder, const char *name, int new_folder, const char *new_name) {
  count_change();
  return renameat(folder, name, new_folder, new_name);
}

int mkdirat_with_faults(int folder, const char *name, mode_t mode) {
  count_change();
  return mkdirat(folder, name, mode);
}

int folder_next_with_faults(struct folder_reader *folder, struct folder_entry *entry) {
  if (entries_before_error == 0) {
    errno = EOVERFLOW;
    return -1;
  }
  if (entries_before_error > 0) entries_before_error--;
  return folder_next(folder, entry);
}

int unlinkat_with_faults(int folder, const char *name, int flags) {
  if (faccessat(folder, name, F_OK, 0) == 0) count_change();
  if (removals_left == 0) _exit(POWER_LOST);
  if (removals_left > 0 && faccessat(folder, name, F_OK, 0) == 0) removals_left--;
  if (stuck_name && !strcmp(name, stuck_name)) {
    errno = EIO;
    return -1;
  }
  return unlinkat(folder, name, flags);
}

#ifndef __linux__
int fstat_with_disks(int fd, struct stat *facts) {
  const int failed = fstatat(fd, ".", facts, 0);
  if (!failed && faccessat(fd, "other-disk", F_OK, 0) == 0) facts->st_dev++;
  return failed;
}
#endif

static void test_nothing_without_a_request(void) {
  fill_box();
  expect(reset_settings_finish(box, VERSION) == 0, "no request", "a normal start succeeds");
  expect(present("settings.conf") && present("ssh/maintenance_keys") && present("web/tokens.txt"),
    "no request", "a normal start clears nothing");
}

static void test_clears_and_keeps(void) {
  fill_box();
  expect(!reset_settings_pending(box), "clear", "nothing pending before");
  expect(reset_settings_request(box, VERSION) == 0, "clear", "request saved");
  expect(reset_settings_pending(box), "clear", "pending after the request");
  expect(present("settings.conf"), "clear", "the request alone clears nothing");
  expect(reset_settings_finish(box, VERSION) == 0, "clear", "finished");
  check_cleared_and_kept("clear");
  expect(reset_settings_finish(box, VERSION) == 0, "clear", "a second start is a normal start");
}

static void test_late_saves_are_cleared(void) {
  fill_box();
  put("alpine/var/lib/mighty-games/storage.conf");
  put("alpine/var/lib/mighty-games/.storage-abc123");
  put("alpine/var/lib/mighty-games/server.pem");
  reset_settings_request(box, VERSION);
  reset_settings_revoke(box);
  expect(!present("alpine/var/lib/mighty-games/storage.conf"), "SMB", "login revoked");
  expect(!present("alpine/var/lib/mighty-games/.storage-abc123"), "SMB", "temp removed");
  put("alpine/var/lib/mighty-games/storage.conf");
  put("settings.conf");
  put("web/tokens.txt");
  put("reminders.txt.new");
  put("ssh/maintenance_keys");
  expect(reset_settings_finish(box, VERSION) == 0, "late saves", "finished");
  check_cleared_and_kept("late saves");
  expect(!present("alpine/var/lib/mighty-games/storage.conf"), "SMB", "late login cleared");
  expect(present("alpine/var/lib/mighty-games/server.pem"), "SMB", "HTTPS cert kept");
  expect(!present("reminders.txt.new"), "late saves", "a half-written save is cleared");
}

static void test_power_loss_at_every_step(void) {
  int steps = 0;
  int outcome = POWER_LOST;
  for (; outcome == POWER_LOST && steps < 500; steps++) {
    fill_box();
    reset_settings_request(box, VERSION);
    outcome = finish_with_power_loss_after(steps);
    if (outcome != POWER_LOST) break;
    expect(reset_settings_pending(box), "power loss", "the reset is still pending");
    finish_with_power_loss_after(1);
    expect(reset_settings_finish(box, VERSION) == 0, "power loss", "the next start finishes it");
    check_cleared_and_kept("power loss");
  }
  expect(outcome == 0, "power loss", "the reset ends when no power is lost");
  expect(steps > 20, "power loss", "every removal was cut short once");
}

static void test_power_loss_at_every_change_of_a_request(void) {
  const char *test = "power loss in a request";
  int change = 0;
  for (; change < 100; change++) {
    fill_box();
    if (with_power_loss_before_change(change, request_reset) != POWER_LOST) break;
    const int asked = reset_settings_pending(box);
    expect(reset_settings_finish(box, VERSION) == 0, test, "the next start succeeds");
    if (!asked) {
      expect(present("settings.conf") && present("web/tokens.txt"), test, "nothing is cleared");
      reset_settings_request(box, VERSION);
      expect(reset_settings_finish(box, VERSION) == 0, test, "a second request succeeds");
    }
    check_cleared_and_kept(test);
    check_admin_password(test);
  }
  expect(change >= 5, test, "every change was cut short once");
}

static void test_power_loss_at_every_change_of_a_revoke(void) {
  const char *test = "power loss in a revoke";
  int change = 0;
  for (; change < 500; change++) {
    fill_box();
    reset_settings_request(box, VERSION);
    if (with_power_loss_before_change(change, revoke_access) != POWER_LOST) break;
    expect(reset_settings_finish(box, VERSION) == 0, test, "the next start finishes it");
    check_cleared_and_kept(test);
    check_admin_password(test);
  }
  expect(change > 15, test, "every change was cut short once");
}

static void test_power_loss_at_every_change_of_the_start(void) {
  const char *test = "power loss at the start";
  int change = 0;
  for (; change < 500; change++) {
    fill_box();
    reset_settings_request(box, VERSION);
    if (with_power_loss_before_change(change, finish_reset) != POWER_LOST) break;
    with_power_loss_before_change(change, finish_reset);
    expect(reset_settings_finish(box, VERSION) == 0, test, "the third start finishes it");
    expect(!reset_settings_take_unfinished(), test, "no problem is reported");
    check_cleared_and_kept(test);
    check_admin_password(test);
  }
  expect(change > 40, test, "every change was cut short once");
}

static void test_half_written_files_are_cleared(void) {
  const char *test = "half-written files";
  int count;
  const struct reset_file *files = reset_settings_files(&count);
  char name[PATH_BYTES];
  fill_box();
  for (int i = 0; i < count; i++) {
    if (files[i].class != RESET_CLEARED && files[i].class != RESET_REVOKED) continue;
    if (strchr(files[i].path, '\0')[-1] == '/') continue;
    for (size_t ending = 1; ending < 3; ending++) {
      snprintf(name, sizeof name, "%s%s", files[i].path, half_written_endings[ending]);
      put(name);
    }
  }
  reset_settings_request(box, VERSION);
  expect(reset_settings_finish(box, VERSION) == 0, test, "finished");
  for (int i = 0; i < count; i++) {
    if (files[i].class != RESET_CLEARED && files[i].class != RESET_REVOKED) continue;
    if (strchr(files[i].path, '\0')[-1] == '/') continue;
    for (size_t ending = 1; ending < 3; ending++) {
      snprintf(name, sizeof name, "%s%s", files[i].path, half_written_endings[ending]);
      expect(!present(name), test, name);
    }
  }
}

static void test_failed_removal_is_tried_again(void) {
  fill_box();
  char blocked[PATH_BYTES];
  path_of(blocked, "volume.txt");
  remove(blocked);
  put("volume.txt/item");
  reset_settings_request(box, VERSION);
  expect(reset_settings_finish(box, VERSION) != 0, "failed removal", "reported");
  expect(reset_settings_pending(box), "failed removal", "still pending");
  expect(!present("settings.conf") && !present("web/tokens.txt"), "failed removal",
    "the other files are cleared");
  char item[PATH_BYTES];
  path_of(item, "volume.txt/item");
  remove(item);
  remove(blocked);
  expect(reset_settings_finish(box, VERSION) == 0, "failed removal", "the next start finishes it");
  check_cleared_and_kept("failed removal");
}

static void test_folder_with_a_read_error_is_tried_again(void) {
  const char *test = "folder with a read error";
  for (int entries = 0; entries < 3; entries++) {
    fill_box();
    reset_settings_request(box, VERSION);
    entries_before_error = entries;
    const int finished = reset_settings_finish(box, VERSION);
    entries_before_error = -1;
    expect(finished != 0, test, "reported");
    expect(reset_settings_pending(box), test, "still pending");
    expect(reset_settings_finish(box, VERSION) == 0, test, "the next start finishes it");
    check_cleared_and_kept(test);
  }
}

static void test_request_needs_the_disk(void) {
  char missing[PATH_BYTES];
  path_of(missing, "no-such-folder");
  expect(reset_settings_request(missing, VERSION) != 0, "no disk", "the request is refused");
  expect(!reset_settings_pending(missing), "no disk", "nothing is pending");
}

static void test_computers_lose_access_at_once(void) {
  const char *test = "computers";
  empty_box();
  char keys[PATH_BYTES];
  char folder[PATH_BYTES];
  path_of(folder, "ssh");
  path_of(keys, "alpine/root/.ssh/authorized_keys");
  put_text("alpine/root/.ssh/authorized_keys", COMPUTER_KEY "\n");
  developer_access_start(folder, keys);
  developer_access_set_enabled(1);
  expect(developer_access_add(DEVELOPER_KEY, "laptop") == DEVELOPER_ADDED, test, "key added");
  struct developer_computer computers[DEVELOPER_COMPUTERS_LIMIT];
  expect(developer_access_computers(computers, DEVELOPER_COMPUTERS_LIMIT) == 1, test, "paired");
  expect(developer_access_forget_all() == 0, test, "forgotten");
  expect(!present("alpine/root/.ssh/authorized_keys"), test, "no key can sign in");
  expect(developer_access_computers(computers, DEVELOPER_COMPUTERS_LIMIT) == 0, test,
    "no computer is listed");
  struct developer_state state;
  developer_access_state(&state);
  expect(!state.enabled && !state.key_count, test, "developer access is off with no keys");
  developer_access_start(folder, keys);
  expect(developer_access_computers(computers, DEVELOPER_COMPUTERS_LIMIT) == 0, test,
    "a restart brings no computer back");
  expect(developer_access_add_computer(COMPUTER_KEY, "Jo", "192.168.1.31") == DEVELOPER_ADDED,
    test, "a computer can pair again");
  expect(present("alpine/root/.ssh/authorized_keys"), test, "the new pairing can sign in");
}

static void test_web_app_loses_access_at_once(void) {
  const char *test = "web app";
  empty_box();
  char folder[PATH_BYTES];
  path_of(folder, "web");
  char token[PAIRING_TOKEN_HEX + 1];
  expect(!pairing_init(folder) && !pairing_new_token("phone", token), test, "phone paired");
  put("web/media-key.txt");
  expect(pairing_token_valid(token), test, "the phone has access");
  expect(reset_settings_revoke(box) == 0, test, "revoked");
  expect(!pairing_token_valid(token), test, "the phone has no access");
  expect(!present("web/media-key.txt"), test, "old playlist links stop");
  expect(!pairing_new_token("phone", token) && pairing_token_valid(token), test,
    "the phone can pair again");
}

static void test_sessions_end(void) {
  const char *test = "sessions";
  empty_box();
  put_process(1, "init", 0);
  put_process(100, "dropbear", 1);
  put_process(101, "dropbear", 100);
  put_process(102, "sh", 101);
  put_process(103, "freetvbox-web", 1);
  put_process(104, "tvheadend", 1);
  put_process(105, "freetvboxd", 1);
  ended_count = 0;
  expect(reset_settings_end_sessions(box, note_ended) == 2, test, "two programs ended");
  expect(was_ended(101) && was_ended(103), test, "the SSH session and the web app ended");
  expect(!was_ended(100), test, "the SSH server stays, so a computer can pair again");
}

static void test_gives_up_after_three_attempts(void) {
  const char *test = "three attempts";
  fill_box();
  reset_settings_request(box, VERSION);
  stuck_name = "volume.txt";
  for (int start = 1; start <= RESET_ATTEMPTS; start++) {
    put("settings.conf");
    reset_settings_finish(box, VERSION);
    expect(!present("settings.conf"), test, "each attempt clears the settings");
    expect(reset_settings_pending(box) == (start < RESET_ATTEMPTS), test, "ends at the third");
  }
  put("settings.conf");
  expect(reset_settings_finish(box, VERSION) == 0, test, "the fourth start is normal");
  expect(present("settings.conf"), test, "new settings stay after the last attempt");
  stuck_name = NULL;
}

static void test_power_loss_counts_as_an_attempt(void) {
  const char *test = "power loss loop";
  fill_box();
  reset_settings_request(box, VERSION);
  for (int start = 0; start < RESET_ATTEMPTS; start++) {
    put("settings.conf");
    expect(finish_with_power_loss_after(1) == POWER_LOST, test, "the power goes off");
  }
  put("settings.conf");
  reset_settings_take_unfinished();
  reset_settings_finish(box, VERSION);
  expect(present("settings.conf"), test, "the fourth start clears nothing");
  expect(!reset_settings_pending(box), test, "the request is gone");
  expect(reset_settings_take_unfinished(), test, "the screen can say so");
  expect(!reset_settings_take_unfinished(), test, "it says so once");
}

static void test_linked_parent_is_replaced(void) {
  const char *test = "linked parent";
  fill_box();
  put("alpine/recordings/state/film.ts");
  replace_with_link("tailnet");
  replace_with_link("alpine/root/.ssh");
  reset_settings_request(box, VERSION);
  expect(reset_settings_finish(box, VERSION) == 0, test, "finished");
  expect(present("alpine/recordings/state/film.ts"), test, "the target keeps its files");
  put("tailnet/new");
  put("alpine/root/.ssh/new");
  expect(!present("alpine/recordings/new"), test, "real folders are in place of the links");
  fill_box();
  replace_with_link("alpine/root");
  reset_settings_request(box, VERSION);
  reset_settings_finish(box, VERSION);
  put("alpine/root/new");
  expect(present("alpine/recordings/new"), test, "a link higher up in Alpine stays");
}

static void test_marker_that_stays_clears_once(void) {
  const char *test = "stuck marker";
  fill_box();
  reset_settings_request(box, VERSION);
  stuck_name = RESET_PENDING_FILE;
  reset_settings_finish(box, VERSION);
  put("settings.conf");
  reset_settings_finish(box, VERSION);
  reset_settings_finish(box, VERSION);
  expect(present("settings.conf"), test, "new settings stay");
  expect(!reset_settings_take_unfinished(), test, "a finished reset reports no problem");
  stuck_name = NULL;
}

static void test_another_version_drops_it(void) {
  fill_box();
  reset_settings_request(box, VERSION);
  reset_settings_finish(box, "1.3.0");
  expect(present("settings.conf") && present("favourites.txt"), "another version",
    "a later version clears nothing");
  expect(!reset_settings_pending(box), "another version", "the old request is gone");
  expect(reset_settings_take_unfinished(), "another version", "the screen can say so");
}

static void test_unreadable_marker_is_dropped(void) {
  fill_box();
  put_text(RESET_PENDING_FILE, "");
  reset_settings_finish(box, VERSION);
  expect(present("settings.conf"), "empty marker", "clears nothing");
  expect(!reset_settings_pending(box), "empty marker", "is gone");
}

static void test_linked_folder_stays_untouched(void) {
  const char *test = "linked folder";
  fill_box();
  replace_with_link("ssh");
  reset_settings_request(box, VERSION);
  expect(reset_settings_finish(box, VERSION) == 0, test, "finished");
  expect(present("alpine/recordings/programme.ts"), test, "the target keeps its files");
  put("ssh/maintenance_keys");
  expect(!present("alpine/recordings/maintenance_keys"), test, "a real folder is in its place");
}

static void test_linked_child_stays_untouched(void) {
  const char *test = "linked child";
  fill_box();
  replace_with_link("web/item");
  replace_with_link("alpine/root/.ssh");
  reset_settings_request(box, VERSION);
  reset_settings_finish(box, VERSION);
  expect(present("alpine/recordings/programme.ts"), test, "the target keeps its files");
  expect(!present("web/item"), test, "the link is gone");
}

static void test_other_disk_stays_untouched(void) {
  const char *test = "other disk";
  fill_box();
#ifdef __linux__
  char mounted[PATH_BYTES];
  path_of(mounted, "web/mounted/folder");
  make_folders(mounted);
  path_of(mounted, "web/mounted");
  if (mount("none", mounted, "tmpfs", 0, NULL)) {
    printf("reset_settings_test: other disk skipped, no permission to mount\n");
    return;
  }
#endif
  put("web/mounted/other-disk");
  put("web/mounted/film.ts");
  reset_settings_request(box, VERSION);
  expect(reset_settings_finish(box, VERSION) == 0, test, "finished");
  expect(present("web/mounted/film.ts"), test, "a folder on another disk keeps its files");
  expect(!present("web/tokens.txt"), test, "the rest is cleared");
#ifdef __linux__
  expect(umount(mounted) == 0, "setup", "the other disk is gone");
#endif
}

static void test_failure_names_the_cause(void) {
  const char *test = "cause";
  fill_box();
  reset_settings_request(box, VERSION);
  char log[PATH_BYTES];
  snprintf(log, sizeof log, "%s.log", box);
  fflush(stdout);
  const pid_t child = fork();
  if (child == 0) {
    if (!freopen(log, "w", stdout)) _exit(1);
    stuck_name = "volume.txt";
    reset_settings_finish(box, VERSION);
    fflush(stdout);
    _exit(0);
  }
  waitpid(child, NULL, 0);
  char text[4096] = "";
  FILE *file = fopen(log, "r");
  if (file) {
    text[fread(text, 1, sizeof text - 1, file)] = 0;
    fclose(file);
  }
  char wanted[64];
  snprintf(wanted, sizeof wanted, "NOT_CLEARED volume.txt errno=%d\n", EIO);
  expect(strstr(text, wanted) != NULL, test, "the log gives the error of the failed removal");
  remove(log);
}

static const char *const game_files[] = {
  "games/files/Quest.nes", "games/files/Quest.sav", "games/files/Quest.state",
  "games/files/scores.txt", "games/files/saves/Quest.nes", "games/files/Disc 1.cue",
  "games/files/Disc 1.bin", "game-art/game-art-1/cover.jpg", "bluetooth/game-pad.bond",
  "bluetooth/game-pad2.bond", "bluetooth/game-pads-swapped",
};
static const char *const game_progress[] = {
  "games/saves/Quest.nes.state", "games/saves/Quest.nes.sav", "games/saves/Quest.nes.state.new",
  "games/saves/Disc 1.cue.sav", "games/scores.txt", "games/scores.txt.new",
};
#define GAME_FILES (sizeof game_files / sizeof game_files[0])
#define GAME_PROGRESS (sizeof game_progress / sizeof game_progress[0])

static void fill_games(void) {
  fill_box();
  for (size_t i = 0; i < GAME_FILES; i++) put_text(game_files[i], game_files[i]);
  for (size_t i = 0; i < GAME_PROGRESS; i++) put(game_progress[i]);
}

static void expect_game_files(const char *test) {
  for (size_t i = 0; i < GAME_FILES; i++) {
    char text[64];
    read_first_line(game_files[i], text, sizeof text);
    expect(!strcmp(text, game_files[i]), test, game_files[i]);
  }
}

static void test_game_files_stay(void) {
  const char *test = "games";
  int outcome = POWER_LOST;
  for (int removals = 0; outcome == POWER_LOST; removals++) {
    fill_games();
    reset_settings_request(box, VERSION);
    outcome = finish_with_power_loss_after(removals);
    expect_game_files(test);
  }
  fill_games();
  char linked[PATH_BYTES];
  char game[PATH_BYTES];
  path_of(linked, "games/saves/linked");
  path_of(game, "games/files");
  if (symlink(game, linked)) expect(0, "setup", "the link is made");
  reset_settings_request(box, VERSION);
  expect(reset_settings_finish(box, VERSION) == 0, test, "finished");
  expect_game_files(test);
  for (size_t i = 0; i < GAME_PROGRESS; i++) {
    expect(!present(game_progress[i]), test, game_progress[i]);
  }
}

static void test_linked_games_folder_stays(void) {
  const char *test = "linked games";
  fill_box();
  replace_with_link("games");
  put("alpine/recordings/files/Quest.nes");
  put("alpine/recordings/saves/film.ts");
  reset_settings_request(box, VERSION);
  expect(reset_settings_finish(box, VERSION) == 0, test, "finished");
  expect(present("games/files/Quest.nes"), test, "the games are still found through the link");
  expect(present("alpine/recordings/saves/film.ts"), test, "nothing behind the link is deleted");
}

static void test_admin_password_is_replaced(void) {
  const char *test = "admin password";
  fill_box();
  put_text("tvheadend-admin.password", OLD_PASSWORD "\n");
  reset_settings_revoke(box);
  char first[64];
  read_first_line("tvheadend-admin.password", first, sizeof first);
  expect(strlen(first) == 24 && strspn(first, LOGINS_PASSWORD_ALPHABET) == 24, test,
    "a new password before the restart");
  expect(present("tvheadend-admin.new"), test, "TVHeadend must take the new password");
  struct stat facts;
  char path[PATH_BYTES];
  path_of(path, "tvheadend-admin.password");
  expect(!stat(path, &facts) && (facts.st_mode & 0777) == 0600, test, "only root can read it");
  char second[64];
  reset_settings_revoke(box);
  read_first_line("tvheadend-admin.password", second, sizeof second);
  expect(strcmp(first, second) != 0, test, "each password is random");
}

static void read_first_line(const char *name, char *out, size_t size) {
  char path[PATH_BYTES];
  path_of(path, name);
  FILE *file = fopen(path, "r");
  out[0] = 0;
  if (!file) return;
  if (!fgets(out, (int)size, file)) out[0] = 0;
  fclose(file);
  out[strcspn(out, "\n")] = 0;
}

static void replace_with_link(const char *name) {
  char path[PATH_BYTES];
  char target[PATH_BYTES];
  char command[PATH_BYTES + 16];
  path_of(path, name);
  path_of(target, "alpine/recordings");
  snprintf(command, sizeof command, "rm -rf %s", path);
  if (system(command) || symlink(target, path)) expect(0, "setup", "the link is made");
}

static int finish_with_power_loss_after(int removals) {
  fflush(stdout);
  const pid_t child = fork();
  if (child == 0) {
    if (!freopen("/dev/null", "w", stdout)) _exit(1);
    removals_left = removals;
    _exit(reset_settings_finish(box, VERSION) ? 1 : 0);
  }
  int status = 0;
  while (waitpid(child, &status, 0) < 0 && errno == EINTR) continue;
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int with_power_loss_before_change(int change, int (*run)(void)) {
  fflush(stdout);
  const pid_t child = fork();
  if (child == 0) {
    if (!freopen("/dev/null", "w", stdout)) _exit(1);
    changes_left = change;
    _exit(run() ? 1 : 0);
  }
  int status = 0;
  while (waitpid(child, &status, 0) < 0 && errno == EINTR) continue;
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int request_reset(void) { return reset_settings_request(box, VERSION); }
static int revoke_access(void) { return reset_settings_revoke(box); }
static int finish_reset(void) { return reset_settings_finish(box, VERSION); }

static void check_admin_password(const char *test) {
  char password[64];
  read_first_line("tvheadend-admin.password", password, sizeof password);
  expect(strlen(password) == 24, test, "a whole new admin password");
  expect(present("tvheadend-admin.new"), test, "TVHeadend must take the new password");
}

static void check_cleared_and_kept(const char *test) {
  int count;
  const struct reset_file *files = reset_settings_files(&count);
  for (int i = 0; i < count; i++) {
    char name[PATH_BYTES];
    snprintf(name, sizeof name, "%s%s", files[i].path,
      strchr(files[i].path, '\0')[-1] == '/' ? "item" : "");
    if (!strcmp(files[i].path, RESET_PENDING_FILE)) {
      expect(!present(name), test, "nothing is pending at the end");
    } else expect(present(name) ==
      (files[i].class == RESET_KEPT || files[i].class == RESET_REPLACED), test, files[i].path);
  }
  expect(!present("web/tokens.txt") && !present("ssh/maintenance_keys"), test, "no pairing left");
  expect(!present("tailnet/state/deep/machine-key"), test, "no Away from home sign-in left");
  expect(present("alpine/recordings/programme.ts"), test, "recordings stay");
  expect(present("alpine/var/lib/tvheadend/channel/config/abc"), test, "channels stay");
  expect(present("bluetooth/remote.bond"), test, "the Bluetooth remote stays");
}

static void fill_box(void) {
  empty_box();
  int count;
  const struct reset_file *files = reset_settings_files(&count);
  for (int i = 0; i < count; i++) {
    char name[PATH_BYTES];
    const int is_folder = strchr(files[i].path, '\0')[-1] == '/';
    snprintf(name, sizeof name, "%s%s", files[i].path, is_folder ? "item" : "");
    if (strcmp(files[i].path, RESET_PENDING_FILE)) put(name);
  }
  put("web/tokens.txt");
  put("ssh/maintenance_keys");
  put("tailnet/state/deep/machine-key");
  put("alpine/recordings/programme.ts");
  put("alpine/var/lib/tvheadend/channel/config/abc");
  put("bluetooth/remote.bond");
}

static void empty_box(void) {
  char command[PATH_BYTES + 32];
  snprintf(command, sizeof command, "rm -rf %s && mkdir -p %s", box, box);
  if (system(command)) expect(0, "setup", "the test folder is empty");
}

static void path_of(char *out, const char *name) {
  snprintf(out, PATH_BYTES, "%s/%s", box, name);
}

static void put(const char *name) {
  put_text(name, "1\n");
}

static void put_text(const char *name, const char *text) {
  char path[PATH_BYTES];
  path_of(path, name);
  make_folders(path);
  FILE *file = fopen(path, "w");
  if (!file) {
    expect(0, "setup", name);
    return;
  }
  fputs(text, file);
  fclose(file);
}

static void make_folders(const char *path) {
  char folder[PATH_BYTES];
  snprintf(folder, sizeof folder, "%s", path);
  for (char *slash = strchr(folder + 1, '/'); slash; slash = strchr(slash + 1, '/')) {
    *slash = 0;
    mkdir(folder, 0700);
    *slash = '/';
  }
}

static int present(const char *name) {
  char path[PATH_BYTES];
  path_of(path, name);
  return access(path, F_OK) == 0;
}

static void put_process(int pid, const char *name, int parent) {
  char path[PATH_BYTES];
  char text[PATH_BYTES];
  snprintf(path, sizeof path, "%d/stat", pid);
  snprintf(text, sizeof text, "%d (%s) S %d 1 1 0\n", pid, name, parent);
  put_text(path, text);
}

static void note_ended(pid_t pid) {
  if (ended_count < (int)(sizeof ended / sizeof ended[0])) ended[ended_count++] = pid;
}

static int was_ended(pid_t pid) {
  for (int i = 0; i < ended_count; i++) if (ended[i] == pid) return 1;
  return 0;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL reset_settings_test: %s: %s\n", test, what);
  failures++;
}
