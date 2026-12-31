#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include "media_helper.h"
#include "mighty_preview.h"
#include "media_helper_repair.h"
#include "updates.h"

#define CHROOT_INCOMING "/var/cache/freetvbox-media"
#define BYTES_LIMIT (32L * 1024 * 1024)
#define TAG_TEXT 40
#ifndef CLOCK_POLL_SECONDS
#define CLOCK_POLL_SECONDS 10
#define RETRY_SECONDS 1800
#endif

static char incoming[PATH_MAX];
static char tag[TAG_TEXT];

static void *repair_until_ready(void *unused);
static int fetch_and_place(void);

void media_helper_repair_start(const char *data_directory, const char *version) {
  if (mighty_preview(version)) return;
  if (!media_helper_sha256[0] || media_helper_ready()) return;
  snprintf(incoming, sizeof incoming, "%s/alpine" CHROOT_INCOMING, data_directory);
  snprintf(tag, sizeof tag, "v%s", version);
  printf("FREETVBOXD MEDIA HELPER MISSING\n");
  pthread_t thread;
  if (!pthread_create(&thread, NULL, repair_until_ready, NULL)) pthread_detach(thread);
}

static void *repair_until_ready(void *unused) {
  (void)unused;
  for (;;) {
    while (!updates_clock_synced()) sleep(CLOCK_POLL_SECONDS);
    const int failed = fetch_and_place();
    printf("FREETVBOXD MEDIA HELPER REPAIR TAG=%s RC=%d\n", tag, failed);
    if (!failed) return NULL;
    sleep(RETRY_SECONDS);
  }
}

static int fetch_and_place(void) {
  mkdir(incoming, 0755);
  const int fetched = !updates_fetch_release_file(CHROOT_INCOMING, tag, MEDIA_HELPER_NAME,
    BYTES_LIMIT);
  const int placed = fetched && media_helper_place_from(incoming);
  char file[PATH_MAX];
  if (snprintf(file, sizeof file, "%s/%s", incoming, MEDIA_HELPER_NAME) < (int)sizeof file) {
    unlink(file);
  }
  return placed && media_helper_ready() ? 0 : -1;
}
