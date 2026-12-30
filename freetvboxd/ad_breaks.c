#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ad_breaks.h"

#define SPOT_TOLERANCE_SECONDS 1.0
#define SAME_SILENCE_SECONDS 3.0
#define MIN_SPOTS 3
#define MERGE_GAP_SECONDS 45.0
#define SAME_BREAK_SECONDS 1.0
#define EDL_COMMERCIAL 3
#define EDL_CUT 0
#define EDL_LINE_TEXT 96

static const double spot_lengths[] = {15, 30, 45, 60, 90, 120};

static int is_spot_gap(double gap);
static int keep_chain(const double *first, int length, struct ad_break *breaks, int count,
  int limit);
static const char *next_line(const char *at);
static void copy_line(const char *line, char *out, size_t size);

int ad_breaks_parse_silences(const char *text, struct ad_silence *silences, int limit,
  int *finished) {
  int count = 0;
  *finished = 0;
  for (const char *line = text; line && *line; line = next_line(line)) {
    char one_line[EDL_LINE_TEXT];
    copy_line(line, one_line, sizeof one_line);
    double start = 0;
    double end = 0;
    if (!strncmp(one_line, "END ", 4)) *finished = 1;
    if (sscanf(one_line, "SILENCE %lf %lf", &start, &end) != 2) continue;
    if (end < start || start < 0 || count >= limit) continue;
    silences[count++] = (struct ad_silence){start, end};
  }
  return count;
}

int ad_breaks_find(const struct ad_silence *silences, int count, struct ad_break *breaks,
  int limit) {
  if (count <= 0) return 0;
  double *middles = malloc(sizeof *middles * (size_t)count);
  if (!middles) return 0;
  for (int i = 0; i < count; i++) middles[i] = (silences[i].start + silences[i].end) / 2;
  double *chain = malloc(sizeof *chain * (size_t)count);
  if (!chain) {
    free(middles);
    return 0;
  }
  int found = 0;
  int length = 0;
  chain[length++] = middles[0];
  for (int i = 1; i < count; i++) {
    const double gap = middles[i] - chain[length - 1];
    if (is_spot_gap(gap)) {
      chain[length++] = middles[i];
      continue;
    }
    if (gap < SAME_SILENCE_SECONDS) continue;
    found = keep_chain(chain, length, breaks, found, limit);
    length = 0;
    chain[length++] = middles[i];
  }
  found = keep_chain(chain, length, breaks, found, limit);
  free(chain);
  free(middles);
  return found;
}

int ad_breaks_format_edl(const struct ad_break *breaks, int count, char *out, size_t size) {
  size_t used = 0;
  if (size) out[0] = 0;
  for (int i = 0; i < count; i++) {
    const int written = snprintf(out + used, size - used, "%.2f\t%.2f\t%d\n", breaks[i].start,
      breaks[i].end, EDL_COMMERCIAL);
    if (written < 0 || (size_t)written >= size - used) return 1;
    used += (size_t)written;
  }
  return 0;
}

int ad_breaks_parse_edl(const char *text, struct ad_break *breaks, int limit) {
  int count = 0;
  for (const char *line = text; line && *line && count < limit; line = next_line(line)) {
    char one_line[EDL_LINE_TEXT];
    copy_line(line, one_line, sizeof one_line);
    double start = 0;
    double end = 0;
    int kind = EDL_COMMERCIAL;
    const int fields = sscanf(one_line, "%lf %lf %d", &start, &end, &kind);
    if (fields < 2 || !isfinite(start) || !isfinite(end) || start < 0 || end <= start) continue;
    if (kind != EDL_COMMERCIAL && kind != EDL_CUT) continue;
    if (count && start < breaks[count - 1].end) continue;
    breaks[count++] = (struct ad_break){start, end};
  }
  return count;
}

int ad_breaks_index_at(const struct ad_break *breaks, int count, double position) {
  for (int i = 0; i < count; i++) {
    if (position >= breaks[i].start && position < breaks[i].end) return i;
  }
  return -1;
}

uint64_t ad_breaks_carry_skips(const struct ad_break *old, int old_count, uint64_t skipped,
  const struct ad_break *fresh, int fresh_count) {
  uint64_t carried = 0;
  for (int i = 0; i < fresh_count && i < AD_BREAK_LIMIT; i++) {
    for (int j = 0; j < old_count && j < AD_BREAK_LIMIT; j++) {
      const int same = fabs(fresh[i].start - old[j].start) < SAME_BREAK_SECONDS &&
        fabs(fresh[i].end - old[j].end) < SAME_BREAK_SECONDS;
      if (same && (skipped >> j & 1)) carried |= (uint64_t)1 << i;
    }
  }
  return carried;
}

int ad_breaks_edl_path(const char *recording_path, char *out, size_t size) {
  const char *slash = strrchr(recording_path, '/');
  const char *dot = strrchr(recording_path, '.');
  const size_t stem = dot && (!slash || dot > slash) ? (size_t)(dot - recording_path)
    : strlen(recording_path);
  if (!stem) return 1;
  const int written = snprintf(out, size, "%.*s.edl", (int)stem, recording_path);
  return written < 0 || (size_t)written >= size;
}

static int is_spot_gap(double gap) {
  for (size_t i = 0; i < sizeof spot_lengths / sizeof spot_lengths[0]; i++) {
    if (fabs(gap - spot_lengths[i]) <= SPOT_TOLERANCE_SECONDS) return 1;
  }
  return 0;
}

static int keep_chain(const double *first, int length, struct ad_break *breaks, int count,
  int limit) {
  if (length < MIN_SPOTS) return count;
  const struct ad_break found = {first[0], first[length - 1]};
  if (count && found.start - breaks[count - 1].end <= MERGE_GAP_SECONDS) {
    breaks[count - 1].end = found.end;
    return count;
  }
  if (count >= limit) return count;
  breaks[count] = found;
  return count + 1;
}

static const char *next_line(const char *at) {
  const char *newline = strchr(at, '\n');
  return newline ? newline + 1 : NULL;
}

static void copy_line(const char *line, char *out, size_t size) {
  const char *newline = strchr(line, '\n');
  const size_t length = newline ? (size_t)(newline - line) : strlen(line);
  const size_t kept = length < size - 1 ? length : size - 1;
  memcpy(out, line, kept);
  out[kept] = 0;
}
