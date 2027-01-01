#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "boot_cause.h"
#include "box_restart.h"
#include "chip_watchdog.h"
#include "durable_save.h"
#include "pip_way.h"

#define UPDATE_SCRIPT "/root/freetvbox/update.sh"

#define UPDATE_CLEAN_REBOOT \
  "setsid sh " UPDATE_SCRIPT " clean-reboot box-restart < /dev/null > /dev/null 2>&1 &"

#define UPDATE_CLEAN_REBOOT_NOW \
  "setsid sh " UPDATE_SCRIPT " clean-reboot box-restart now < /dev/null > /dev/null 2>&1 &"

#define FALLBACK_CLEAN_REBOOT \
  "setsid sh -c '" \
  "killall -TERM tvheadend-supervise; killall -TERM tvheadend; " \
  "waited=0; while killall -0 tvheadend && [ $waited -lt 30 ]; do sleep 1; waited=$((waited + 1)); done; " \
  "sync & sleep 5; reboot' < /dev/null > /dev/null 2>&1 &"

#define FORCED_REBOOT_AFTER_90_SECONDS \
  "setsid sh -c 'sleep 90; sync & sleep 10; reboot -n -f || reboot -f' < /dev/null > /dev/null 2>&1 &"

static int restart_with(const char *update_clean_reboot);

int box_restart(void) {
  return restart_with(UPDATE_CLEAN_REBOOT);
}

int box_restart_past_a_scan(void) {
  return restart_with(UPDATE_CLEAN_REBOOT_NOW);
}

static int restart_with(const char *update_clean_reboot) {
  const int has_update_script = access(UPDATE_SCRIPT, R_OK) == 0;
  printf("FREETVBOXD RESTART CLEAN_REBOOT via=%s\n", has_update_script ? "update.sh" : "fallback");
  fflush(stdout);
  if (system(FORCED_REBOOT_AFTER_90_SECONDS)) printf("FREETVBOXD RESTART FORCED_REBOOT failed\n");
  pip_way_note_restart();
  durable_save_flush();
  boot_cause_before_clean_reboot();
  chip_watchdog_stop("box-restart");
  const int failed = system(has_update_script ? update_clean_reboot : FALLBACK_CLEAN_REBOOT);
  if (!failed) return 0;
  printf("FREETVBOXD RESTART CLEAN_REBOOT failed RC=%d; forced reboot in 90 s\n", failed);
  fflush(stdout);
  chip_watchdog_resume();
  return failed;
}
