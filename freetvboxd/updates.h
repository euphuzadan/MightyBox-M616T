#ifndef FREETVBOX_UPDATES_H
#define FREETVBOX_UPDATES_H

#include <stddef.h>
#include <stdint.h>
#include "update_manifest.h"
#include "update_window.h"

enum update_phase {
  UPDATE_PHASE_IDLE,
  UPDATE_PHASE_CHECKING,
  UPDATE_PHASE_DOWNLOADING,
  UPDATE_PHASE_READY,
  UPDATE_PHASE_INSTALLING,
};

enum update_result {
  UPDATE_RESULT_NONE,
  UPDATE_RESULT_CURRENT,
  UPDATE_RESULT_UNREACHABLE,
  UPDATE_RESULT_REJECTED,
  UPDATE_RESULT_NO_KEY,
  UPDATE_RESULT_NO_CLOCK,
  UPDATE_RESULT_DISK,
  UPDATE_RESULT_INSTALL_FAILED,
};

enum update_notice {
  UPDATE_NOTICE_NONE,
  UPDATE_NOTICE_INSTALLED,
  UPDATE_NOTICE_ROLLED_BACK,
  UPDATE_NOTICE_REVERTED,
};

enum update_self_check {
  UPDATE_SELF_CHECK_NONE,
  UPDATE_SELF_CHECK_OK,
  UPDATE_SELF_CHECK_FAILED,
};

#define UPDATE_SOURCE_TEXT 96

struct update_status {
  unsigned generation;
  int automatic;
  int install_requested;
  int revert_requested;
  int reverting;
  int rolled_back;
  enum update_self_check self_check;
  enum update_phase phase;
  enum update_result result;
  enum update_wait waiting;
  char current[UPDATE_VERSION_TEXT];
  char available[UPDATE_VERSION_TEXT];
  char failed[UPDATE_VERSION_TEXT];
  char previous[UPDATE_VERSION_TEXT];
  char source[UPDATE_SOURCE_TEXT];
  int64_t last_check;
  int64_t ready_since;
  int64_t snooze_until;
};

typedef int (*updates_standby_fn)(void);
typedef int (*updates_automatic_fn)(void);

void updates_start(const char *current_version, updates_standby_fn standing_by,
  updates_automatic_fn automatic);
void updates_copy(struct update_status *status);
void updates_check_now(void);
void updates_install_now(void);
void updates_wake(void);
void updates_describe_json(char *out, size_t size);
int updates_installing(void);
int updates_restart_expected(void);
int updates_quiet_for_restart(void);
int updates_claim_restart(void);
int updates_take_notice(enum update_notice *notice, char *version, size_t size);
enum update_revert updates_revert_now(void);
int updates_prompt_due(void);
void updates_snooze_prompt(void);
void updates_share_name_servers(void);
int updates_fetch_release_file(const char *chroot_directory, const char *tag, const char *name,
  long limit);
int updates_read_kit_key(uint8_t key[ED25519_PUBLIC_KEY_BYTES]);
int updates_clock_synced(void);

#endif
