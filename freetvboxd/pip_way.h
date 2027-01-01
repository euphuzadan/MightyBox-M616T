#ifndef FREETVBOX_PIP_WAY_H
#define FREETVBOX_PIP_WAY_H

#include <stddef.h>

#define PIP_WAY_NOTE "/tmp/sda1/freetvbox/pip-beside.txt"
#define PIP_WAY_RESTARTS_LIMIT 2

struct pip_way_facts {
  int refused_before;
  int is_live_picture;
  int known_format;
  int known_codecs;
  int known_library;
  int known_places;
  const char *note;
};

const char *pip_way_reason_against(const struct pip_way_facts *facts);
int pip_way_codec_is_known(const char *video_type);
int pip_way_library_is_known(void);
void pip_way_read_library_early(void);
void pip_way_load(const char *path, const char *version, int planned_start);
const char *pip_way_note_against(void);
int pip_way_begin(void);
void pip_way_end(void);
void pip_way_goes_on(void);
void pip_way_note_restart(void);

#endif
