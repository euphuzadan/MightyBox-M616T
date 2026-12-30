#ifndef FREETVBOX_AD_BREAKS_H
#define FREETVBOX_AD_BREAKS_H

#include <stddef.h>
#include <stdint.h>

#define AD_SILENCE_LIMIT 4000
#define AD_BREAK_LIMIT 64

struct ad_silence {
  double start;
  double end;
};

struct ad_break {
  double start;
  double end;
};

int ad_breaks_parse_silences(const char *text, struct ad_silence *silences, int limit,
  int *finished);
int ad_breaks_find(const struct ad_silence *silences, int count, struct ad_break *breaks,
  int limit);
int ad_breaks_format_edl(const struct ad_break *breaks, int count, char *out, size_t size);
int ad_breaks_parse_edl(const char *text, struct ad_break *breaks, int limit);
int ad_breaks_index_at(const struct ad_break *breaks, int count, double position);
uint64_t ad_breaks_carry_skips(const struct ad_break *old, int old_count, uint64_t skipped,
  const struct ad_break *fresh, int fresh_count);
int ad_breaks_edl_path(const char *recording_path, char *out, size_t size);

#endif
