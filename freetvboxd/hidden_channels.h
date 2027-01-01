#ifndef FREETVBOX_HIDDEN_CHANNELS_H
#define FREETVBOX_HIDDEN_CHANNELS_H

#include <stddef.h>
#include "ui.h"

#define HIDDEN_CHANNELS_LIMIT 400

enum hidden_channels_result {
  HIDDEN_CHANNELS_OK,
  HIDDEN_CHANNELS_NOT_FOUND,
  HIDDEN_CHANNELS_LAST_SHOWN,
  HIDDEN_CHANNELS_SAVE_FAILED,
};

void hidden_channels_load(const char *path);
int hidden_channels_apply(struct ui_channel *channels, int count);
void hidden_channels_forget_streams(int (*gone)(const char *id));
enum hidden_channels_result hidden_channels_set(struct ui_channel *channels, int count,
  const char *uuid, int hidden);
int hidden_channels_has(const char *uuid, int number, const char *name);
int hidden_channels_keep(const char *uuid, int number, const char *name);
int hidden_channels_describe_json(char *out, size_t size);

#endif
