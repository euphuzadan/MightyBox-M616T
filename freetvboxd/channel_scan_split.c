#include "channel_scan_rules.h"
#include "channel_scan_split.h"

static int as_old_as(const struct channel_scan_part *part, int64_t oldest);
static int comes_first(const struct channel_scan_part *a, const struct channel_scan_part *b);

int channel_scan_part_that_stays(const struct channel_scan_part *parts, int count) {
  if (count <= 0) return -1;
  int64_t oldest = parts[0].created;
  for (int i = 1; i < count; i++) if (parts[i].created < oldest) oldest = parts[i].created;
  int strongest = 0;
  for (int i = 0; i < count; i++) {
    if (as_old_as(&parts[i], oldest) && parts[i].strength_percent > strongest) {
      strongest = parts[i].strength_percent;
    }
  }
  int stays = -1;
  for (int i = 0; i < count; i++) {
    if (!as_old_as(&parts[i], oldest)) continue;
    if (parts[i].strength_percent <= strongest - CHANNEL_SCAN_SAME_POINTS) continue;
    if (stays < 0 || comes_first(&parts[i], &parts[stays])) stays = i;
  }
  return stays;
}

static int as_old_as(const struct channel_scan_part *part, int64_t oldest) {
  return part->created - oldest <= CHANNEL_SCAN_SAME_AGE_SECONDS;
}

static int comes_first(const struct channel_scan_part *a, const struct channel_scan_part *b) {
  if (a->number != b->number) return a->number > 0 && (b->number <= 0 || a->number < b->number);
  if (a->frequency_hz != b->frequency_hz) return a->frequency_hz < b->frequency_hz;
  return a->sid < b->sid;
}
