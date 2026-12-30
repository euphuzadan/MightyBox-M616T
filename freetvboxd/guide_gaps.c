#include <stdio.h>
#include <string.h>
#include "guide_gaps.h"

struct listing {
  const struct tvh_guide_channel *channels;
  const unsigned char *has_programmes;
  int count;
};

static int keep_listed(struct signal_channel *channels, int count, const struct listing *listing);
static int listed_at(const char *uuid, const struct listing *listing);
static int has_guide(uint32_t frequency_hz, const struct signal_channel *channels, int count,
  const struct listing *listing);
static void add_gap(struct ui_guide_gaps *gaps, const struct ui_signal_group *group);

struct ui_guide_gaps guide_gaps_of(struct signal_channel *channels, int count,
  const struct tvh_guide_channel *listed, const unsigned char *has_programmes, int listed_count) {
  static struct ui_signal_group groups[UI_SIGNAL_GROUPS];
  const struct listing listing = {listed, has_programmes, listed_count};
  struct ui_guide_gaps gaps = {0};
  const int kept = keep_listed(channels, count, &listing);
  const int filled = signal_groups_of(channels, kept, groups, UI_SIGNAL_GROUPS);
  for (int i = 0; i < filled; i++) {
    if (!has_guide(groups[i].frequency_hz, channels, kept, &listing)) add_gap(&gaps, &groups[i]);
  }
  return gaps;
}

static int keep_listed(struct signal_channel *channels, int count, const struct listing *listing) {
  int kept = 0;
  for (int i = 0; i < count; i++) {
    if (listed_at(channels[i].uuid, listing) >= 0) channels[kept++] = channels[i];
  }
  return kept;
}

static int listed_at(const char *uuid, const struct listing *listing) {
  for (int i = 0; i < listing->count; i++) {
    if (!strcmp(listing->channels[i].uuid, uuid)) return i;
  }
  return -1;
}

static int has_guide(uint32_t frequency_hz, const struct signal_channel *channels, int count,
  const struct listing *listing) {
  for (int i = 0; i < count; i++) {
    if (channels[i].frequency_hz != frequency_hz) continue;
    if (listing->has_programmes[listed_at(channels[i].uuid, listing)]) return 1;
  }
  return 0;
}

static void add_gap(struct ui_guide_gaps *gaps, const struct ui_signal_group *group) {
  if (gaps->networks < UI_GUIDE_GAP_NAMES) {
    snprintf(gaps->names[gaps->networks], sizeof gaps->names[0], "%s", group->name);
  }
  gaps->networks++;
  gaps->channels += group->channels;
}
