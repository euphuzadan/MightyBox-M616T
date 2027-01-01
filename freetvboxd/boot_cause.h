#ifndef FREETVBOX_BOOT_CAUSE_H
#define FREETVBOX_BOOT_CAUSE_H

#include <stddef.h>

#define BOOT_CAUSE_LOG_TAIL_BYTES 16384
#define BOOT_CAUSE_REASON_TEXT 96

enum boot_cause {
  BOOT_CAUSE_UNPLANNED,
  BOOT_CAUSE_PLANNED,
};

struct boot_cause_paths {
  const char *update_log;
  const char *unsettled_boots;
  const char *verdict;
};

typedef int (*boot_cause_healthy_fn)(void);

enum boot_cause boot_cause_from_log(const char *log, char *reason, size_t size);
int boot_cause_log_tells_plan(const char *log);
enum boot_cause boot_cause_note(const struct boot_cause_paths *paths);
void boot_cause_clear_count(const struct boot_cause_paths *paths);
void boot_cause_forget_short_boots(const struct boot_cause_paths *paths);
void boot_cause_before_clean_reboot(void);
enum boot_cause boot_cause_note_box(void);
int boot_cause_stop_was_planned(void);
void boot_cause_start(boot_cause_healthy_fn healthy);

#endif
