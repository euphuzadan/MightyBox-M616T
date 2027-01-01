#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "channel_scan_channels.h"
#include "channel_scan_move.h"
#include "channel_scan_numbers.h"
#include "channel_scan_offered.h"
#include "channel_scan_readings.h"
#include "channel_scan_split.h"
#include "durable_file.h"
#include "freetvboxd.h"
#include "hidden_channels.h"
#include "monotonic.h"
#include "parental.h"
#include "tvh.h"
#include "tvh_node.h"

#define CHANNELS_PATH "/api/channel/grid?all=1&limit=2000"
#define SERVICES_PATH "/api/mpegts/service/grid?limit=2000"
#define SAVE_PATH "/api/idnode/save"
#define CREATE_PATH "/api/channel/create"
#define PART_LIMIT 16
#define RECORDER_SAVE_SECONDS 5
#define RADIO_SERVICE 2
#define RADIO_SERVICE_ADVANCED 10

struct lists {
  cJSON *channels;
  cJSON *services;
  const struct channel_scan_mux *muxes;
  int mux_count;
};

static char listed_before[CHANNEL_SCAN_CHANNEL_LIMIT][40];
static int listed_count;
static int listed_known;
static char waiting[CHANNEL_SCAN_CHANNEL_LIMIT][40];
static int waiting_count;

struct replacement {
  const cJSON *channel;
  const cJSON *old;
  const cJSON *service;
};

static int read_lists(struct lists *lists, const struct channel_scan_mux *muxes, int count);
static void free_lists(struct lists *lists);
static const cJSON *entries_of(const cJSON *grid);
static const cJSON *service_named(const struct lists *lists, const char *uuid);
static const cJSON *channel_named(const struct lists *lists, const char *uuid);
static int move_to_arrival(const struct lists *lists, const char *uuid, const char *left,
  const char *arrival);
static const struct channel_scan_mux *mux_of(const struct lists *lists, const cJSON *service);
static int has_channel(const cJSON *service);
static int is_radio(const cJSON *service);
static int usable(const cJSON *service);
static int enabled(const cJSON *channel);
static int parts_of(const struct lists *lists, const cJSON *channel, const cJSON **out);
static int joined_by_name(const struct lists *lists, const cJSON *const *parts, int count);
static int same_broadcast(const struct lists *lists, const cJSON *a, const cJSON *b);
static int shares_a_number(const struct lists *lists, const cJSON *channel);
static const cJSON *new_transmitter_for(const struct lists *lists, const cJSON *channel,
  const char *const *taken, int taken_count);
static int on_dead_frequencies(const struct lists *lists, const cJSON *channel);
static const cJSON *channel_to_replace(const struct lists *lists, const cJSON *service,
  const struct replacement *planned, int count, const cJSON **old);
static const cJSON *part_replaced_by(const struct lists *lists, const cJSON *const *parts,
  int count, const cJSON *service);
static int is_planned(const struct replacement *planned, int count, const cJSON *channel);
static int left_the_air(const struct lists *lists, const cJSON *service);
static int seen_together(const cJSON *a, const cJSON *b);
static int same_place(const cJSON *a, const cJSON *b);
static int all_left_the_air(const struct lists *lists, const cJSON *const *parts, int count);
static int drop_replaced_parts(const struct lists *lists, const cJSON *const *parts, int count,
  const cJSON **kept);
static int is_replaced(const struct lists *lists, const cJSON *part, const cJSON *const *parts,
  int count);
static int one_may_have_left(const cJSON *const *parts, int count);
static void forget_new_channels(const struct lists *lists);
static int64_t ends_after(int seconds);
static int part_to_keep(const struct lists *lists, const cJSON *const *kept, int kept_count,
  const cJSON *const *parts, int count);
static int64_t age_of(const cJSON *service, const cJSON *const *parts, int count);
static int save_one_service(const cJSON *channel, const cJSON *service);
static int every_part_is_clean(const struct lists *lists, const cJSON *const *parts, int count);
static int streams_elsewhere(const struct lists *lists, const cJSON *const *parts, int count);
static int split_channel(const struct lists *lists, const cJSON *channel,
  const cJSON *const *parts, int count, int stays);
static int give_own_channel(const struct lists *lists, const cJSON *old, const cJSON *service,
  int *added);
static int own_channel_of(const cJSON *service, const char *old, char *out, size_t size);
static int block_unlisted_channels(const struct lists *lists);
static int finish_switched_off(const struct lists *lists, const cJSON *channel,
  const cJSON *service);
static const cJSON *blocked_station(const struct lists *lists, const cJSON *service);
static int carries_station(const struct lists *lists, const cJSON *channel, const cJSON *service);
static struct channel_scan_service facts_of(const cJSON *service);
static int create_hidden_channel(const struct lists *lists, const cJSON *old,
  const cJSON *service);
static const cJSON *tags_for(const struct lists *lists, const cJSON *old, const cJSON *service);
static int copy_limits(const cJSON *old, const char *uuid, const cJSON *service);
static int enable(const char *uuid);
static int describe(const struct lists *lists, const cJSON *channel, const cJSON *bookings,
  int moved_house, struct channel_scan_numbered *out);
static int was_listed(const char *uuid);
static int keeper_is_listed(const struct channel_scan_numbered *channels, int count, int number);
static int read_numbers(const struct lists *lists, int *out, int limit);
static void keep_hidden_entries(const struct lists *lists);
static int save_number(const char *uuid, int number);
static int whole_number(const cJSON *channel);
static int in_memory(const struct lists *lists, const cJSON *channel);

void channel_scan_remember_channels(const struct channel_scan_mux *muxes, int count) {
  listed_count = 0;
  struct lists lists;
  listed_known = !read_lists(&lists, muxes, count);
  if (!listed_known) return;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists.channels)) {
    if (listed_count == CHANNEL_SCAN_CHANNEL_LIMIT) break;
    if (!enabled(channel) || !in_memory(&lists, channel)) continue;
    snprintf(listed_before[listed_count++], sizeof listed_before[0], "%s",
      tvh_string(channel, "uuid"));
  }
  free_lists(&lists);
}

int channel_scan_needs_home_signals(const struct channel_scan_mux *muxes, int count) {
  int homes = 0;
  int scanned = 0;
  for (int i = 0; i < count; i++) {
    homes += muxes[i].channels > 0;
    scanned += muxes[i].channels > 0 && muxes[i].scanned_ok;
  }
  if (!homes) return 0;
  if (!scanned) return 1;
  struct lists lists;
  if (read_lists(&lists, muxes, count)) return 0;
  int needed = 0;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists.channels)) {
    const cJSON *parts[PART_LIMIT];
    const int part_count = parts_of(&lists, channel, parts);
    needed |= joined_by_name(&lists, parts, part_count) || shares_a_number(&lists, channel);
  }
  free_lists(&lists);
  return needed;
}

int channel_scan_follow_transmitter(const struct channel_scan_mux *muxes, int count,
  const char *plan) {
  struct lists lists;
  if (read_lists(&lists, muxes, count)) return -1;
  static const char *taken[CHANNEL_SCAN_CHANNEL_LIMIT];
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(plan, temporary, sizeof temporary);
  int planned = 0;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists.channels)) {
    if (planned == CHANNEL_SCAN_CHANNEL_LIMIT) break;
    const cJSON *arrival = new_transmitter_for(&lists, channel, taken, planned);
    if (!arrival) continue;
    taken[planned++] = tvh_string(arrival, "uuid");
    const cJSON *parts[PART_LIMIT];
    const int part_count = parts_of(&lists, channel, parts);
    for (int i = 0; file && i < part_count; i++) {
      fprintf(file, "%s %s %s\n", tvh_string(channel, "uuid"), tvh_string(parts[i], "uuid"),
        tvh_string(arrival, "uuid"));
    }
  }
  free_lists(&lists);
  if (!file || durable_file_commit(file, temporary, plan)) return -1;
  return channel_scan_finish_move(muxes, count, plan) ? -1 : planned;
}

int channel_scan_finish_move(const struct channel_scan_mux *muxes, int count, const char *plan) {
  FILE *file = fopen(plan, "r");
  if (!file) return errno != ENOENT;
  struct lists lists;
  if (read_lists(&lists, muxes, count)) {
    fclose(file);
    return 1;
  }
  int failed = 0;
  char ids[3][40];
  while (fscanf(file, "%39s %39s %39s", ids[0], ids[1], ids[2]) == 3) {
    failed |= move_to_arrival(&lists, ids[0], ids[1], ids[2]);
  }
  failed |= ferror(file) != 0;
  fclose(file);
  free_lists(&lists);
  failed |= channel_scan_offered_save_loaded();
  if (failed) return 1;
  sleep(RECORDER_SAVE_SECONDS);
  sync();
  return remove(plan);
}

static int move_to_arrival(const struct lists *lists, const char *uuid, const char *left,
  const char *arrival) {
  const cJSON *channel = channel_named(lists, uuid);
  const cJSON *old = service_named(lists, left);
  const cJSON *service = service_named(lists, arrival);
  const struct channel_scan_mux *mux = service ? mux_of(lists, service) : NULL;
  if (!channel || !mux) return 0;
  if (save_one_service(channel, service) && save_one_service(channel, service)) return 1;
  if (old && mux_of(lists, old)) {
    channel_scan_offered_forget(mux_of(lists, old), (int)tvh_number(old, "sid"));
  }
  channel_scan_offered_note(mux, (int)tvh_number(service, "sid"));
  printf("FREETVBOXD CHANNEL SCAN FOLLOW UUID=%s NUMBER=%d TO=%u\n", uuid, whole_number(channel),
    mux->frequency_hz);
  return 0;
}

int channel_scan_follow_new_ids(const struct channel_scan_mux *muxes, int count) {
  static struct replacement planned[CHANNEL_SCAN_CHANNEL_LIMIT];
  struct lists lists;
  waiting_count = 0;
  if (read_lists(&lists, muxes, count)) return -1;
  int found = 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, entries_of(lists.services)) {
    if (found == CHANNEL_SCAN_CHANNEL_LIMIT) break;
    const cJSON *old = NULL;
    const cJSON *channel = channel_to_replace(&lists, service, planned, found, &old);
    if (!channel) continue;
    planned[found++] = (struct replacement){channel, old, service};
    channel_scan_offered_note(mux_of(&lists, old), (int)tvh_number(old, "sid"));
    channel_scan_offered_note(mux_of(&lists, service), (int)tvh_number(service, "sid"));
  }
  if (found && channel_scan_offered_save_loaded()) {
    printf("FREETVBOXD CHANNEL SCAN MEMORY FAILED\n");
  }
  int failed = 0;
  for (int i = 0; i < found; i++) {
    const int refused = save_one_service(planned[i].channel, planned[i].service);
    failed |= refused;
    printf("FREETVBOXD CHANNEL SCAN REPLACE UUID=%s FROM_SID=%d TO_SID=%d RC=%d\n",
      tvh_string(planned[i].channel, "uuid"), (int)tvh_number(planned[i].old, "sid"),
      (int)tvh_number(planned[i].service, "sid"), refused);
  }
  free_lists(&lists);
  return failed ? -1 : found;
}

int channel_scan_add_blocked(const struct channel_scan_mux *muxes, int count, cJSON *services) {
  if (parental_read_again()) {
    printf("FREETVBOXD CHANNEL SCAN BLOCKED UNREADABLE=1\n");
    return cJSON_GetArraySize(services) > 0;
  }
  if (!parental_blocked_count()) return 0;
  struct lists lists;
  if (read_lists(&lists, muxes, count)) return 1;
  int failed = block_unlisted_channels(&lists);
  int added = 0;
  for (int i = cJSON_GetArraySize(services) - 1; i >= 0; i--) {
    const cJSON *service = service_named(&lists, cJSON_GetArrayItem(services, i)->valuestring);
    const cJSON *old = service ? blocked_station(&lists, service) : NULL;
    if (!old) continue;
    failed |= give_own_channel(&lists, old, service, &added);
    cJSON_DeleteItemFromArray(services, i);
  }
  free_lists(&lists);
  if (added || failed) {
    printf("FREETVBOXD CHANNEL SCAN BLOCKED ADDED=%d RC=%d\n", added, failed);
  }
  return failed;
}

int channel_scan_new_id_waits(const char *service) {
  for (int i = 0; i < waiting_count; i++) if (!strcmp(waiting[i], service)) return 1;
  return 0;
}

int channel_scan_split_joined(const struct channel_scan_mux *muxes, int count,
  struct channel_scan_split_result *result) {
  *result = (struct channel_scan_split_result){0};
  struct lists lists;
  if (read_lists(&lists, muxes, count)) return 1;
  forget_new_channels(&lists);
  const int64_t ends = ends_after(CHANNEL_SCAN_SPLIT_SECONDS);
  int failed = 0;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists.channels)) {
    const cJSON *parts[PART_LIMIT];
    const cJSON *kept[PART_LIMIT];
    const int part_count = parts_of(&lists, channel, parts);
    if (!enabled(channel) || !joined_by_name(&lists, parts, part_count)) continue;
    const int kept_count = drop_replaced_parts(&lists, parts, part_count, kept);
    if (monotonic_ms() >= ends) {
      printf("FREETVBOXD CHANNEL SCAN SPLIT UUID=%s WAITS=time\n", tvh_string(channel, "uuid"));
      continue;
    }
    if (one_may_have_left(kept, kept_count)) {
      printf("FREETVBOXD CHANNEL SCAN SPLIT UUID=%s WAITS=new_id\n", tvh_string(channel, "uuid"));
      continue;
    }
    if (kept_count > 1 && !every_part_is_clean(&lists, kept, kept_count)) {
      printf("FREETVBOXD CHANNEL SCAN SPLIT UUID=%s WAITS=signal\n", tvh_string(channel, "uuid"));
      continue;
    }
    if (streams_elsewhere(&lists, parts, part_count)) {
      result->in_use++;
      printf("FREETVBOXD CHANNEL SCAN SPLIT UUID=%s WAITS=in_use\n", tvh_string(channel, "uuid"));
      continue;
    }
    const int stays = part_to_keep(&lists, kept, kept_count, parts, part_count);
    const int separated = split_channel(&lists, channel, kept, kept_count, stays);
    if (separated < 0) failed = 1;
    else {
      result->separated += separated;
      result->replaced += kept_count < part_count;
    }
  }
  free_lists(&lists);
  return failed;
}

int channel_scan_number_channels(const struct channel_scan_mux *muxes, int count, int moved_house,
  struct channel_scan_number_result *result) {
  *result = (struct channel_scan_number_result){0};
  struct lists lists;
  if (!listed_known || read_lists(&lists, muxes, count)) return 1;
  cJSON *bookings = channel_scan_booked_channels();
  if (!bookings) {
    free_lists(&lists);
    return 1;
  }
  static struct channel_scan_numbered channels[CHANNEL_SCAN_CHANNEL_LIMIT];
  static int numbers[4 * CHANNEL_SCAN_CHANNEL_LIMIT];
  int described = 0;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists.channels)) {
    if (described == CHANNEL_SCAN_CHANNEL_LIMIT) break;
    described += describe(&lists, channel, bookings, moved_house, &channels[described]);
  }
  cJSON_Delete(bookings);
  const int number_count = read_numbers(&lists, numbers, (int)(sizeof numbers / sizeof *numbers));
  const int to_move = channel_scan_number(channels, described, numbers, number_count,
    &result->shared);
  if (to_move) keep_hidden_entries(&lists);
  const int64_t ends = ends_after(CHANNEL_SCAN_RENUMBER_SECONDS);
  int failed = 0;
  for (int i = 0; i < described; i++) {
    if (!channels[i].new_number) continue;
    const int refused = monotonic_ms() >= ends || save_number(channels[i].uuid, channels[i].new_number);
    failed |= refused;
    if (!refused) {
      result->moved++;
      result->moved_from_the_list += channels[i].listed_before;
      result->beside_new += !keeper_is_listed(channels, described, channels[i].number);
      if (!result->first_number || channels[i].new_number < result->first_number) {
        result->first_number = channels[i].new_number;
      }
    }
    printf("FREETVBOXD CHANNEL SCAN NUMBER UUID=%s FROM=%d TO=%d RC=%d\n", channels[i].uuid,
      channels[i].number, channels[i].new_number, refused);
  }
  if (result->shared) {
    printf("FREETVBOXD CHANNEL SCAN NUMBERS SHARED=%d\n", result->shared);
  }
  free_lists(&lists);
  return failed;
}

static int read_lists(struct lists *lists, const struct channel_scan_mux *muxes, int count) {
  *lists = (struct lists){tvh_get_json(CHANNELS_PATH), tvh_get_json(SERVICES_PATH), muxes, count};
  if (lists->channels && lists->services) return 0;
  free_lists(lists);
  return 1;
}

static int64_t ends_after(int seconds) {
  return monotonic_ms() + seconds * 1000LL;
}

static void free_lists(struct lists *lists) {
  cJSON_Delete(lists->channels);
  cJSON_Delete(lists->services);
}

static const cJSON *new_transmitter_for(const struct lists *lists, const cJSON *channel,
  const char *const *taken, int taken_count) {
  const cJSON *parts[PART_LIMIT];
  if (!enabled(channel) || !parts_of(lists, channel, parts)) return NULL;
  if (!on_dead_frequencies(lists, channel)) return NULL;
  const cJSON *best = NULL;
  int best_strength = 0;
  const cJSON *service;
  cJSON_ArrayForEach(service, entries_of(lists->services)) {
    const struct channel_scan_mux *mux = mux_of(lists, service);
    if (!mux || mux->channels || has_channel(service) || !usable(service)) continue;
    const struct channel_scan_reading reading = channel_scan_readings_of(mux->frequency_hz);
    if (!mux->scanned_ok || mux->weak || !channel_scan_strong(&reading)) continue;
    const int number = (int)tvh_number(service, "lcn");
    if (number <= 0 || number != (int)tvh_number(parts[0], "lcn")) continue;
    if (is_radio(service) != is_radio(parts[0])) continue;
    if (channel_scan_offered_has(mux, (int)tvh_number(service, "sid"))) continue;
    int used = 0;
    for (int i = 0; i < taken_count; i++) used |= !strcmp(taken[i], tvh_string(service, "uuid"));
    if (used || (best && reading.strength_percent <= best_strength)) continue;
    best = service;
    best_strength = reading.strength_percent;
  }
  return best;
}

static int on_dead_frequencies(const struct lists *lists, const cJSON *channel) {
  const cJSON *parts[PART_LIMIT];
  const int count = parts_of(lists, channel, parts);
  for (int i = 0; i < count; i++) {
    const struct channel_scan_mux *mux = mux_of(lists, parts[i]);
    const struct channel_scan_reading reading = channel_scan_readings_of(mux->frequency_hz);
    if (mux->scanned_ok || !reading.tuner_found || reading.locked) return 0;
  }
  return count > 0;
}

static const cJSON *channel_to_replace(const struct lists *lists, const cJSON *service,
  const struct replacement *planned, int count, const cJSON **old) {
  const struct channel_scan_mux *mux = mux_of(lists, service);
  if (!mux || mux->moved_away || mux->left_alone || has_channel(service)) return NULL;
  if (!usable(service) || left_the_air(lists, service)) return NULL;
  int waits = 0;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists->channels)) {
    const cJSON *parts[PART_LIMIT];
    const int part_count = parts_of(lists, channel, parts);
    *old = part_replaced_by(lists, parts, part_count, service);
    if (!enabled(channel) || !*old || is_planned(planned, count, channel)) continue;
    if (!left_the_air(lists, *old)) waits |= !seen_together(*old, service);
    else if (tvh_number(service, "lcn") <= 0) waits = 1;
    else if (all_left_the_air(lists, parts, part_count)) return channel;
  }
  if (waits && waiting_count < CHANNEL_SCAN_CHANNEL_LIMIT) {
    snprintf(waiting[waiting_count++], sizeof waiting[0], "%s", tvh_string(service, "uuid"));
    printf("FREETVBOXD CHANNEL SCAN NEW_ID SID=%d FREQUENCY=%u WAITS=1\n",
      (int)tvh_number(service, "sid"), mux->frequency_hz);
  }
  return NULL;
}

static const cJSON *part_replaced_by(const struct lists *lists, const cJSON *const *parts,
  int count, const cJSON *service) {
  const int unnumbered = tvh_number(service, "lcn") <= 0;
  for (int i = 0; i < count; i++) {
    if (mux_of(lists, parts[i]) != mux_of(lists, service)) continue;
    if (same_place(parts[i], service)) return parts[i];
    if (unnumbered && tvh_number(parts[i], "lcn") > 0 && is_radio(parts[i]) == is_radio(service) &&
      !strcmp(tvh_string(parts[i], "svcname"), tvh_string(service, "svcname"))) return parts[i];
  }
  return NULL;
}

static int is_planned(const struct replacement *planned, int count, const cJSON *channel) {
  for (int i = 0; i < count; i++) if (planned[i].channel == channel) return 1;
  return 0;
}

static int all_left_the_air(const struct lists *lists, const cJSON *const *parts, int count) {
  for (int i = 0; i < count; i++) if (!left_the_air(lists, parts[i])) return 0;
  return count > 0;
}

static int left_the_air(const struct lists *lists, const cJSON *service) {
  return channel_scan_left_the_air((int64_t)tvh_number(service, "last_seen"),
    mux_of(lists, service));
}

static int seen_together(const cJSON *a, const cJSON *b) {
  const int64_t a_created = (int64_t)tvh_number(a, "created");
  const int64_t b_created = (int64_t)tvh_number(b, "created");
  const cJSON *older = a_created <= b_created ? a : b;
  return channel_scan_seen_together((int64_t)tvh_number(older, "last_seen"),
    a_created <= b_created ? b_created : a_created);
}

static int same_place(const cJSON *a, const cJSON *b) {
  const int number = (int)tvh_number(a, "lcn");
  return number > 0 && number == (int)tvh_number(b, "lcn") && is_radio(a) == is_radio(b) &&
    !strcmp(tvh_string(a, "multiplex_uuid"), tvh_string(b, "multiplex_uuid"));
}

static int save_one_service(const cJSON *channel, const cJSON *service) {
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "uuid", tvh_string(channel, "uuid"));
  cJSON *services = cJSON_AddArrayToObject(node, "services");
  cJSON_AddItemToArray(services, cJSON_CreateString(tvh_string(service, "uuid")));
  const int failed = tvh_post_node(SAVE_PATH, "node", node);
  cJSON_Delete(node);
  return failed;
}

static int every_part_is_clean(const struct lists *lists, const cJSON *const *parts, int count) {
  for (int i = 0; i < count; i++) {
    const struct channel_scan_reading reading =
      channel_scan_readings_of(mux_of(lists, parts[i])->frequency_hz);
    if (!reading.tuner_found || !reading.locked || channel_scan_weak(&reading)) return 0;
  }
  return 1;
}

static int streams_elsewhere(const struct lists *lists, const cJSON *const *parts, int count) {
  for (int i = 0; i < count; i++) {
    if (freetvboxd_frequency_streams(mux_of(lists, parts[i])->frequency_hz)) return 1;
  }
  return 0;
}

static int split_channel(const struct lists *lists, const cJSON *channel,
  const cJSON *const *parts, int count, int stays) {
  int added = 0;
  for (int i = 0; i < count; i++) {
    if (i != stays && give_own_channel(lists, channel, parts[i], &added)) return -1;
  }
  const int failed = save_one_service(channel, parts[stays]);
  printf("FREETVBOXD CHANNEL SCAN SPLIT UUID=%s STAYS=%u SID=%d OTHERS=%d RC=%d\n",
    tvh_string(channel, "uuid"), mux_of(lists, parts[stays])->frequency_hz,
    (int)tvh_number(parts[stays], "sid"), count - 1, failed);
  return failed ? -1 : added;
}

static int part_to_keep(const struct lists *lists, const cJSON *const *kept, int kept_count,
  const cJSON *const *parts, int count) {
  struct channel_scan_part described[PART_LIMIT];
  for (int i = 0; i < kept_count; i++) {
    const uint32_t frequency_hz = mux_of(lists, kept[i])->frequency_hz;
    described[i] = (struct channel_scan_part){age_of(kept[i], parts, count),
      channel_scan_readings_strength(frequency_hz), (int)tvh_number(kept[i], "lcn"),
      frequency_hz, (int)tvh_number(kept[i], "sid")};
  }
  return channel_scan_part_that_stays(described, kept_count);
}

static int64_t age_of(const cJSON *service, const cJSON *const *parts, int count) {
  int64_t created = (int64_t)tvh_number(service, "created");
  for (int i = 0; i < count; i++) {
    const int64_t other = (int64_t)tvh_number(parts[i], "created");
    if (same_place(service, parts[i]) && other < created) created = other;
  }
  return created;
}

static int drop_replaced_parts(const struct lists *lists, const cJSON *const *parts, int count,
  const cJSON **kept) {
  int left = 0;
  for (int i = 0; i < count; i++) {
    if (!is_replaced(lists, parts[i], parts, count)) kept[left++] = parts[i];
  }
  return left;
}

static int is_replaced(const struct lists *lists, const cJSON *part, const cJSON *const *parts,
  int count) {
  if (!left_the_air(lists, part)) return 0;
  for (int i = 0; i < count; i++) {
    if (same_place(part, parts[i]) && !left_the_air(lists, parts[i])) return 1;
  }
  return 0;
}

static int one_may_have_left(const cJSON *const *parts, int count) {
  for (int i = 0; i < count; i++) {
    for (int j = 0; j < i; j++) {
      if (same_place(parts[i], parts[j]) && !seen_together(parts[i], parts[j])) return 1;
    }
  }
  return 0;
}

static void forget_new_channels(const struct lists *lists) {
  int forgotten = 0;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists->channels)) {
    const cJSON *parts[PART_LIMIT];
    const cJSON *kept[PART_LIMIT];
    const int count = parts_of(lists, channel, parts);
    if (!enabled(channel) || !joined_by_name(lists, parts, count)) continue;
    const int kept_count = drop_replaced_parts(lists, parts, count, kept);
    const int stays = part_to_keep(lists, kept, kept_count, parts, count);
    for (int i = 0; i < kept_count; i++) {
      if (i == stays) continue;
      channel_scan_offered_forget(mux_of(lists, kept[i]), (int)tvh_number(kept[i], "sid"));
      forgotten++;
    }
  }
  if (forgotten && channel_scan_offered_save_loaded()) {
    printf("FREETVBOXD CHANNEL SCAN MEMORY FAILED\n");
  }
}

static int give_own_channel(const struct lists *lists, const cJSON *old, const cJSON *service,
  int *added) {
  char own[40];
  int found = own_channel_of(service, tvh_string(old, "uuid"), own, sizeof own);
  if (found < 0) return 1;
  if (!found) {
    if (create_hidden_channel(lists, old, service)) return 1;
    found = own_channel_of(service, tvh_string(old, "uuid"), own, sizeof own);
  }
  if (found <= 0) return 1;
  if (found == 1) return 0;
  if (copy_limits(old, own, service) || enable(own)) return 1;
  (*added)++;
  return 0;
}

static int block_unlisted_channels(const struct lists *lists) {
  int failed = 0;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists->channels)) {
    const char *uuid = tvh_string(channel, "uuid");
    const cJSON *parts[PART_LIMIT];
    if (parts_of(lists, channel, parts) != 1 || in_memory(lists, channel)) continue;
    if (!enabled(channel)) failed |= finish_switched_off(lists, channel, parts[0]);
    else if (!parental_channel_blocked(uuid) && blocked_station(lists, parts[0])) {
      failed |= parental_set_channel_blocked(uuid, 1);
    }
  }
  return failed;
}

static int finish_switched_off(const struct lists *lists, const cJSON *channel,
  const cJSON *service) {
  if (cJSON_GetArraySize(cJSON_GetObjectItem(service, "channel")) != 1) return 0;
  const char *uuid = tvh_string(channel, "uuid");
  if (parental_channel_blocked(uuid)) return enable(uuid);
  const cJSON *old = blocked_station(lists, service);
  return old && (copy_limits(old, uuid, service) || enable(uuid));
}

static const cJSON *blocked_station(const struct lists *lists, const cJSON *service) {
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists->channels)) {
    if (!parental_channel_blocked(tvh_string(channel, "uuid"))) continue;
    if (carries_station(lists, channel, service)) return channel;
  }
  return NULL;
}

static int carries_station(const struct lists *lists, const cJSON *channel, const cJSON *service) {
  const struct channel_scan_service wanted = facts_of(service);
  const struct channel_scan_service shown = {.name = tvh_string(channel, "name")};
  int other_kind = 0;
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItem(channel, "services")) {
    const cJSON *part = cJSON_IsString(item) ? service_named(lists, item->valuestring) : NULL;
    if (!part) continue;
    const struct channel_scan_service own = facts_of(part);
    other_kind = is_radio(part) != is_radio(service);
    if (!other_kind && channel_scan_same_station(&own, &wanted)) return 1;
  }
  return !other_kind && channel_scan_same_station(&shown, &wanted);
}

static struct channel_scan_service facts_of(const cJSON *service) {
  return (struct channel_scan_service){(int)tvh_number(service, "sid"),
    (int)tvh_number(service, "lcn"), tvh_string(service, "svcname")};
}

static int own_channel_of(const cJSON *service, const char *old, char *out, size_t size) {
  cJSON *channels = tvh_get_json(CHANNELS_PATH);
  if (!channels) return -1;
  int found = 0;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(channels)) {
    if (!strcmp(tvh_string(channel, "uuid"), old)) continue;
    const cJSON *item;
    cJSON_ArrayForEach(item, cJSON_GetObjectItem(channel, "services")) {
      if (!cJSON_IsString(item) || strcmp(item->valuestring, tvh_string(service, "uuid"))) continue;
      snprintf(out, size, "%s", tvh_string(channel, "uuid"));
      found = enabled(channel) ? 1 : 2;
    }
  }
  cJSON_Delete(channels);
  return found;
}

static int create_hidden_channel(const struct lists *lists, const cJSON *old,
  const cJSON *service) {
  cJSON *conf = cJSON_CreateObject();
  cJSON_AddBoolToObject(conf, "enabled", 0);
  cJSON *services = cJSON_AddArrayToObject(conf, "services");
  cJSON_AddItemToArray(services, cJSON_CreateString(tvh_string(service, "uuid")));
  cJSON_AddItemToObject(conf, "tags", cJSON_Duplicate(tags_for(lists, old, service), 1));
  const int failed = tvh_post_node(CREATE_PATH, "conf", conf);
  cJSON_Delete(conf);
  return failed;
}

static const cJSON *tags_for(const struct lists *lists, const cJSON *old, const cJSON *service) {
  const int kind = (int)tvh_number(service, "dvb_servicetype");
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists->channels)) {
    const cJSON *parts[PART_LIMIT];
    if (!enabled(channel) || parts_of(lists, channel, parts) != 1) continue;
    const cJSON *tags = cJSON_GetObjectItem(channel, "tags");
    const int same_kind = (int)tvh_number(parts[0], "dvb_servicetype") == kind;
    if (same_kind && cJSON_GetArraySize(tags)) return tags;
  }
  return cJSON_GetObjectItem(old, "tags");
}

static int copy_limits(const cJSON *old, const char *uuid, const cJSON *service) {
  const char *old_uuid = tvh_string(old, "uuid");
  const int hidden = hidden_channels_has(old_uuid, whole_number(old), tvh_string(old, "name"));
  if (hidden && hidden_channels_keep(uuid, (int)tvh_number(service, "lcn"),
    tvh_string(service, "svcname"))) return 1;
  return parental_channel_blocked(old_uuid) && parental_set_channel_blocked(uuid, 1);
}

static int enable(const char *uuid) {
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "uuid", uuid);
  cJSON_AddBoolToObject(node, "enabled", 1);
  const int failed = tvh_post_node(SAVE_PATH, "node", node);
  cJSON_Delete(node);
  return failed;
}

static int describe(const struct lists *lists, const cJSON *channel, const cJSON *bookings,
  int moved_house, struct channel_scan_numbered *out) {
  const int number = whole_number(channel);
  if (!enabled(channel) || number == 0) return 0;
  const char *uuid = tvh_string(channel, "uuid");
  const cJSON *parts[PART_LIMIT];
  const int count = parts_of(lists, channel, parts);
  memset(out, 0, sizeof *out);
  snprintf(out->uuid, sizeof out->uuid, "%s", uuid);
  out->number = number;
  out->hidden = hidden_channels_has(uuid, number, tvh_string(channel, "name"));
  out->in_use = cJSON_GetObjectItemCaseSensitive(bookings, uuid) ||
    channel_scan_in_personal_file(uuid);
  out->gone = moved_house && on_dead_frequencies(lists, channel);
  out->listed_before = was_listed(uuid);
  out->strength_percent = CHANNEL_SCAN_STRENGTH_UNKNOWN;
  for (int i = 0; i < count; i++) {
    const int own = (int)tvh_number(parts[i], "lcn");
    if (own <= 0 || (out->broadcast_number && own >= out->broadcast_number)) continue;
    out->broadcast_number = own;
    out->radio = is_radio(parts[i]);
    out->frequency_hz = mux_of(lists, parts[i])->frequency_hz;
    out->sid = (int)tvh_number(parts[i], "sid");
    out->strength_percent = channel_scan_readings_strength(out->frequency_hz);
  }
  return 1;
}

static int keeper_is_listed(const struct channel_scan_numbered *channels, int count, int number) {
  for (int i = 0; i < count; i++) {
    if (channels[i].number == number && !channels[i].new_number) return channels[i].listed_before;
  }
  return 0;
}

static int was_listed(const char *uuid) {
  for (int i = 0; i < listed_count; i++) if (!strcmp(listed_before[i], uuid)) return 1;
  return 0;
}

static int read_numbers(const struct lists *lists, int *out, int limit) {
  int count = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries_of(lists->channels)) {
    if (count < limit) out[count++] = (int)tvh_number(entry, "number");
  }
  cJSON_ArrayForEach(entry, entries_of(lists->services)) {
    if (count < limit) out[count++] = (int)tvh_number(entry, "lcn");
  }
  return count;
}

static void keep_hidden_entries(const struct lists *lists) {
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists->channels)) {
    const char *uuid = tvh_string(channel, "uuid");
    const char *name = tvh_string(channel, "name");
    const int number = whole_number(channel);
    if (hidden_channels_has(uuid, number, name)) hidden_channels_keep(uuid, number, name);
  }
}

static int save_number(const char *uuid, int number) {
  cJSON *node = cJSON_CreateObject();
  cJSON_AddStringToObject(node, "uuid", uuid);
  cJSON_AddNumberToObject(node, "number", number);
  const int failed = tvh_post_node(SAVE_PATH, "node", node);
  cJSON_Delete(node);
  return failed;
}

static int parts_of(const struct lists *lists, const cJSON *channel, const cJSON **out) {
  int count = 0;
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItem(channel, "services")) {
    const cJSON *service = cJSON_IsString(item) ? service_named(lists, item->valuestring) : NULL;
    if (!service || !mux_of(lists, service) || count == PART_LIMIT) return 0;
    out[count++] = service;
  }
  return count;
}

static int joined_by_name(const struct lists *lists, const cJSON *const *parts, int count) {
  if (count < 2) return 0;
  for (int i = 0; i < count; i++) {
    if (strcmp(tvh_string(parts[i], "svcname"), tvh_string(parts[0], "svcname"))) return 0;
    for (int j = 0; j < i; j++) if (same_broadcast(lists, parts[i], parts[j])) return 0;
  }
  return 1;
}

static int same_broadcast(const struct lists *lists, const cJSON *a, const cJSON *b) {
  return tvh_number(a, "sid") == tvh_number(b, "sid") &&
    channel_scan_same_stream(mux_of(lists, a), mux_of(lists, b));
}

static int shares_a_number(const struct lists *lists, const cJSON *channel) {
  const int number = whole_number(channel);
  if (number <= 0 || !enabled(channel)) return 0;
  const cJSON *other;
  cJSON_ArrayForEach(other, entries_of(lists->channels)) {
    if (other != channel && enabled(other) && whole_number(other) == number) return 1;
  }
  const cJSON *service;
  cJSON_ArrayForEach(service, entries_of(lists->services)) {
    const struct channel_scan_mux *mux = mux_of(lists, service);
    if (!mux || mux->channels || has_channel(service) || !usable(service)) continue;
    if ((int)tvh_number(service, "lcn") == number) return 1;
  }
  return 0;
}

static const cJSON *channel_named(const struct lists *lists, const char *uuid) {
  const cJSON *channel;
  cJSON_ArrayForEach(channel, entries_of(lists->channels)) {
    if (!strcmp(tvh_string(channel, "uuid"), uuid)) return channel;
  }
  return NULL;
}

static const cJSON *service_named(const struct lists *lists, const char *uuid) {
  const cJSON *service;
  cJSON_ArrayForEach(service, entries_of(lists->services)) {
    if (!strcmp(tvh_string(service, "uuid"), uuid)) return service;
  }
  return NULL;
}

static const struct channel_scan_mux *mux_of(const struct lists *lists, const cJSON *service) {
  const char *uuid = tvh_string(service, "multiplex_uuid");
  for (int i = 0; i < lists->mux_count; i++) {
    if (!strcmp(lists->muxes[i].uuid, uuid)) return &lists->muxes[i];
  }
  return NULL;
}

static int has_channel(const cJSON *service) {
  return cJSON_GetArraySize(cJSON_GetObjectItem(service, "channel")) > 0;
}

static int is_radio(const cJSON *service) {
  const int kind = (int)tvh_number(service, "dvb_servicetype");
  return kind == RADIO_SERVICE || kind == RADIO_SERVICE_ADVANCED;
}

static int usable(const cJSON *service) {
  return !cJSON_IsFalse(cJSON_GetObjectItem(service, "enabled")) &&
    !cJSON_IsTrue(cJSON_GetObjectItem(service, "encrypted")) && tvh_string(service, "svcname")[0];
}

static int enabled(const cJSON *channel) {
  return !cJSON_IsFalse(cJSON_GetObjectItem(channel, "enabled"));
}

static int whole_number(const cJSON *channel) {
  const double number = tvh_number(channel, "number");
  return number == (int)number ? (int)number : -1;
}

static int in_memory(const struct lists *lists, const cJSON *channel) {
  int broadcasts = 0;
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItem(channel, "services")) {
    const cJSON *service = cJSON_IsString(item) ? service_named(lists, item->valuestring) : NULL;
    const struct channel_scan_mux *mux = service ? mux_of(lists, service) : NULL;
    if (!mux) continue;
    if (channel_scan_offered_has(mux, (int)tvh_number(service, "sid"))) return 1;
    broadcasts++;
  }
  return !broadcasts;
}

static const cJSON *entries_of(const cJSON *grid) {
  return cJSON_GetObjectItem(grid, "entries");
}
