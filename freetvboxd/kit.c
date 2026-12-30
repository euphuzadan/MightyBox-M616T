#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>
#include "disk_flush.h"
#include "kit.h"
#include "sha256.h"
#include "updates.h"

#define ALPINE_ROOT "/tmp/sda1/freetvbox/alpine"
#define TAG_NAME "kit.tag"
#define PROGRAM_MODE 0755
#define DATA_MODE 0644
#define SIGNATURE_TEXT 256
#define PATH_TEXT 256
#define TAG_TEXT 64
#define SPACE_MARGIN_BYTES (64LL * 1024 * 1024)
#define RETRY_SECONDS (10 * 60)
#ifndef KIT_CLOCK_WAIT_SECONDS
#define KIT_CLOCK_WAIT_SECONDS (2 * 60)
#endif
#ifndef KIT_CLOCK_POLL_SECONDS
#define KIT_CLOCK_POLL_SECONDS 5
#endif

static void *download_thread(void *argument);
static int wait_for_clock(const struct kit_download *download);
static void finish(struct kit_download *download, int failed);
static int install(struct kit_download *download);
static int fail(const struct kit_download *download, const char *reason);
static int read_descriptor(struct kit_download *download,
  const uint8_t key[ED25519_PUBLIC_KEY_BYTES], struct kit *kit);
static int fetch_files(struct kit_download *download, const struct kit *kit);
static int seed_file(const struct kit_download *download, const struct update_file *file);
static int verify_files(struct kit_download *download, const struct kit *kit);
static int enough_space(const struct kit_download *download, const struct kit *kit);
static int write_tag(const struct kit_download *download);
static int installed(const struct kit_download *download);
static int read_tag(const struct kit_download *download, char *tag, size_t size);
static int has_files(const struct kit_download *download);
static void incoming_directory(const struct kit_download *download, char *out, size_t size);
static void incoming_path(const struct kit_download *download, const char *name, char *out,
  size_t size);
static void installed_path(const struct kit_download *download, const char *name, char *out,
  size_t size);
static char *read_file(const char *path, size_t limit, size_t *size);
static void set_state(struct kit_download *download, enum kit_state next);

void kit_start(struct kit_download *download) {
  set_state(download, installed(download) ? KIT_READY : KIT_MISSING);
  printf("FREETVBOXD %s %s\n", download->label, kit_state_name(kit_state(download)));
}

void kit_request(struct kit_download *download) {
  pthread_mutex_lock(&download->lock);
  const int idle = download->state == KIT_MISSING || download->state == KIT_FAILED;
  pthread_mutex_unlock(&download->lock);
  if (idle && installed(download)) {
    set_state(download, KIT_READY);
    return;
  }
  pthread_mutex_lock(&download->lock);
  const int retry_due = download->state == KIT_FAILED &&
    time(NULL) - download->failed_at >= RETRY_SECONDS;
  const int wanted = download->state == KIT_MISSING || retry_due;
  if (wanted) download->state = KIT_DOWNLOADING;
  pthread_mutex_unlock(&download->lock);
  if (!wanted) return;
  pthread_t thread;
  if (pthread_create(&thread, NULL, download_thread, download)) {
    set_state(download, KIT_FAILED);
    return;
  }
  pthread_detach(thread);
}

void kit_request_now(struct kit_download *download) {
  pthread_mutex_lock(&download->lock);
  if (download->state == KIT_FAILED) download->failed_at = 0;
  pthread_mutex_unlock(&download->lock);
  kit_request(download);
}

int kit_install_now(struct kit_download *download) {
  set_state(download, KIT_DOWNLOADING);
  printf("FREETVBOXD %s DOWNLOAD %s\n", download->label, download->spec->tag);
  const int failed = install(download);
  finish(download, failed);
  return failed;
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

int kit_remove(struct kit_download *download) {
  pthread_mutex_lock(&download->lock);
  const int downloading = download->state == KIT_DOWNLOADING;
  if (!downloading) download->state = KIT_MISSING;
  pthread_mutex_unlock(&download->lock);
  if (downloading) return -1;
  printf("FREETVBOXD %s REMOVED\n", download->label);
  return kit_remove_tree(download->directory);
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

static void finish(struct kit_download *download, int failed) {
  if (!failed) printf("FREETVBOXD %s INSTALLED\n", download->label);
  pthread_mutex_lock(&download->lock);
  download->state = failed ? KIT_FAILED : KIT_READY;
  download->downloading_known = 0;
  if (failed) download->failed_at = time(NULL);
  pthread_mutex_unlock(&download->lock);
}

static int install(struct kit_download *download) {
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  if (updates_read_kit_key(key)) return fail(download, "key");
  char incoming[PATH_TEXT];
  incoming_directory(download, incoming, sizeof incoming);
  if (kit_remove_tree(incoming) || mkdir(incoming, 0755)) return fail(download, "folder");
  struct kit kit;
  if (read_descriptor(download, key, &kit)) return fail(download, "descriptor");
  if (!enough_space(download, &kit)) return fail(download, "space");
  pthread_mutex_lock(&download->lock);
  download->downloading = kit;
  download->downloading_known = 1;
  pthread_mutex_unlock(&download->lock);
  if (fetch_files(download, &kit) || verify_files(download, &kit)) return fail(download, "files");
  if (write_tag(download)) return fail(download, "tag");
  disk_flush(incoming);
  if (kit_remove_tree(download->directory) || rename(incoming, download->directory)) {
    return fail(download, "move");
  }
  disk_flush(download->directory);
  return 0;
}

static int fail(const struct kit_download *download, const char *reason) {
  printf("FREETVBOXD %s FAILED %s\n", download->label, reason);
  return -1;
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
    if (seed_file(download, &kit->files[i])) continue;
    if (updates_fetch_release_file(download->chroot_incoming, download->spec->tag,
      kit->files[i].name, kit->files[i].bytes)) {
      printf("FREETVBOXD %s FETCH_FAILED=%s\n", download->label, kit->files[i].name);
      return -1;
    }
  }
  return 0;
}

static int seed_file(const struct kit_download *download, const struct update_file *file) {
  if (!download->seed_directory) return 0;
  char seed[PATH_TEXT];
  snprintf(seed, sizeof seed, "%s/%s", download->seed_directory, file->name);
  char digest[2 * SHA256_BYTES + 1];
  long bytes = 0;
  if (sha256_file_hex(seed, digest, &bytes) || bytes != file->bytes ||
    strcmp(digest, file->sha256)) return 0;
  char incoming[PATH_TEXT];
  incoming_path(download, file->name, incoming, sizeof incoming);
  return link(seed, incoming) == 0;
}

static int verify_files(struct kit_download *download, const struct kit *kit) {
  for (int i = 0; i < kit->file_count; i++) {
    const struct update_file *file = &kit->files[i];
    char path[PATH_TEXT];
    incoming_path(download, file->name, path, sizeof path);
    char digest[2 * SHA256_BYTES + 1];
    long bytes = 0;
    const mode_t mode = download->spec->data_only ? DATA_MODE : PROGRAM_MODE;
    if (sha256_file_hex(path, digest, &bytes) || bytes != file->bytes ||
      strcmp(digest, file->sha256) || chmod(path, mode)) {
      printf("FREETVBOXD %s FILE_REJECTED=%s\n", download->label, file->name);
      return -1;
    }
  }
  return 0;
}

static int enough_space(const struct kit_download *download, const struct kit *kit) {
  char incoming[PATH_TEXT];
  incoming_directory(download, incoming, sizeof incoming);
  struct statvfs disk;
  if (statvfs(incoming, &disk)) return 0;
  const long long free_bytes = (long long)disk.f_bavail * (long long)disk.f_frsize;
  return free_bytes > 2LL * kit_bytes(kit) + SPACE_MARGIN_BYTES;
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
  char tag[TAG_TEXT];
  if (read_tag(download, tag, sizeof tag) || strcmp(tag, download->spec->tag)) return 0;
  return has_files(download);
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
