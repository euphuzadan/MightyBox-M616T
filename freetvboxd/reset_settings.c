#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "directory_names.h"
#include "disk_flush.h"
#include "folder_reader.h"
#include "reset_settings.h"
#include "storage_cleanup.h"
#include "tvheadend_logins_rules.h"

#define PATH_LIMIT 512
#define NAME_LIMIT 64
#define TEXT_LIMIT 128
#define SSH_SERVER "dropbear"
#define WEB_APP "freetvbox-web"
#define ADMIN_PASSWORD_FILE "tvheadend-admin.password"
#define ADMIN_NEW_FILE "tvheadend-admin.new"
#define ADMIN_PASSWORD_LENGTH 24
#define SPENT_VERSION "none"
#define ALPINE_FOLDER "alpine/"
#define FOLDER_FLAGS (O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)

struct pending {
  char version[NAME_LIMIT];
  int attempts;
};

static const struct reset_file files[] = {
  {"alpine/root/.ssh/authorized_keys", RESET_REVOKED},
  {"alpine/var/lib/mighty-games/storage.conf", RESET_REVOKED},
  {".kept-restore/", RESET_REVOKED},
  {"agents/", RESET_REVOKED},
  {"ssh/", RESET_REVOKED},
  {"web/", RESET_REVOKED},
  {"audio-tracks.disabled", RESET_CLEARED},
  {"dlna-disabled", RESET_CLEARED},
  {"dlna-name", RESET_CLEARED},
  {"dlna-parental", RESET_CLEARED},
  {"favourites.txt", RESET_CLEARED},
  {"games/saves/", RESET_CLEARED},
  {"games/scores.txt", RESET_CLEARED},
  {"hidden-channels.txt", RESET_CLEARED},
  {"kids-intro", RESET_CLEARED},
  {"kids-menu", RESET_CLEARED},
  {"kids-menu.preview", RESET_CLEARED},
  {"kids-menu-open", RESET_CLEARED},
  {"kids-pictures/", RESET_CLEARED},
  {"parental", RESET_CLEARED},
  {"reminders.txt", RESET_CLEARED},
  {"settings-lock", RESET_CLEARED},
  {"relay-routes.conf", RESET_CLEARED},
  {"settings.conf", RESET_CLEARED},
  {"settings.conf.unread", RESET_CLEARED},
  {"settings.conf.unread2", RESET_CLEARED},
  {"settings.conf.unread3", RESET_CLEARED},
  {"stream-logos/", RESET_CLEARED},
  {"streams.json", RESET_CLEARED},
  {"streams.json.damaged", RESET_CLEARED},
  {"tailnet/state/", RESET_CLEARED},
  {"tailnet/status.json", RESET_CLEARED},
  {"tvheadend-apps.password", RESET_CLEARED},
  {"voice-use.txt", RESET_CLEARED},
  {"volume.txt", RESET_CLEARED},
  {".write-check", RESET_KEPT},
  {"aborted-recordings.txt", RESET_KEPT},
  {"ad-scan.mode", RESET_KEPT},
  {"ad-scan.out", RESET_KEPT},
  {"ad-scan.out.1", RESET_KEPT},
  {"ad-scan.out.2", RESET_KEPT},
  {"ad-scan.out.3", RESET_KEPT},
  {"ad-scan.out.4", RESET_KEPT},
  {"ad-scan.state", RESET_KEPT},
  {"alpine/", RESET_KEPT},
  {"alpine-keys.apk", RESET_KEPT},
  {"apk-tools-static.apk", RESET_KEPT},
  {"bluetooth/", RESET_KEPT},
  {"bluetooth.disabled", RESET_KEPT},
  {"boot-files.enabled", RESET_KEPT},
  {"boot-splash.raw", RESET_KEPT},
  {"bootstrap/", RESET_KEPT},
  {"bootstrap-alpine.sh", RESET_KEPT},
  {"ca-certificates-bundle.apk", RESET_KEPT},
  {"cec-active", RESET_KEPT},
  {"cec-device.txt", RESET_KEPT},
  {"channel-heights.txt", RESET_KEPT},
  {"channel-scan-install.json", RESET_KEPT},
  {"channel-scan-last.json", RESET_KEPT},
  {"channel-scan.known", RESET_KEPT},
  {"channel-scan.offered", RESET_KEPT},
  {"channel-scan.move", RESET_KEPT},
  {"channel-scan.running", RESET_KEPT},
  {"chip-watchdog.disabled", RESET_KEPT},
  {"chip-watchdog.enabled", RESET_KEPT},
  {"clash-skips.txt", RESET_KEPT},
  {"clock.saved", RESET_KEPT},
  {"deleted.txt", RESET_KEPT},
  {"disk-notice.txt", RESET_KEPT},
  {"display.enabled", RESET_KEPT},
  {"dlna-hidden", RESET_KEPT},
  {"channel-list.txt", RESET_KEPT},
  {"fetch-import.done", RESET_KEPT},
  {"fetch-snapshot/", RESET_KEPT},
  {"freetvbox-bt", RESET_KEPT},
  {"freetvbox-games", RESET_KEPT},
  {"freetvbox-media", RESET_KEPT},
  {"freetvbox-recorder", RESET_KEPT},
  {"freetvbox-voice.log", RESET_KEPT},
  {"freetvbox-web", RESET_KEPT},
  {"freetvbox-web.enabled", RESET_KEPT},
  {"freetvboxd", RESET_KEPT},
  {"game-art/", RESET_KEPT},
  {"games/", RESET_KEPT},
  {"games/files/", RESET_KEPT},
  {"guide.cache", RESET_KEPT},
  {"icons/", RESET_KEPT},
  {"imagery/", RESET_KEPT},
  {"installed-from", RESET_KEPT},
  {"installing", RESET_KEPT},
  {"joined-parts.txt", RESET_KEPT},
  {"kept-restored", RESET_KEPT},
  {"library.cache", RESET_KEPT},
  {"licences/", RESET_KEPT},
  {"log-cap.sh", RESET_KEPT},
  {"low-space.txt", RESET_KEPT},
  {"media-progress.txt", RESET_KEPT},
  {"media-servers.txt", RESET_KEPT},
  {"network.last-restart", RESET_KEPT},
  {"network.last-start", RESET_KEPT},
  {"pinned.txt", RESET_KEPT},
  {"pip-beside.txt", RESET_KEPT},
  {"player-restarts", RESET_KEPT},
  {"progress.txt", RESET_KEPT},
  {"recorded-episodes.txt", RESET_KEPT},
  {"recorded-lengths.txt", RESET_KEPT},
  {"recording-pictures/", RESET_KEPT},
  {"recording.joining", RESET_KEPT},
  {"recording-pictures.disabled", RESET_KEPT},
  {"recording-priority.txt", RESET_KEPT},
  {"remote-buttons", RESET_KEPT},
  {"remote-keys.txt", RESET_KEPT},
  {RESET_PENDING_FILE, RESET_KEPT},
  {"shown-recordings.txt", RESET_KEPT},
  {"speed-test.source", RESET_KEPT},
  {"standby-cause", RESET_KEPT},
  {"standby.resume", RESET_KEPT},
  {"ssh-second-port", RESET_KEPT},
  {"start-alpine.sh", RESET_KEPT},
  {"start-freetvboxd.sh", RESET_KEPT},
  {"stopped-episodes.txt", RESET_KEPT},
  {"tailnet/", RESET_KEPT},
  {"tailnet-kit/", RESET_KEPT},
  {"temperature.history", RESET_KEPT},
  {"timeshift/", RESET_KEPT},
  {"timeshift-test.enabled", RESET_KEPT},
  {"timeshift.disabled", RESET_KEPT},
  {"tv-off.txt", RESET_KEPT},
  {"tvheadend-admin.new", RESET_KEPT},
  {"tvheadend-admin.password", RESET_REPLACED},
  {"tvheadend-debug.enabled", RESET_KEPT},
  {"tvheadend-setup.done", RESET_KEPT},
  {"ui.disabled", RESET_KEPT},
  {"update/", RESET_KEPT},
  {"update.source", RESET_KEPT},
  {"vendor-timeshift-test/", RESET_KEPT},
  {"voice-kit/", RESET_KEPT},
  {"watchdog.disabled", RESET_KEPT},
  {"watchdog.sh", RESET_KEPT},
  {"weak-channels.txt", RESET_KEPT},
  {"welcome-play-once", RESET_KEPT},
  {"wifi-up.sh", RESET_KEPT},
  {"wifi.attempt", RESET_KEPT},
  {"wifi.conf", RESET_KEPT},
  {"wifi.conf.previous", RESET_KEPT},
  {"wifi.enabled", RESET_KEPT},
  {"wifi.retried", RESET_KEPT},
};

static const char *const half_written_endings[] = {"", ".new", ".freetvbox-new"};

static int unfinished;

static int open_data(const char *data_directory);
static int read_pending(int data, struct pending *pending);
static int save_pending(int data, const struct pending *pending);
static int drop_pending(int data);
static int note_attempt(int data, struct pending *pending);
static void give_up(int data);
static int clear_files(int data, int revoked_only);
static int clear_entry(int data, uint64_t device, const char *path);
static int is_last_folder(const char *rest);
static int holds_kept_files(const char *path, ptrdiff_t folder_length);
static int clear_folder(int parent, const char *name, uint64_t device);
static int put_folder_in_place(int parent, const char *name);
static int on_another_disk(int folder, const char *name, uint64_t device);
static int empty_folder(int folder, uint64_t device);
static int remove_child(int parent, const char *name, uint64_t device);
static int clear_file(int parent, const char *name);
static int remove_file(int parent, const char *name);
static int not_cleared(const char *name, int error);
static int replace_admin_password(int data);
static int save_text(int data, const char *name, const char *text);
static int device_of(int fd, uint64_t *device);
static int read_process(const char *proc_directory, pid_t pid, char name[NAME_LIMIT],
  pid_t *parent);
static int holds_session(const char *proc_directory, pid_t pid);

const struct reset_file *reset_settings_files(int *count) {
  *count = (int)(sizeof files / sizeof files[0]);
  return files;
}

int reset_settings_request(const char *data_directory, const char *version) {
  const int data = open_data(data_directory);
  if (data < 0) return -1;
  struct pending pending = {.attempts = 0};
  snprintf(pending.version, sizeof pending.version, "%s", version);
  const int refused = save_pending(data, &pending) &&
    (!unlinkat(data, RESET_PENDING_FILE, 0) || errno == ENOENT);
  close(data);
  return refused ? -1 : 0;
}

int reset_settings_pending(const char *data_directory) {
  char path[PATH_LIMIT];
  snprintf(path, sizeof path, "%s/%s", data_directory, RESET_PENDING_FILE);
  return access(path, F_OK) == 0;
}

int reset_settings_revoke(const char *data_directory) {
  const int data = open_data(data_directory);
  const int failures = data < 0 ? 1 : clear_files(data, 1);
  if (data >= 0) close(data);
  printf("FREETVBOXD RESET REVOKED FAILURES=%d\n", failures);
  return failures ? -1 : 0;
}

int reset_settings_finish(const char *data_directory, const char *version) {
  if (!reset_settings_pending(data_directory)) return 0;
  const int data = open_data(data_directory);
  if (data < 0) return -1;
  struct pending pending = {0};
  int result = -1;
  if (read_pending(data, &pending) || strcmp(pending.version, version)) {
    unfinished = strcmp(pending.version, SPENT_VERSION) != 0;
    printf("FREETVBOXD RESET DROPPED another version asked for it\n");
    result = drop_pending(data);
  } else if (note_attempt(data, &pending)) {
    give_up(data);
  } else if (clear_files(data, 0)) {
    printf("FREETVBOXD RESET UNFINISHED ATTEMPT=%d OF=%d\n", pending.attempts, RESET_ATTEMPTS);
    if (pending.attempts >= RESET_ATTEMPTS) give_up(data);
  } else {
    disk_flush_open(data);
    result = drop_pending(data);
    printf("FREETVBOXD RESET DONE\n");
  }
  close(data);
  return result;
}

int reset_settings_take_unfinished(void) {
  const int taken = unfinished;
  unfinished = 0;
  return taken;
}

int reset_settings_end_sessions(const char *proc_directory, void (*end)(pid_t pid)) {
  struct folder_reader *folder = folder_open(proc_directory);
  if (!folder) return 0;
  int ended = 0;
  for (struct folder_entry entry; folder_next(folder, &entry) > 0;) {
    if (!isdigit((unsigned char)entry.name[0])) continue;
    const pid_t pid = (pid_t)atoi(entry.name);
    if (!holds_session(proc_directory, pid)) continue;
    end(pid);
    ended++;
  }
  folder_close(folder);
  return ended;
}

static int open_data(const char *data_directory) {
  return open(data_directory, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
}

static int read_pending(int data, struct pending *pending) {
  const int fd = openat(data, RESET_PENDING_FILE, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) return -1;
  char text[TEXT_LIMIT] = "";
  const ssize_t length = read(fd, text, sizeof text - 1);
  close(fd);
  if (length <= 0) return -1;
  return sscanf(text, "%63s %d", pending->version, &pending->attempts) == 2 &&
    pending->attempts >= 0 ? 0 : -1;
}

static int save_pending(int data, const struct pending *pending) {
  char text[TEXT_LIMIT];
  snprintf(text, sizeof text, "%s %d\n", pending->version, pending->attempts);
  return save_text(data, RESET_PENDING_FILE, text);
}

static int drop_pending(int data) {
  if (!remove_file(data, RESET_PENDING_FILE)) return fsync(data);
  const struct pending spent = {SPENT_VERSION, RESET_ATTEMPTS};
  save_pending(data, &spent);
  return -1;
}

static int note_attempt(int data, struct pending *pending) {
  if (pending->attempts >= RESET_ATTEMPTS) return -1;
  pending->attempts++;
  return save_pending(data, pending);
}

static void give_up(int data) {
  unfinished = 1;
  printf("FREETVBOXD RESET GAVE_UP\n");
  drop_pending(data);
}

static int clear_files(int data, int revoked_only) {
  uint64_t device;
  if (device_of(data, &device)) return 1;
  int failures = 0;
  for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
    const int wanted = files[i].class == RESET_REVOKED ||
      (files[i].class == RESET_CLEARED && !revoked_only);
    if (wanted) failures += clear_entry(data, device, files[i].path) != 0;
  }
  return failures + (replace_admin_password(data) != 0);
}

static int clear_entry(int data, uint64_t device, const char *path) {
  char rest[PATH_LIMIT];
  snprintf(rest, sizeof rest, "%s", path);
  char *name = rest;
  int parent = dup(data);
  for (char *slash = strchr(name, '/'); parent >= 0 && slash && slash[1];
    slash = strchr(name, '/')) {
    *slash = 0;
    const int next = openat(parent, name, FOLDER_FLAGS);
    const int error = errno;
    const int misplaced = error == ELOOP || error == ENOTDIR;
    if (next < 0) {
      const int failed = error == ENOENT || (misplaced && holds_kept_files(path, slash + 1 - rest))
        ? 0
        : misplaced && is_last_folder(slash + 1) ? put_folder_in_place(parent, name)
        : not_cleared(path, error);
      close(parent);
      return failed;
    }
    close(parent);
    parent = next;
    name = slash + 1;
  }
  if (parent < 0) return not_cleared(path, errno);
  char *slash = strchr(name, '/');
  if (slash) *slash = 0;
  int failed = slash ? clear_folder(parent, name, device) : clear_file(parent, name);
  if (!strcmp(path, "alpine/var/lib/mighty-games/storage.conf"))
    failed |= storage_clear_login(parent);
  close(parent);
  return failed;
}

static int holds_kept_files(const char *path, ptrdiff_t folder_length) {
  if (!strncmp(path, ALPINE_FOLDER, strlen(ALPINE_FOLDER))) return 0;
  for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
    const int inside = !strncmp(files[i].path, path, (size_t)folder_length) &&
      files[i].path[folder_length];
    if (!inside || files[i].class != RESET_KEPT) continue;
    printf("FREETVBOXD RESET SKIPPED %s behind a link\n", path);
    return 1;
  }
  return 0;
}

static int is_last_folder(const char *rest) {
  const char *slash = strchr(rest, '/');
  return !slash || !slash[1];
}

static int clear_folder(int parent, const char *name, uint64_t device) {
  const int folder = openat(parent, name, FOLDER_FLAGS);
  if (folder < 0 && errno == ENOENT) return 0;
  if (folder < 0 && (errno == ELOOP || errno == ENOTDIR)) return put_folder_in_place(parent, name);
  if (folder < 0) return not_cleared(name, errno);
  if (!on_another_disk(folder, name, device)) return empty_folder(folder, device);
  close(folder);
  return 0;
}

static int put_folder_in_place(int parent, const char *name) {
  if (remove_file(parent, name)) return -1;
  return mkdirat(parent, name, 0700) ? not_cleared(name, errno) : 0;
}

static int on_another_disk(int folder, const char *name, uint64_t device) {
  uint64_t own_device;
  if (!device_of(folder, &own_device) && own_device == device) return 0;
  printf("FREETVBOXD RESET SKIPPED %s on another disk\n", name);
  return 1;
}

static int empty_folder(int folder, uint64_t device) {
  struct folder_reader *entries = folder_open_descriptor(folder);
  if (!entries) {
    const int error = errno;
    close(folder);
    return not_cleared("folder", error);
  }
  struct folder_entry entry;
  int failed = 0;
  int found;
  while ((found = folder_next(entries, &entry)) > 0) {
    if (!strcmp(entry.name, ".") || !strcmp(entry.name, "..")) continue;
    failed |= remove_child(folder, entry.name, device);
  }
  if (found < 0) failed |= not_cleared("folder", errno);
  folder_close(entries);
  return failed;
}

static int remove_child(int parent, const char *name, uint64_t device) {
  if (!unlinkat(parent, name, 0) || errno == ENOENT) return 0;
  const int error = errno;
  const int folder = openat(parent, name, FOLDER_FLAGS);
  if (folder < 0) return not_cleared(name, error);
  if (on_another_disk(folder, name, device)) {
    close(folder);
    return 0;
  }
  if (empty_folder(folder, device)) return -1;
  return unlinkat(parent, name, AT_REMOVEDIR) ? not_cleared(name, errno) : 0;
}

static int clear_file(int parent, const char *name) {
  int failed = 0;
  for (size_t i = 0; i < sizeof half_written_endings / sizeof half_written_endings[0]; i++) {
    char target[NAME_LIMIT * 2];
    snprintf(target, sizeof target, "%s%s", name, half_written_endings[i]);
    failed |= remove_file(parent, target);
  }
  return failed;
}

static int remove_file(int parent, const char *name) {
  if (!unlinkat(parent, name, 0) || errno == ENOENT) return 0;
  return not_cleared(name, errno);
}

static int not_cleared(const char *name, int error) {
  printf("FREETVBOXD RESET NOT_CLEARED %s errno=%d\n", name, error);
  return -1;
}

static int replace_admin_password(int data) {
  unsigned char bytes[ADMIN_PASSWORD_LENGTH];
  const int random = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
  if (random < 0) return not_cleared(ADMIN_PASSWORD_FILE, errno);
  const int filled = read(random, bytes, sizeof bytes) == (ssize_t)sizeof bytes;
  close(random);
  if (!filled) return not_cleared(ADMIN_PASSWORD_FILE, EIO);
  char password[ADMIN_PASSWORD_LENGTH + 2];
  logins_password_from_bytes(bytes, sizeof bytes, password, sizeof password - 1);
  strcat(password, "\n");
  if (save_text(data, ADMIN_NEW_FILE, "1\n") || save_text(data, ADMIN_PASSWORD_FILE, password)) {
    return not_cleared(ADMIN_PASSWORD_FILE, errno);
  }
  return 0;
}

static int save_text(int data, const char *name, const char *text) {
  char temporary[NAME_LIMIT * 2];
  snprintf(temporary, sizeof temporary, "%s.new", name);
  const int fd = openat(data, temporary, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC,
    0600);
  if (fd < 0) return -1;
  const size_t length = strlen(text);
  const int unsaved = write(fd, text, length) != (ssize_t)length || fsync(fd);
  const int unclosed = close(fd);
  if (unsaved || unclosed || renameat(data, temporary, data, name)) {
    const int error = errno;
    unlinkat(data, temporary, 0);
    errno = error;
    return -1;
  }
  return fsync(data);
}

#if defined(__linux__) && defined(SYS_fstat64)
static int device_of(int fd, uint64_t *device) {
  struct stat64 facts;
  if (syscall(SYS_fstat64, fd, &facts)) return -1;
  *device = facts.st_dev;
  return 0;
}
#else
static int device_of(int fd, uint64_t *device) {
  struct stat facts;
  if (fstat(fd, &facts)) return -1;
  *device = (uint64_t)facts.st_dev;
  return 0;
}
#endif

static int holds_session(const char *proc_directory, pid_t pid) {
  char name[NAME_LIMIT];
  pid_t parent;
  if (read_process(proc_directory, pid, name, &parent)) return 0;
  if (!strcmp(name, WEB_APP)) return 1;
  if (strcmp(name, SSH_SERVER)) return 0;
  return !read_process(proc_directory, parent, name, &parent) && !strcmp(name, SSH_SERVER);
}

static int read_process(const char *proc_directory, pid_t pid, char name[NAME_LIMIT],
  pid_t *parent) {
  char path[PATH_LIMIT];
  snprintf(path, sizeof path, "%s/%d/stat", proc_directory, (int)pid);
  FILE *file = fopen(path, "r");
  if (!file) return -1;
  int parent_id = 0;
  const int read = fscanf(file, "%*d (%63[^)]) %*c %d", name, &parent_id);
  fclose(file);
  *parent = (pid_t)parent_id;
  return read == 2 ? 0 : -1;
}
