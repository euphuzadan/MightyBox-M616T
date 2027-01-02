#ifndef FREETVBOX_BT_DRIVER_H
#define FREETVBOX_BT_DRIVER_H

#include <stddef.h>

struct bt_driver_buffers {
  int data;
  int events;
};

enum bt_driver_result {
  BT_DRIVER_READY,
  BT_DRIVER_ENOUGH,
  BT_DRIVER_RENEWED,
  BT_DRIVER_UNKNOWN,
  BT_DRIVER_NO_FILE,
  BT_DRIVER_IN_USE,
  BT_DRIVER_RESET_FAILED,
  BT_DRIVER_UNLOAD_FAILED,
  BT_DRIVER_UNLOAD_LATE,
  BT_DRIVER_LOAD_FAILED,
  BT_DRIVER_STILL_SHORT,
  BT_DRIVER_RENEWED_ENOUGH,
};

struct bt_driver_paths {
  const char *module;
  const char *device;
  const char *away_mark;
};

enum bt_driver_result bt_driver_renew(const struct bt_driver_paths *paths,
  struct bt_driver_buffers *before);
void bt_driver_describe(char *out, size_t size);
int bt_driver_load(const char *module_path);
int bt_driver_is_away(const char *away_mark);
const char *bt_driver_result_name(enum bt_driver_result result);

#endif
