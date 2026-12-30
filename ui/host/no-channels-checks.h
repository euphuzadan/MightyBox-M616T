static void open_scan_with(struct ui_status *status) {
  ui_update(status);
  open_settings_group(SETTINGS_CHANNELS);
  open_channel_scan_page();
}

#include "channel-wait-checks.h"

static int check_no_channels(lv_display_t *display, const char *directory) {
  check_channel_wait(display, directory);
  check_first_scan_page(display, directory);
  check_scan_page_stop(display, directory);
  check_second_scan_progress();
  go_to_rail(RAIL_LIVE);
  struct ui_status status = sample_status();
  ui_show_home();
  ui_set_games_menu(1);
  ui_set_channels(NULL, 0);
  ui_update(&status);
  expect(text_starts_shown(lv_screen_active(), "Loading channels"),
    "no channels: Live TV does not say that there are none before the list is read");
  status.no_tv_channels = 1;
  status.signal.count = 0;
  status.sensors.guide_days = -1;
  ui_update(&status);
  capture(display, directory, "no-channels-1-live-tv");
  expect(text_starts_shown(lv_screen_active(), "No TV channels"),
    "no channels: Live TV says so");
  expect(text_starts_shown(lv_screen_active(), "For TV, connect an aerial"),
    "no channels: Live TV says how to get them");
  expect(text_starts_shown(lv_screen_active(), "Games"), "no channels: the menu has Games");
  status.channel_scan.stage = UI_CHANNEL_SCAN_CHECKING_FREQUENCIES;
  status.channel_scan.frequencies_checked = 12;
  status.channel_scan.frequencies_total = 32;
  ui_update(&status);
  capture(display, directory, "no-channels-2-live-tv-scanning");
  expect(text_starts_shown(lv_screen_active(), "Scanning for channels"),
    "no channels: Live TV says that a scan runs");
  status.channel_scan.stage = UI_CHANNEL_SCAN_DONE;
  status.channel_scan.no_signal = 1;
  status.channel_scan.stage = UI_CHANNEL_SCAN_IDLE;
  ui_update(&status);
  static const struct ui_guide empty_guide;
  ui_set_guide(&empty_guide);
  press(UI_KEY_DOWN, 1);
  capture(display, directory, "no-channels-7-guide");
  expect(text_starts_shown(lv_screen_active(), "For TV, connect an aerial"),
    "no channels: Guide says how to get them");
  status.channel_scan.stage = UI_CHANNEL_SCAN_DONE;
  ui_set_games_menu(0);
  open_scan_with(&status);
  expect(text_starts_shown(lv_screen_active(), "No TV signal"),
    "no channels: a scan with no signal says so first");
  capture(display, directory, "no-channels-3-scan-no-signal");
  expect(text_starts_shown(lv_screen_active(), "Check the aerial cable, then scan"),
    "no channels: a scan with no signal names the aerial cable");
  status.channel_scan.channels_before = 38;
  status.channel_scan.channels_after = 38;
  ui_update(&status);
  capture(display, directory, "no-channels-4-scan-channels-stay");
  expect(text_starts_shown(lv_screen_active(), "Your channels stay in the list"),
    "a scan with no signal says that the channels stay");
  status.channel_scan.stage = UI_CHANNEL_SCAN_IDLE;
  ui_update(&status);
  ui_show_home();
  open_settings_group(SETTINGS_SYSTEM);
  open_settings_row(ROW_STATUS, "Status");
  capture(display, directory, "no-channels-5-status");
  press(UI_KEY_OK, 1);
  capture(display, directory, "no-channels-6-signal");
  expect(text_starts_shown(lv_screen_active(), UI_SCAN_PATH), "no channels: Signal has the way to the scan");
  return failures != 0;
}
