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
  check bluetooth_test -Ifreetvboxd -Iui freetvboxd/tests/bluetooth_test.c freetvboxd/bluetooth.c \
    freetvboxd/bt_bond.c freetvboxd/bt_keymap.c freetvboxd/bt_connect_scan.c \
    freetvboxd/bt_gatt_cache.c freetvboxd/sha256.c freetvboxd/key_dedupe.c freetvboxd/remote.c \
    freetvboxd/monotonic.c
  check repeat_guard_test -Wl,--wrap=pthread_cond_timedwait \
    "-DDATA_FOLDER=\"$out/repeat-guard\"" -DREMOVE_GAP_SECONDS=20 -Ifreetvboxd -Iui \
    freetvboxd/tests/repeat_guard_test.c freetvboxd/schedule.c freetvboxd/stopped_episodes.c \
    freetvboxd/recorded_episodes.c freetvboxd/failed_recordings.c freetvboxd/durable_file.c \
    freetvboxd/clash_marks.c freetvboxd/cancel_recording.c freetvboxd/watch_words.c \
    freetvboxd/record_by_time.c freetvboxd/recording_clash.c freetvboxd/recording_priority.c freetvboxd/recording_rules.c \
    freetvboxd/recorded_length.c freetvboxd/large_file.c freetvboxd/late_recordings.c \
    freetvboxd/present_programmes.c freetvboxd/monotonic.c freetvboxd/cjson/cJSON.c
  check cover_rows_test -Iui freetvboxd/tests/cover_rows_test.c ui/ui_game_cover_paint.c \
    ui/ui_game_cover_rows.c ui/ui_game_cover_crew.c
  check link_resets_test -Ifreetvboxd freetvboxd/tests/link_resets_test.c \
    freetvboxd/link_resets.c freetvboxd/durable_file.c
  check recording_damage_test -Ifreetvboxd freetvboxd/tests/recording_damage_test.c \
    freetvboxd/cjson/cJSON.c
  check reset_settings_test -Ifreetvboxd -Iweb-app freetvboxd/tests/reset_settings_test.c \
    freetvboxd/tvheadend_logins_rules.c freetvboxd/developer_access.c freetvboxd/cjson/cJSON.c \
    web-app/pairing.c freetvboxd/pin_gate.c freetvboxd/disk_flush.c freetvboxd/monotonic.c
  LARGE_PARTS=1 check split_recordings_test -Ifreetvboxd -Iui \
    freetvboxd/tests/split_recordings_test.c freetvboxd/recorded_length.c freetvboxd/large_file.c \
    freetvboxd/open_files.c freetvboxd/ad_breaks.c freetvboxd/durable_file.c \
    freetvboxd/disk_flush.c freetvboxd/monotonic.c freetvboxd/cjson/cJSON.c -lm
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
    freetvbox-games/jpeg_decode.c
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
