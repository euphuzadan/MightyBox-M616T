#include "region-samples.h"

#define COUNT_REGION(list) ((int)(sizeof(list) / sizeof *(list)))
#define REGION_CHANNELS 160

static struct region_channel region_list[REGION_CHANNELS];
static int region_count;
static struct ui_guide region_guide;
static struct ui_guide_event region_events[REGION_CHANNELS * 16];

static void clear_region_list(void) {
  region_count = 0;
}

static void add_region_channel(struct region_channel channel) {
  int at = region_count++;
  for (; at > 0 && region_list[at - 1].number > channel.number; at--) {
    region_list[at] = region_list[at - 1];
  }
  region_list[at] = channel;
}

static void add_sydney(int joined) {
  for (int i = 0; i < COUNT_REGION(sydney_channels); i++) {
    int same_name = 0;
    for (int j = 0; j < i; j++) {
      same_name |= !strcmp(sydney_channels[j].name, sydney_channels[i].name);
    }
    if (!joined || !same_name) add_region_channel(sydney_channels[i]);
  }
}

static void add_wollongong(void) {
  for (int i = 0; i < COUNT_REGION(wollongong_channels); i++) {
    add_region_channel(wollongong_channels[i]);
  }
}

static int sample_channel_at(int number) {
  for (int i = 0; i < (int)SAMPLE_CHANNELS; i++) if (sample_channels[i].number == number) return i;
  return -1;
}

static int add_region_events(int channel, int like) {
  const int sample = sample_channel_at(like);
  if (sample < 0) return 0;
  const struct ui_guide_channel *from = &sample_guide.channels[sample];
  int added = 0;
  for (int i = 0; i < from->event_count && i < 16; i++) {
    struct ui_guide_event *event = &region_events[region_guide.event_count++];
    *event = sample_guide.events[from->first_event + i];
    event->channel = (uint16_t)channel;
    event->id = 900000u + (uint32_t)region_guide.event_count;
    added++;
  }
  return added;
}

static void show_now(struct ui_channel *channel, int sample) {
  if (sample < 0) return;
  const struct ui_guide_channel *from = &sample_guide.channels[sample];
  for (int i = 0; i < from->event_count; i++) {
    const struct ui_guide_event *event = &sample_guide.events[from->first_event + i];
    if (event->start > SAMPLE_NOW || event->stop <= SAMPLE_NOW) continue;
    snprintf(channel->now, sizeof channel->now, "Now: %s", sample_guide.text + event->title);
    channel->now_start = event->start;
    channel->now_stop = event->stop;
  }
}

static void show_region_list(void) {
  static struct ui_channel channels[REGION_CHANNELS];
  build_sample_guide();
  region_guide = sample_guide;
  region_guide.channel_count = 0;
  region_guide.event_count = 0;
  region_guide.events = region_events;
  for (int i = 0; i < region_count; i++) {
    const struct region_channel *from = &region_list[i];
    channels[i] = (struct ui_channel){.number = from->number, .radio = from->radio,
      .definition = from->hd ? UI_DEFINITION_HD : UI_DEFINITION_SD};
    snprintf(channels[i].name, sizeof channels[i].name, "%s", from->name);
    snprintf(channels[i].uuid, sizeof channels[i].uuid, "%032x", from->number);
    if (from->radio) continue;
    const int at = region_guide.channel_count++;
    struct ui_guide_channel *row = &region_guide.channels[at];
    row->number = from->number;
    snprintf(row->name, sizeof row->name, "%s", from->name);
    show_now(&channels[i], sample_channel_at(from->like));
    row->first_event = region_guide.event_count;
    row->event_count = add_region_events(at, from->like);
    if (!row->event_count) row->first_event = -1;
  }
  ui_set_channels(channels, region_count);
  ui_set_guide(&region_guide);
}

static int tv_row_of(int number) {
  int row = 0;
  for (int i = 0; i < region_count; i++) {
    if (region_list[i].number == number) return row;
    row += !region_list[i].radio;
  }
  return 0;
}

static void start_at_first_channel(void) {
  static struct region_channel kept[REGION_CHANNELS];
  const int count = region_count;
  memcpy(kept, region_list, sizeof kept);
  region_count = 1;
  show_region_list();
  for (enum rail_section section = RAIL_LIVE; section <= RAIL_GUIDE; section++) {
    ui_show_home();
    go_to_rail(section);
    press(UI_KEY_RIGHT, 1);
  }
  memcpy(region_list, kept, sizeof kept);
  region_count = count;
  show_region_list();
}

static void capture_region_live(lv_display_t *display, const char *directory, const char *name,
  int number) {
  start_at_first_channel();
  ui_show_home();
  go_to_rail(RAIL_LIVE);
  press(UI_KEY_RIGHT, 1);
  press(UI_KEY_DOWN, tv_row_of(number));
  capture(display, directory, name);
}

static void capture_region_guide(lv_display_t *display, const char *directory, const char *name,
  int number) {
  start_at_first_channel();
  ui_show_home();
  go_to_rail(RAIL_GUIDE);
  press(UI_KEY_RIGHT, 1);
  press(UI_KEY_DOWN, tv_row_of(number));
  capture(display, directory, name);
}

static void capture_region_result(lv_display_t *display, const char *directory, const char *name,
  struct ui_channel_scan_status scan) {
  struct ui_status status = sample_status();
  scan.stage = UI_CHANNEL_SCAN_DONE;
  status.channel_scan = scan;
  ui_show_home();
  open_scan_with(&status);
  capture(display, directory, name);
}

static void expect_scan_words(struct ui_channel_scan_status scan, const char *title,
  const char *detail) {
  struct ui_status status = sample_status();
  struct ui_scan_result result;
  scan.stage = UI_CHANNEL_SCAN_DONE;
  status.channel_scan = scan;
  ui_update(&status);
  ui_settings_scan_result(&result);
  if (!strcmp(result.title, title) && !strcmp(result.detail, detail)) return;
  printf("scan words: \"%s\" \"%s\"\n", result.title, result.detail);
  expect(0, detail);
}

static void check_number_words(void) {
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 57, .channels_after = 92,
    .channels_renumbered = 13, .first_new_number = 350}, "35 new channels",
    "13 of them start at 350, because you already have channels with their usual numbers.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 57, .channels_after = 58,
    .channels_renumbered = 1, .first_new_number = 363}, "1 new channel",
    "1 of them is at 363, because you already have a channel with its usual number.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 92, .channels_after = 92,
    .channels_renumbered = 13, .listed_renumbered = 13, .first_new_number = 350}, "Scan finished",
    "13 channels now start at 350, because other channels have their usual numbers.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 92, .channels_after = 97,
    .channels_renumbered = 1, .listed_renumbered = 1, .first_new_number = 350}, "5 new channels",
    "1 channel is now at 350, because another channel has its usual number.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 57, .channels_after = 97,
    .channels_renumbered = 4, .renumbered_beside_new = 1, .first_new_number = 350}, "40 new channels",
    "4 of them start at 350, because other channels have their usual numbers.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 57, .channels_after = 57,
    .channels_replaced = 1}, "Scan finished", "");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 600, .channels_after = 602,
    .numbers_shared = 2}, "2 new channels",
    "2 channels share their number with another channel, because 350 to 799 are all in use.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 600, .channels_after = 601,
    .numbers_shared = 1}, "1 new channel",
    "1 channel shares its number with another channel, because 350 to 799 are all in use.");
  expect_scan_words((struct ui_channel_scan_status){.channels_after = 92, .channels_renumbered = 13,
    .first_new_number = 350}, "92 channels found",
    "13 of them start at 350, because other channels have their usual numbers.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 50, .channels_after = 57,
    .channels_separated = 7}, "7 new channels",
    "7 of them share a name with another channel, so they were left out before.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 50, .channels_after = 50,
    .channels_separated = 1}, "Scan finished",
    "1 channel shares a name with another channel, so it was left out before.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 50, .channels_after = 50,
    .channels_in_use = 1}, "No new channels",
    "1 channel was in use, so it wasn't updated. Scan again when nothing is playing.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 57, .channels_after = 92,
    .channels_renumbered = 13, .first_new_number = 350, .faint_added = 5}, "35 new channels",
    "13 of them start at 350, because you already have channels with their usual numbers. "
    "5 new channel groups have a weak signal and may break up.");
  expect_scan_words((struct ui_channel_scan_status){.channels_before = 50, .channels_after = 50,
    .channels_in_use = 2}, "No new channels",
    "2 channels were in use, so they weren't updated. Scan again when nothing is playing.");
}

static int check_second_region(lv_display_t *display, const char *directory) {
  show_clock(SAMPLE_NOW, 0);
  clear_region_list();
  add_sydney(1);
  expect(region_count == 50, "second region: a list joined by name has 50 channels");
  capture_region_live(display, directory, "region-1-joined-50", 74);
  clear_region_list();
  add_sydney(0);
  expect(region_count == 57, "second region: a list with each broadcast has 57 channels");
  capture_region_live(display, directory, "region-2-separate-57", 74);
  add_wollongong();
  capture_region_live(display, directory, "region-3-live-350", 354);
  capture_region_guide(display, directory, "region-4-guide-350", 354);
  capture_region_result(display, directory, "region-5-result-second-region",
    (struct ui_channel_scan_status){.channels_before = 57, .channels_after = 92,
      .channels_renumbered = 13, .first_new_number = 350});
  check_number_words();
  capture_region_result(display, directory, "region-6-result-separate",
    (struct ui_channel_scan_status){.channels_before = 50, .channels_after = 57,
      .channels_separated = 7});
  capture_region_result(display, directory, "region-7-result-all",
    (struct ui_channel_scan_status){.channels_before = 57, .channels_after = 92,
      .channels_separated = 2, .channels_renumbered = 13, .first_new_number = 350, .channels_in_use = 1, .faint_added = 5,
      .weak_count = 1});
  capture_region_result(display, directory, "region-8-result-listed",
    (struct ui_channel_scan_status){.channels_before = 114, .channels_after = 114,
      .channels_renumbered = 13, .listed_renumbered = 13, .first_new_number = 350});
  capture_region_result(display, directory, "region-9-result-beside-new",
    (struct ui_channel_scan_status){.channels_before = 57, .channels_after = 128,
      .channels_renumbered = 26, .renumbered_beside_new = 4, .first_new_number = 350});
  capture_region_result(display, directory, "region-10-result-shared",
    (struct ui_channel_scan_status){.channels_before = 600, .channels_after = 602,
      .numbers_shared = 2});
  capture_region_result(display, directory, "region-11-result-replaced",
    (struct ui_channel_scan_status){.channels_before = 57, .channels_after = 57,
      .channels_replaced = 1});
  return failures != 0;
}
