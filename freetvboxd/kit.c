#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>
#include "disk_flush.h"
#include "folder_reader.h"
#include "kit.h"
#include "monotonic.h"
#include "sha256.h"
#include "updates.h"

#ifndef ALPINE_ROOT
#define ALPINE_ROOT "/tmp/sda1/freetvbox/alpine"
#endif
#define TAG_NAME "kit.tag"
#define PROGRAM_MODE 0755
#define DATA_MODE 0644
#define SIGNATURE_TEXT 256
#define PATH_TEXT 256
#define TAG_TEXT 64
#define SPACE_MARGIN_BYTES (64LL * 1024 * 1024)
#define ASIDE_SUFFIX "-old"
#define TAG_READ_ERROR_LIMIT 3
#ifndef KIT_RETRY_SECONDS
#define KIT_RETRY_SECONDS (10 * 60)
#endif
#ifndef KIT_RETRY_DOUBLINGS
#define KIT_RETRY_DOUBLINGS 7
#endif
#ifndef KIT_CLOCK_WAIT_SECONDS
#define KIT_CLOCK_WAIT_SECONDS (2 * 60)
#endif
#ifndef KIT_CLOCK_POLL_SECONDS
#define KIT_CLOCK_POLL_SECONDS 5
#endif

enum file_check {
  FILE_GOOD,
  FILE_WRONG,
  FILE_UNREADABLE,
};

enum install_result {
  INSTALL_DONE,
  INSTALL_FAILED,
  INSTALL_REJECTED,
};

static int take_installed(struct kit_download *download);
static int begin_download(struct kit_download *download);
static void *download_thread(void *argument);
static int wait_for_clock(const struct kit_download *download);
static void finish(struct kit_download *download, enum install_result result);
static void retry_later(struct kit_download *download, int rejections);
static enum install_result install(struct kit_download *download);
static enum install_result install_beside(struct kit_download *download, const struct kit *kit);
static enum install_result repair_installed(struct kit_download *download, const struct kit *kit);
static enum install_result replace_file(struct kit_download *download,
  const struct update_file *file);
static int make_folder(const char *path);
static int tag_unreadable(const struct kit_download *download);
static void keep_good_files(const struct kit_download *download, const struct kit *kit);
static int worth_keeping(const struct kit_download *download, const struct kit *kit,
  const char *name);
static int put_in_place(const struct kit_download *download);
static void restore_aside(const struct kit_download *download);
static enum install_result fail(const struct kit_download *download, const char *reason);
static int read_descriptor(struct kit_download *download,
  const uint8_t key[ED25519_PUBLIC_KEY_BYTES], struct kit *kit);
static int fetch_files(struct kit_download *download, const struct kit *kit);
static void seed_files(const struct kit_download *download, const struct kit *kit);
static int file_incoming(const struct kit_download *download, const struct update_file *file);
static long bytes_to_fetch(const struct kit_download *download, const struct kit *kit);
static int seed_file(const struct kit_download *download, const struct update_file *file);
static int link_good_file(const struct kit_download *download, const char *folder,
  const struct update_file *file);
static int fetch_file(const struct kit_download *download, const struct update_file *file);
static enum install_result verify_files(const struct kit_download *download,
  const struct kit *kit);
static enum install_result verify_incoming(const struct kit_download *download,
  const struct update_file *file);
static enum file_check check_file(const struct kit_download *download, const char *path,
  const struct update_file *file);
static int enough_space(const struct kit_download *download, long bytes);
static int write_tag(const struct kit_download *download);
static int installed(const struct kit_download *download);
static int installed_tag_matches(const struct kit_download *download);
static int read_tag(const struct kit_download *download, char *tag, size_t size);
static int has_files(const struct kit_download *download);
static void incoming_directory(const struct kit_download *download, char *out, size_t size);
static void aside_directory(const struct kit_download *download, char *out, size_t size);
static void incoming_path(const struct kit_download *download, const char *name, char *out,
  size_t size);
static void installed_path(const struct kit_download *download, const char *name, char *out,
  size_t size);
static char *read_file(const char *path, size_t limit, size_t *size);
static void set_state(struct kit_download *download, enum kit_state next);

void kit_start(struct kit_download *download) {
  restore_aside(download);
  set_state(download, installed(download) ? KIT_READY : KIT_MISSING);
  printf("FREETVBOXD %s %s\n", download->label, kit_state_name(kit_state(download)));
}

void kit_request(struct kit_download *download) {
  if (take_installed(download) || !begin_download(download)) return;
  pthread_t thread;
  if (pthread_create(&thread, NULL, download_thread, download)) {
    finish(download, INSTALL_FAILED);
    return;
  }
  pthread_detach(thread);
}

void kit_request_now(struct kit_download *download) {
  pthread_mutex_lock(&download->lock);
  download->retry_at_ms = 0;
  pthread_mutex_unlock(&download->lock);
  kit_request(download);
}

int kit_install_now(struct kit_download *download) {
  set_state(download, KIT_DOWNLOADING);
  printf("FREETVBOXD %s DOWNLOAD %s\n", download->label, download->spec->tag);
  const enum install_result result = install(download);
  finish(download, result);
  return result != INSTALL_DONE;
}

enum kit_state kit_state(struct kit_download *download) {
  pthread_mutex_lock(&download->lock);
  const enum kit_state current = download->state;
  pthread_mutex_unlock(&download->lock);
  return current;
}

int kit_usable(const struct kit_download *download) {
  char tag[TAG_TEXT];
  return !read_tag(download, tag, sizeof tag) && has_files(download);
}

int kit_percent(struct kit_download *download) {
  pthread_mutex_lock(&download->lock);
  const int known = download->downloading_known && download->state == KIT_DOWNLOADING;
  const struct kit kit = download->downloading;
  pthread_mutex_unlock(&download->lock);
  if (!known) return 0;
  const long total = kit_bytes(&kit);
  long done = 0;
  for (int i = 0; i < kit.file_count; i++) {
    char path[PATH_TEXT];
    incoming_path(download, kit.files[i].name, path, sizeof path);
    const int file = open(path, O_RDONLY);
    if (file < 0) continue;
    const off_t size = lseek(file, 0, SEEK_END);
    close(file);
    if (size > 0) done += (long)size;
  }
  const int percent = total > 0 ? (int)((long long)done * 100 / total) : 0;
  return percent > 99 ? 99 : percent;
}

void kit_reject_installed(struct kit_download *download) {
  pthread_mutex_lock(&download->lock);
  const int rejecting = download->state == KIT_READY;
  if (rejecting) {
    download->state = KIT_FAILED;
    download->installed_rejected = 1;
    download->rejections++;
    retry_later(download, download->rejections);
  }
  pthread_mutex_unlock(&download->lock);
  if (rejecting) printf("FREETVBOXD %s DAMAGED\n", download->label);
}

void kit_accept_installed(struct kit_download *download) {
  pthread_mutex_lock(&download->lock);
  if (download->state == KIT_READY) download->rejections = 0;
  pthread_mutex_unlock(&download->lock);
}

int kit_remove_tree(const char *path) {
  const pid_t child = fork();
  if (child < 0) return -1;
  if (child == 0) {
    execl("/bin/rm", "rm", "-rf", path, (char *)NULL);
    _exit(127);
  }
  int status;
  while (waitpid(child, &status, 0) < 0) {
    if (errno != EINTR) return -1;
  }
  return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : -1;
}

const char *kit_state_name(enum kit_state state) {
  static const char *const names[] = {"missing", "downloading", "ready", "failed"};
  return names[state];
}

static int take_installed(struct kit_download *download) {
  pthread_mutex_lock(&download->lock);
  const int idle = download->state == KIT_MISSING || download->state == KIT_FAILED;
  const int looking = idle && !download->installed_rejected;
  pthread_mutex_unlock(&download->lock);
  if (!looking || !installed(download)) return 0;
  pthread_mutex_lock(&download->lock);
  if (download->state != KIT_DOWNLOADING) download->state = KIT_READY;
  pthread_mutex_unlock(&download->lock);
  return 1;
}

static int begin_download(struct kit_download *download) {
  pthread_mutex_lock(&download->lock);
  const int retry_due = download->state == KIT_FAILED && monotonic_ms() >= download->retry_at_ms;
  const int wanted = download->state == KIT_MISSING || retry_due;
  if (wanted) download->state = KIT_DOWNLOADING;
  pthread_mutex_unlock(&download->lock);
  return wanted;
}

static void *download_thread(void *argument) {
  struct kit_download *download = argument;
  if (!wait_for_clock(download)) {
    printf("FREETVBOXD %s MISSING clock\n", download->label);
    set_state(download, KIT_MISSING);
    return NULL;
  }
  printf("FREETVBOXD %s DOWNLOAD %s\n", download->label, download->spec->tag);
  finish(download, install(download));
  return NULL;
}

static int wait_for_clock(const struct kit_download *download) {
  if (updates_clock_synced()) return 1;
  printf("FREETVBOXD %s WAITING clock\n", download->label);
  for (int waited = 0; waited < KIT_CLOCK_WAIT_SECONDS; waited += KIT_CLOCK_POLL_SECONDS) {
    sleep(KIT_CLOCK_POLL_SECONDS);
    if (updates_clock_synced()) return 1;
  }
  return 0;
}

static void finish(struct kit_download *download, enum install_result result) {
  if (result == INSTALL_DONE) printf("FREETVBOXD %s INSTALLED\n", download->label);
  pthread_mutex_lock(&download->lock);
  download->state = result == INSTALL_DONE ? KIT_READY : KIT_FAILED;
  download->downloading_known = 0;
  if (result == INSTALL_REJECTED) download->rejections++;
  if (result == INSTALL_DONE && !download->installed_rejected) download->rejections = 0;
  if (result == INSTALL_DONE) download->installed_rejected = 0;
  else retry_later(download, result == INSTALL_REJECTED ? download->rejections : 0);
  pthread_mutex_unlock(&download->lock);
}

static void retry_later(struct kit_download *download, int rejections) {
  const int repeats = rejections > 1 ? rejections - 1 : 0;
  const int doublings = repeats < KIT_RETRY_DOUBLINGS ? repeats : KIT_RETRY_DOUBLINGS;
  download->retry_at_ms = monotonic_ms() + ((int64_t)KIT_RETRY_SECONDS * 1000 << doublings);
}

static enum install_result install(struct kit_download *download) {
  if (tag_unreadable(download) && ++download->tag_read_errors <= TAG_READ_ERROR_LIMIT) {
    return fail(download, "disk");
  }
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  if (updates_read_kit_key(key)) return fail(download, "key");
  char incoming[PATH_TEXT];
  incoming_directory(download, incoming, sizeof incoming);
  if (make_folder(incoming)) return fail(download, "folder");
  struct kit kit;
  if (read_descriptor(download, key, &kit)) return fail(download, "descriptor");
  keep_good_files(download, &kit);
  return installed_tag_matches(download) ? repair_installed(download, &kit)
    : install_beside(download, &kit);
}

static enum install_result install_beside(struct kit_download *download, const struct kit *kit) {
  seed_files(download, kit);
  if (!enough_space(download, bytes_to_fetch(download, kit))) return fail(download, "space");
  pthread_mutex_lock(&download->lock);
  download->downloading = *kit;
  download->downloading_known = 1;
  pthread_mutex_unlock(&download->lock);
  if (fetch_files(download, kit)) return fail(download, "files");
  const enum install_result verified = verify_files(download, kit);
  if (verified != INSTALL_DONE) {
    fail(download, "files");
    return verified;
  }
  if (write_tag(download)) return fail(download, "tag");
  char incoming[PATH_TEXT];
  incoming_directory(download, incoming, sizeof incoming);
  if (disk_flush(incoming)) return fail(download, "flush");
  return put_in_place(download) ? fail(download, "move") : INSTALL_DONE;
}

static enum install_result repair_installed(struct kit_download *download,
  const struct kit *kit) {
  enum install_result worst = INSTALL_DONE;
  for (int i = 0; i < kit->file_count; i++) {
    char path[PATH_TEXT];
    installed_path(download, kit->files[i].name, path, sizeof path);
    if (check_file(download, path, &kit->files[i]) == FILE_GOOD) continue;
    const enum install_result result = replace_file(download, &kit->files[i]);
    if (result == INSTALL_FAILED) return result;
    if (result == INSTALL_REJECTED) worst = result;
  }
  if (worst != INSTALL_DONE) return worst;
  char incoming[PATH_TEXT];
  incoming_directory(download, incoming, sizeof incoming);
  kit_remove_tree(incoming);
  return INSTALL_DONE;
}

static enum install_result replace_file(struct kit_download *download,
  const struct update_file *file) {
  if (!file_incoming(download, file)) seed_file(download, file);
  if (!file_incoming(download, file)) {
    if (!enough_space(download, file->bytes)) return fail(download, "space");
    if (fetch_file(download, file)) return fail(download, "files");
  }
  const enum install_result verified = verify_incoming(download, file);
  if (verified != INSTALL_DONE) {
    fail(download, "files");
    return verified;
  }
  char incoming[PATH_TEXT];
  char path[PATH_TEXT];
  incoming_path(download, file->name, incoming, sizeof incoming);
  installed_path(download, file->name, path, sizeof path);
  if (disk_flush(incoming)) return fail(download, "flush");
  if (rename(incoming, path) || disk_flush(path)) return fail(download, "move");
  printf("FREETVBOXD %s REPLACED=%s\n", download->label, file->name);
  return INSTALL_DONE;
}

static int tag_unreadable(const struct kit_download *download) {
  char path[PATH_TEXT];
  installed_path(download, TAG_NAME, path, sizeof path);
  FILE *file = fopen(path, "r");
  if (!file) return errno != ENOENT;
  fgetc(file);
  const int failed = ferror(file);
  fclose(file);
  return failed;
}

static int make_folder(const char *path) {
  if (!mkdir(path, 0755)) return 0;
  DIR *folder = opendir(path);
  if (folder) return closedir(folder);
  return kit_remove_tree(path) || mkdir(path, 0755);
}

static void keep_good_files(const struct kit_download *download, const struct kit *kit) {
  char incoming[PATH_TEXT];
  incoming_directory(download, incoming, sizeof incoming);
  struct folder_reader *folder = folder_open(incoming);
  if (!folder) return;
  struct folder_entry entry;
  while (folder_next(folder, &entry) > 0) {
    if (worth_keeping(download, kit, entry.name)) continue;
    char path[PATH_TEXT + NAME_MAX];
    snprintf(path, sizeof path, "%s/%s", incoming, entry.name);
    kit_remove_tree(path);
  }
  folder_close(folder);
}

static int worth_keeping(const struct kit_download *download, const struct kit *kit,
  const char *name) {
  if (!strcmp(name, ".") || !strcmp(name, "..")) return 1;
  if (!strcmp(name, download->spec->descriptor_name)) return 1;
  if (!strcmp(name, download->spec->signature_name)) return 1;
  for (int i = 0; i < kit->file_count; i++) {
    if (strcmp(name, kit->files[i].name)) continue;
    char path[PATH_TEXT];
    incoming_path(download, name, path, sizeof path);
    return check_file(download, path, &kit->files[i]) == FILE_GOOD;
  }
  return 0;
}

static int put_in_place(const struct kit_download *download) {
  char incoming[PATH_TEXT];
  char aside[PATH_TEXT];
  incoming_directory(download, incoming, sizeof incoming);
  aside_directory(download, aside, sizeof aside);
  if (kit_remove_tree(aside)) return -1;
  if (rename(download->directory, aside) && errno != ENOENT) return -1;
  if (rename(incoming, download->directory)) {
    rename(aside, download->directory);
    return -1;
  }
  if (!disk_flush(download->directory)) kit_remove_tree(aside);
  return 0;
}

static void restore_aside(const struct kit_download *download) {
  char aside[PATH_TEXT];
  aside_directory(download, aside, sizeof aside);
  if (access(aside, F_OK)) return;
  if (!access(download->directory, F_OK)) kit_remove_tree(aside);
  else if (errno == ENOENT) rename(aside, download->directory);
}

static enum install_result fail(const struct kit_download *download, const char *reason) {
  printf("FREETVBOXD %s FAILED %s\n", download->label, reason);
  return INSTALL_FAILED;
}

static int read_descriptor(struct kit_download *download,
  const uint8_t key[ED25519_PUBLIC_KEY_BYTES], struct kit *kit) {
  const struct kit_spec *spec = download->spec;
  if (updates_fetch_release_file(download->chroot_incoming, spec->tag, spec->descriptor_name,
    KIT_DESCRIPTOR_BYTES_LIMIT)) return -1;
  if (updates_fetch_release_file(download->chroot_incoming, spec->tag, spec->signature_name,
    SIGNATURE_TEXT)) return -1;
  char path[PATH_TEXT];
  size_t size = 0;
  incoming_path(download, spec->descriptor_name, path, sizeof path);
  char *text = read_file(path, KIT_DESCRIPTOR_BYTES_LIMIT, &size);
  incoming_path(download, spec->signature_name, path, sizeof path);
  char *signature = read_file(path, SIGNATURE_TEXT, NULL);
  const enum kit_result result = text && signature
    ? kit_read(spec, text, size, signature, key, kit)
    : KIT_BAD_FORMAT;
  free(text);
  free(signature);
  if (result != KIT_OK) printf("FREETVBOXD %s REJECTED=%d\n", download->label, result);
  return result == KIT_OK ? 0 : -1;
}

static int fetch_files(struct kit_download *download, const struct kit *kit) {
  for (int i = 0; i < kit->file_count; i++) {
    if (file_incoming(download, &kit->files[i])) continue;
    if (fetch_file(download, &kit->files[i])) return -1;
  }
  return 0;
}

static int fetch_file(const struct kit_download *download, const struct update_file *file) {
  if (!updates_fetch_release_file(download->chroot_incoming, download->spec->tag, file->name,
    file->bytes)) return 0;
  printf("FREETVBOXD %s FETCH_FAILED=%s\n", download->label, file->name);
  return -1;
}

static void seed_files(const struct kit_download *download, const struct kit *kit) {
  for (int i = 0; i < kit->file_count; i++) seed_file(download, &kit->files[i]);
}

static int file_incoming(const struct kit_download *download, const struct update_file *file) {
  char path[PATH_TEXT];
  incoming_path(download, file->name, path, sizeof path);
  return access(path, F_OK) == 0;
}

static long bytes_to_fetch(const struct kit_download *download, const struct kit *kit) {
  long bytes = 0;
  for (int i = 0; i < kit->file_count; i++) {
    if (!file_incoming(download, &kit->files[i])) bytes += kit->files[i].bytes;
  }
  return bytes;
}

static int seed_file(const struct kit_download *download, const struct update_file *file) {
  return link_good_file(download, download->directory, file) ||
    (download->seed_directory && link_good_file(download, download->seed_directory, file));
}

static int link_good_file(const struct kit_download *download, const char *folder,
  const struct update_file *file) {
  char seed[PATH_TEXT];
  snprintf(seed, sizeof seed, "%s/%s", folder, file->name);
  if (check_file(download, seed, file) != FILE_GOOD) return 0;
  char incoming[PATH_TEXT];
  incoming_path(download, file->name, incoming, sizeof incoming);
  return link(seed, incoming) == 0;
}

static enum install_result verify_files(const struct kit_download *download,
  const struct kit *kit) {
  for (int i = 0; i < kit->file_count; i++) {
    const enum install_result result = verify_incoming(download, &kit->files[i]);
    if (result != INSTALL_DONE) return result;
  }
  return INSTALL_DONE;
}

static enum install_result verify_incoming(const struct kit_download *download,
  const struct update_file *file) {
  char path[PATH_TEXT];
  incoming_path(download, file->name, path, sizeof path);
  const enum file_check found = check_file(download, path, file);
  if (found == FILE_GOOD) return INSTALL_DONE;
  printf("FREETVBOXD %s FILE_REJECTED=%s\n", download->label, file->name);
  if (found == FILE_UNREADABLE) return INSTALL_FAILED;
  unlink(path);
  return INSTALL_REJECTED;
}

static enum file_check check_file(const struct kit_download *download, const char *path,
  const struct update_file *file) {
  char digest[2 * SHA256_BYTES + 1];
  long bytes = 0;
  if (sha256_file_hex(path, digest, &bytes)) return FILE_UNREADABLE;
  if (bytes != file->bytes || strcmp(digest, file->sha256)) return FILE_WRONG;
  return chmod(path, download->spec->data_only ? DATA_MODE : PROGRAM_MODE)
    ? FILE_UNREADABLE : FILE_GOOD;
}

static int enough_space(const struct kit_download *download, long bytes) {
  char incoming[PATH_TEXT];
  incoming_directory(download, incoming, sizeof incoming);
  struct statvfs disk;
  if (statvfs(incoming, &disk)) return 0;
  const long long free_bytes = (long long)disk.f_bavail * (long long)disk.f_frsize;
  return free_bytes > bytes + SPACE_MARGIN_BYTES;
}

static int write_tag(const struct kit_download *download) {
  char path[PATH_TEXT];
  incoming_path(download, TAG_NAME, path, sizeof path);
  FILE *file = fopen(path, "w");
  if (!file) return -1;
  fprintf(file, "%s\n", download->spec->tag);
  return fclose(file);
}

static int installed(const struct kit_download *download) {
  return installed_tag_matches(download) && has_files(download);
}

static int installed_tag_matches(const struct kit_download *download) {
  char tag[TAG_TEXT];
  return !read_tag(download, tag, sizeof tag) && !strcmp(tag, download->spec->tag);
}

static int read_tag(const struct kit_download *download, char *tag, size_t size) {
  char path[PATH_TEXT];
  installed_path(download, TAG_NAME, path, sizeof path);
  tag[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return -1;
  if (!fgets(tag, (int)size, file)) tag[0] = 0;
  fclose(file);
  tag[strcspn(tag, "\r\n")] = 0;
  return tag[0] ? 0 : -1;
}

static int has_files(const struct kit_download *download) {
  if (!download->spec->files) return 1;
  char path[PATH_TEXT];
  for (int i = 0; i < download->spec->file_count; i++) {
    installed_path(download, download->spec->files[i], path, sizeof path);
    if (access(path, R_OK)) return 0;
  }
  if (download->spec->data_only) return 1;
  installed_path(download, download->spec->files[0], path, sizeof path);
  return access(path, X_OK) == 0;
}

static void incoming_directory(const struct kit_download *download, char *out, size_t size) {
  snprintf(out, size, "%s%s", ALPINE_ROOT, download->chroot_incoming);
}

static void aside_directory(const struct kit_download *download, char *out, size_t size) {
  snprintf(out, size, "%s%s" ASIDE_SUFFIX, ALPINE_ROOT, download->chroot_incoming);
}

static void incoming_path(const struct kit_download *download, const char *name, char *out,
  size_t size) {
  snprintf(out, size, "%s%s/%s", ALPINE_ROOT, download->chroot_incoming, name);
}

static void installed_path(const struct kit_download *download, const char *name, char *out,
  size_t size) {
  snprintf(out, size, "%s/%s", download->directory, name);
}

static char *read_file(const char *path, size_t limit, size_t *size) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  char *text = malloc(limit + 2);
  if (!text) {
    fclose(file);
    return NULL;
  }
  const size_t used = fread(text, 1, limit + 1, file);
  fclose(file);
  if (used > limit) {
    free(text);
    return NULL;
  }
  text[used] = 0;
  if (size) *size = used;
  return text;
}

static void set_state(struct kit_download *download, enum kit_state next) {
  pthread_mutex_lock(&download->lock);
  download->state = next;
  pthread_mutex_unlock(&download->lock);
}
