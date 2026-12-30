#ifndef FREETVBOX_SIGNAL_CHECK_H
#define FREETVBOX_SIGNAL_CHECK_H

#include <stddef.h>
#include <stdint.h>
#include "signal_table.h"
#include "ui.h"

struct signal_check_hooks {
  int (*tuner_free)(void);
  void (*check_started)(void);
};

int signal_check_open(const struct signal_check_hooks *hooks);
int signal_check_start(void);
void signal_check_note_reading(uint32_t frequency_hz, int locked, int strength_percent);
void signal_check_note_errors(uint32_t frequency_hz, unsigned errors);
int signal_check_errors_last_hour(uint32_t frequency_hz);
int signal_check_bursts_last_hour(uint32_t frequency_hz);
void signal_check_name_errors(const uint32_t *except_hz, int except_count, char *out, size_t size);
void signal_check_copy(struct ui_signal *signal);
char *signal_check_describe_json(void);
int signal_check_channels(struct signal_channel *out, int limit);

#endif
