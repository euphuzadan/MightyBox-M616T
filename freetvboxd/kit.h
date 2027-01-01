#ifndef FREETVBOX_KIT_H
#define FREETVBOX_KIT_H

#include <pthread.h>
#include <stdint.h>
#include "kit_manifest.h"

enum kit_state {
  KIT_MISSING,
  KIT_DOWNLOADING,
  KIT_READY,
  KIT_FAILED,
};

struct kit_download {
  const struct kit_spec *spec;
  const char *directory;
  const char *chroot_incoming;
  const char *label;
  const char *seed_directory;
  pthread_mutex_t lock;
  enum kit_state state;
  int64_t retry_at_ms;
  int rejections;
  int installed_rejected;
  int tag_read_errors;
  struct kit downloading;
  int downloading_known;
};

#define KIT_DOWNLOAD(kit_spec, kit_directory, kit_incoming, kit_label) \
  {.spec = kit_spec, .directory = kit_directory, .chroot_incoming = kit_incoming, \
    .label = kit_label, .lock = PTHREAD_MUTEX_INITIALIZER, .state = KIT_MISSING}

void kit_start(struct kit_download *download);
void kit_request(struct kit_download *download);
void kit_request_now(struct kit_download *download);
int kit_install_now(struct kit_download *download);
enum kit_state kit_state(struct kit_download *download);
int kit_usable(const struct kit_download *download);
int kit_percent(struct kit_download *download);
void kit_reject_installed(struct kit_download *download);
void kit_accept_installed(struct kit_download *download);
int kit_remove_tree(const char *path);
const char *kit_state_name(enum kit_state state);

#endif
