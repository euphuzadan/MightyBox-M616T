#ifndef FREETVBOX_TS_TRACKS_H
#define FREETVBOX_TS_TRACKS_H

#include <stddef.h>
#include <stdint.h>

#define TS_PACKET_SIZE 188
#define TS_AUDIO_LIMIT 16
#define TS_SUBTITLE_PAGE 0x801

struct ts_audio_track {
  uint16_t pid;
  char codec[16];
  char language[4];
  int description;
};

struct ts_tracks {
  int audio_count;
  struct ts_audio_track audio[TS_AUDIO_LIMIT];
  uint16_t teletext_pid;
  uint16_t subtitle_page;
  int only_sound;
  int has_hevc;
};

int ts_tracks_read_pmt(const unsigned char *data, size_t size, struct ts_tracks *tracks);
int ts_tracks_find(const struct ts_tracks *tracks, uint16_t pid);
int ts_tracks_preferred(const struct ts_tracks *tracks, int prefer_description);
void ts_tracks_label(const struct ts_tracks *tracks, int index, char *out, size_t size);
const char *ts_tracks_language_name(const char *code);
uint16_t ts_tracks_page_from_decimal(unsigned decimal);

#endif
