#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=/tmp/tests-arm
cc="arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -Wno-format-truncation -O2 -static
  -marm -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard"
failures=0

main() {
  mkdir -p $out/build/tests
  rm -rf $out/timeshift && mkdir -p $out/timeshift
  check monotonic_test -Ifreetvboxd freetvboxd/tests/monotonic_test.c freetvboxd/monotonic.c
  check folder_reader_test freetvboxd/tests/folder_reader_test.c
  check chip_watchdog_test -Ifreetvboxd freetvboxd/tests/chip_watchdog_test.c \
    freetvboxd/chip_watchdog_rules.c
  check timeshift_test "-DTIMESHIFT_BASE=\"$out/timeshift\"" -Ifreetvboxd -Iui \
    freetvboxd/tests/timeshift_test.c freetvboxd/timeshift.c freetvboxd/timeshift_rules.c
  check output_format_test -Ifreetvboxd -Iui freetvboxd/tests/output_format_test.c \
    freetvboxd/output_format.c
  check tv_follow_test -Ifreetvboxd -Iui freetvboxd/tests/tv_follow_test.c freetvboxd/tv_follow.c
  check tv_ask_plan_test -Ifreetvboxd -Iui freetvboxd/tests/tv_ask_plan_test.c \
    freetvboxd/tv_ask_plan.c freetvboxd/tv_power_report.c freetvboxd/tv_follow.c
  check cec_test -Ifreetvboxd -Iui freetvboxd/tests/cec_test.c freetvboxd/cec_messages.c \
    freetvboxd/bt_keymap.c freetvboxd/remote.c freetvboxd/monotonic.c
  ln -sfn "$PWD/vendor-harvest" $out/vendor-harvest
  check bluetooth_test -Ifreetvboxd -Iui freetvboxd/tests/bluetooth_test.c freetvboxd/bluetooth.c \
    freetvboxd/bt_bond.c freetvboxd/bt_keymap.c freetvboxd/bt_connect_scan.c \
    freetvboxd/bt_gatt_cache.c freetvboxd/sha256.c freetvboxd/key_dedupe.c freetvboxd/remote.c \
    freetvboxd/monotonic.c
  check bt_command_test -Ifreetvboxd freetvboxd/tests/bt_command_test.c freetvboxd/bt_command.c
  check bt_restart_test -Ifreetvboxd -Iui freetvboxd/tests/bt_restart_test.c \
    freetvboxd/bt_hid_device.c freetvboxd/bt_pad.c freetvboxd/bt_pad_report.c \
    freetvboxd/bt_bond.c freetvboxd/bt_keymap.c freetvboxd/bt_connect_scan.c \
    freetvboxd/sha256.c freetvboxd/bt_gatt_cache.c freetvboxd/bt_device_kind.c \
    freetvboxd/remote.c freetvboxd/voice_clip.c freetvboxd/voice_sbc.c freetvboxd/voice_link.c \
    freetvboxd/voice_press.c freetvboxd/disk_flush.c freetvboxd/monotonic.c
  check pad_players_test -Ifreetvboxd -Iui freetvboxd/tests/pad_players_test.c \
    freetvboxd/pad_players.c
  check pads_test -Ifreetvboxd -Iui freetvboxd/tests/pads_test.c freetvboxd/pads.c \
    freetvboxd/pad_players.c freetvboxd/game_screen.c freetvboxd/game_files.c \
    freetvboxd/folder_reader.c
  check bt_pad_test -Ifreetvboxd freetvboxd/tests/bt_pad_test.c freetvboxd/bt_pad_report.c
  for name in bt_two_pads_test bt_pairing_test; do
    check $name -Ifreetvboxd -Iui freetvboxd/tests/$name.c freetvboxd/bt_hid_device.c \
      freetvboxd/bt_pad.c freetvboxd/bt_pad_report.c freetvboxd/bt_bond.c freetvboxd/bt_keymap.c \
      freetvboxd/bt_connect_scan.c freetvboxd/sha256.c freetvboxd/bt_gatt_cache.c \
      freetvboxd/bt_device_kind.c freetvboxd/remote.c freetvboxd/voice_clip.c \
      freetvboxd/voice_sbc.c freetvboxd/voice_link.c freetvboxd/voice_press.c \
      freetvboxd/disk_flush.c freetvboxd/monotonic.c freetvboxd/bluetooth.c \
      freetvboxd/bt_driver.c freetvboxd/bt_command.c
  done
  check golf_match_test -Iui freetvboxd/tests/golf_match_test.c ui/ui_golf_match.c \
    ui/ui_golf_rules.c ui/ui_game_players.c ui/ui_game_difficulty.c -lm
  check key_presses_test -Ifreetvboxd -Iui freetvboxd/tests/key_presses_test.c \
    freetvboxd/key_presses.c freetvboxd/key_dedupe.c freetvboxd/infrared_hold.c \
    freetvboxd/remote.c freetvboxd/remote_buttons.c freetvboxd/bt_keymap.c \
    freetvboxd/cec_messages.c freetvboxd/durable_file.c
  check game_screen_test -Ifreetvboxd -Iui freetvboxd/tests/game_screen_test.c \
    freetvboxd/game_screen.c freetvboxd/game_files.c \
    freetvboxd/folder_reader.c
  check game_hold_test -Ifreetvboxd -Iui freetvboxd/tests/game_hold_test.c \
    freetvboxd/game_hold.c freetvboxd/infrared_hold.c freetvboxd/bt_keymap.c \
    freetvboxd/remote.c freetvboxd/game_place.c freetvboxd/game_files.c freetvboxd/game_screen.c \
    freetvboxd/games_runner.c freetvboxd/child_limits.c freetvboxd/apart.c freetvboxd/sha256.c \
    freetvboxd/disk_flush.c freetvboxd/folder_reader.c -lm
  check repeat_guard_test -Wl,--wrap=pthread_cond_timedwait \
    "-DDATA_FOLDER=\"$out/repeat-guard\"" -DREMOVE_GAP_SECONDS=20 -Ifreetvboxd -Iui \
    freetvboxd/tests/repeat_guard_test.c freetvboxd/schedule.c freetvboxd/stopped_episodes.c \
    freetvboxd/recorded_episodes.c freetvboxd/failed_recordings.c freetvboxd/durable_file.c \
    freetvboxd/clash_marks.c freetvboxd/cancel_recording.c freetvboxd/watch_words.c \
    freetvboxd/record_by_time.c freetvboxd/recording_clash.c freetvboxd/recording_priority.c freetvboxd/recording_rules.c \
    freetvboxd/recorded_length.c freetvboxd/large_file.c freetvboxd/late_recordings.c \
    freetvboxd/present_programmes.c freetvboxd/monotonic.c freetvboxd/cjson/cJSON.c
  check kit_test -DKIT_CLOCK_WAIT_SECONDS=2 -DKIT_CLOCK_POLL_SECONDS=1 -Ifreetvboxd \
    freetvboxd/tests/kit_test.c freetvboxd/kit.c freetvboxd/folder_reader.c freetvboxd/kit_manifest.c \
    freetvboxd/update_manifest.c freetvboxd/sha256.c freetvboxd/ed25519.c \
    freetvboxd/cjson/cJSON.c freetvboxd/disk_flush.c freetvboxd/monotonic.c
  ln -sfn "$PWD/build/game-art" $out/build/game-art
  check game_art_pack_test "-DGAME_ART_PACK_ROOT=\"$out/art-pack\"" -DPOLL_SECONDS=1 \
    -DCHECK_REST_MICROSECONDS=1000 -Ifreetvboxd -Iui -Ibuild/generated \
    freetvboxd/tests/game_art_pack_test.c freetvboxd/game_art_pack.c freetvboxd/folder_reader.c \
    freetvboxd/game_art_pack_files.c freetvboxd/sha256.c build/generated/game_art_pack_table.c \
    freetvboxd/disk_flush.c freetvboxd/monotonic.c freetvboxd/large_file.c
  check game_art_repair_test "-DREPAIR_ROOT=\"$out/art-repair\"" \
    "-DALPINE_ROOT=\"$out/art-repair/alpine\"" \
    "-DGAME_ART_PACK_ROOT=\"$out/art-repair/game-art\"" \
    "-DUPDATE_TRIAL=\"$out/art-repair/trial\"" -Drename=test_rename -DPOLL_SECONDS=1 \
    -DCHECK_REST_MICROSECONDS=1000 -DKIT_RETRY_SECONDS=2 -DKIT_RETRY_DOUBLINGS=2 \
    -DUNREADABLE_LIMIT_SECONDS=5 \
    -Ifreetvboxd -Iui -Ibuild/generated -Ibuild/tests-arm \
    freetvboxd/tests/game_art_repair_test.c freetvboxd/game_art_pack.c freetvboxd/folder_reader.c freetvboxd/kit.c \
    freetvboxd/kit_manifest.c freetvboxd/game_art_kit.c freetvboxd/update_manifest.c \
    freetvboxd/sha256.c freetvboxd/ed25519.c freetvboxd/cjson/cJSON.c freetvboxd/monotonic.c \
    freetvboxd/game_art_pack_files.c freetvboxd/large_file.c \
    build/generated/game_art_pack_table.c
  check cover_rows_test -Iui freetvboxd/tests/cover_rows_test.c ui/ui_game_cover_paint.c \
    ui/ui_game_cover_rows.c ui/ui_game_cover_crew.c
  check link_resets_test -Ifreetvboxd freetvboxd/tests/link_resets_test.c \
    freetvboxd/link_resets.c freetvboxd/durable_file.c
  check recording_damage_test -Ifreetvboxd freetvboxd/tests/recording_damage_test.c \
    freetvboxd/cjson/cJSON.c
  check reset_settings_test -Ifreetvboxd -Iweb-app freetvboxd/tests/reset_settings_test.c \
    freetvboxd/tvheadend_logins_rules.c freetvboxd/developer_access.c freetvboxd/cjson/cJSON.c \
    web-app/pairing.c freetvboxd/pin_gate.c freetvboxd/disk_flush.c freetvboxd/monotonic.c freetvboxd/folder_reader.c
  check stream_identity_test -Ifreetvboxd freetvboxd/tests/stream_identity_test.c \
    freetvboxd/stream_identity.c
  check foreign_stream_test "-DKEPT_FOREIGN_LOG=\"$out/foreign-stream.log\"" \
    "-DOLDER_FOREIGN_LOG=\"$out/foreign-stream.older.log\"" -Ifreetvboxd -Iui -Ithird-party/lvgl -Ithird-party \
    -ffunction-sections -Wl,--gc-sections freetvboxd/tests/foreign_stream_test.c \
    freetvboxd/stream_identity.c freetvboxd/stream_silence.c freetvboxd/ts_errors.c
  check start_order_test -Ifreetvboxd -Iui -Ithird-party/lvgl -Ithird-party \
    -ffunction-sections -Wl,--gc-sections freetvboxd/tests/start_order_test.c
  check tune_hold_test -Ifreetvboxd -Iui -Ithird-party/lvgl -Ithird-party \
    -ffunction-sections -Wl,--gc-sections freetvboxd/tests/tune_hold_test.c
  check growing_feed_test -Ifreetvboxd freetvboxd/tests/growing_feed_test.c \
    freetvboxd/growing_feed.c freetvboxd/growing_recording.c freetvboxd/large_file.c \
    freetvboxd/recorded_length.c freetvboxd/open_files.c
  LARGE_PARTS=1 check split_recordings_test -Ifreetvboxd -Iui \
    freetvboxd/tests/split_recordings_test.c freetvboxd/recorded_length.c freetvboxd/large_file.c \
    freetvboxd/open_files.c freetvboxd/ad_breaks.c freetvboxd/durable_file.c \
    freetvboxd/disk_flush.c freetvboxd/monotonic.c freetvboxd/cjson/cJSON.c freetvboxd/folder_reader.c -lm
  mkdir -p $out/recording-pictures
  check recording_pictures_test "-DPICTURES_TEST_FOLDER=\"$out/recording-pictures\"" \
    "-DRECORDING_PICTURES_DIRECTORY=\"$out/recording-pictures/data\"" \
    "-DRECORDING_PICTURES_OFF_SWITCH=\"$out/recording-pictures/off\"" \
    "-DRECORDING_PICTURES_ROOT=\"$out/recording-pictures\"" \
    "-DRECORDING_PICTURES_RUNNER=\"$out/recording-pictures/maker\"" \
    -Ifreetvboxd -Iui -Ifreetvbox-games freetvboxd/tests/recording_pictures_test.c \
    freetvboxd/recording_pictures.c freetvboxd/recording_pictures_reader.c \
    freetvboxd/recording_pictures_file.c freetvboxd/recording_pictures_rules.c \
    freetvboxd/child_limits.c freetvboxd/large_file.c freetvboxd/sha256.c freetvboxd/monotonic.c \
    freetvbox-games/jpeg_decode.c freetvboxd/folder_reader.c
  [ $failures = 0 ] || { echo "32-bit clock tests: $failures failed"; exit 1; }
  echo "32-bit clock tests: all passed"
}

check() {
  local name=$1
  shift
  $cc -o $out/$name "$@" -lpthread || { failures=$((failures + 1)); return; }
  printf "32-bit "
  (cd $out && ./$name) || failures=$((failures + 1))
}

main "$@"
