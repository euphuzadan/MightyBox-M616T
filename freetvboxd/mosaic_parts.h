#ifndef FREETVBOX_MOSAIC_PARTS_H
#define FREETVBOX_MOSAIC_PARTS_H

#include <string.h>
#include "mosaic.h"

#define MOSAIC_OPAQUE_BYTES 1024

struct tile {
  struct mosaic_tile_spec spec;
  struct pip_rect rect;
  int zorder;
  void *decoder;
  void *window;
  void *connector;
  void *pid_channel;
  void *pcr_channel;
  void *stc_channel;
  int input_added;
  int started;
};

struct tile *mosaic_part(int index);
void mosaic_put_part(int index, const struct tile *tile);
int mosaic_check_parents(void);
int mosaic_connect_window(int index);
int mosaic_place_window(int index, const struct mosaic_place *place);
int mosaic_start_tile(int index);
void mosaic_stop_tile(int index);
void mosaic_close_tile(int index);
void *mosaic_open_pid_channel(uint32_t band, unsigned pid);
void mosaic_wire_sound_for(int index);
void mosaic_stop_sound_decoders(void);
int mosaic_sound_decoder_runs(void *decoder);
unsigned mosaic_main_openings(void);
int mosaic_fail(const char *where);
void mosaic_forget_failure(void);

static inline uint32_t mosaic_read_word(const uint8_t *bytes, int offset) {
  uint32_t value;
  memcpy(&value, bytes + offset, sizeof value);
  return value;
}

static inline void mosaic_put_word(uint8_t *bytes, int offset, uint32_t value) {
  memcpy(bytes + offset, &value, sizeof value);
}

#endif
