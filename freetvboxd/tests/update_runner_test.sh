#!/bin/sh
set -u
repo=$(cd "$(dirname "$0")/../.." && pwd)
source_script=$repo/boot-hook/update.sh
root=/tmp/update-runner-test
failures=0
. $repo/freetvboxd/tests/update_cuts.sh

main() {
  test_apply_leaves_runner_to_freetvboxd
  test_apply_and_go_back_with_the_recorder_program
  test_trial_rollback_keeps_runners
  test_revert_keeps_runners
  test_clean_reboot_starts_forced_reboot
  test_clean_reboot_waits_for_channel_scan
  test_self_check_changes_nothing
  test_short_boots_go_back_with_kids_menu_off
  test_short_boots_stay_with_kids_menu_on
  test_short_boots_go_back_to_a_release_with_the_kids_menu
  test_failed_trial_goes_back_with_kids_menu_on
  test_apply_saves_the_abilities_of_the_running_release
  test_full_disk_keeps_a_complete_version
  test_locked_file_stops_the_update_with_the_old_files
  test_locked_file_does_not_keep_a_trial_open
  test_dead_drive_keeps_the_trial_for_the_next_start
  test_unreadable_running_file_stops_the_update
  test_unreadable_new_file_stops_the_update
  test_script_that_does_not_parse_gets_a_second_try
  test_short_boots_stay_when_the_kids_menu_cannot_be_read
  test_unreadable_old_file_keeps_the_trial
  test_go_back_with_no_previous_files_ends
  test_full_drive_with_no_previous_files_ends_the_trial
  test_short_read_error_keeps_the_trial_and_the_old_files
  test_go_back_to_an_own_version_name
  test_power_cuts
  [ $failures = 0 ] || { echo "update_runner_test: $failures failures"; exit 1; }
  echo "update_runner_test: all passed"
}

test_apply_leaves_runner_to_freetvboxd() {
  setup
  installed freetvboxd "freetvboxd a"
  installed freetvbox-web "web with runner"
  release freetvboxd "freetvboxd b"
  release freetvbox-web "web without runner"
  release freetvbox-games "runner b"
  echo b > $root/data/update/next/version
  installed freetvbox-games "runner b"
  update apply b a
  expect $? 0 "apply: exit code 0 once the reboot starts"
  expect "$(test -f $root/home/update/planned-reboot && echo noted)" noted "apply: reboot noted"
  expect "$(cat $root/data/freetvboxd)" "freetvboxd b" "apply: new freetvboxd"
  expect "$(cat $root/data/freetvbox-web)" "web without runner" "apply: new web app"
  expect "$(cat $root/data/freetvbox-games)" "runner b" "apply: runner left as placed"
  expect "$(grep -c freetvbox-games $root/home/update/trial-files)" 0 \
    "apply: runner not in trial files"
  expect "$(ls $root/data/update/previous | grep -c freetvbox-games)" 0 \
    "apply: runner not in previous"
  expect "$(cat $root/reboots)" "clean reboot" "apply: clean reboot"
}

test_apply_and_go_back_with_the_recorder_program() {
  setup
  installed freetvboxd "freetvboxd a"
  release freetvboxd "freetvboxd b"
  release freetvbox-recorder "recorder b"
  echo b > $root/data/update/next/version
  update apply b a
  expect "$(cat $root/data/freetvbox-recorder)" "recorder b" "apply: new recorder program"
  expect "$(grep -c freetvbox-recorder $root/home/update/trial-files)" 1 "apply: recorder checked"
  : > $root/home/update/rollback-pending
  update data-ready
  expect "$(cat $root/data/freetvboxd)" "freetvboxd a" "go back: old freetvboxd"
  expect "$(test -e $root/data/freetvbox-recorder && echo left)" "" \
    "go back: no recorder program where there was none"
  setup
  installed freetvboxd "freetvboxd b"
  installed freetvbox-recorder "recorder b"
  release freetvboxd "freetvboxd c"
  release freetvbox-recorder "recorder c"
  echo c > $root/data/update/next/version
  update apply c b
  expect "$(cat $root/data/freetvbox-recorder)" "recorder c" "apply: next recorder program"
  : > $root/home/update/rollback-pending
  update data-ready
  expect "$(cat $root/data/freetvbox-recorder)" "recorder b" "go back: the recorder program before"
}

test_trial_rollback_keeps_runners() {
  setup
  installed freetvboxd "freetvboxd c"
  installed freetvbox-games "runner c"
  installed freetvbox-games.previous "runner b"
  saved freetvboxd "freetvboxd b"
  echo b > $root/data/update/previous/version
  echo c > $root/home/update/trial
  echo 1 > $root/home/update/attempts
  : > $root/home/update/rollback-pending
  update data-ready
  expect "$(cat $root/data/freetvboxd)" "freetvboxd b" "rollback: old freetvboxd back"
  expect "$(cat $root/data/freetvbox-games)" "runner c" "rollback: newest runner kept"
  expect "$(cat $root/data/freetvbox-games.previous)" "runner b" "rollback: own runner kept"
  expect "$(test -f $root/home/update/trial && echo trial)" "" "rollback: trial cleared"
}

test_revert_keeps_runners() {
  setup
  installed freetvboxd "freetvboxd c"
  installed freetvbox-games "runner c"
  installed freetvbox-games.previous "runner b"
  saved freetvboxd "freetvboxd b"
  echo b > $root/data/update/previous/version
  update revert c
  expect $? 0 "revert: exit code 0 once the reboot starts"
  expect "$(test -f $root/home/update/planned-reboot && echo noted)" noted "revert: reboot noted"
  expect "$(cat $root/data/freetvboxd)" "freetvboxd b" "revert: old freetvboxd back"
  expect "$(cat $root/data/freetvbox-games)" "runner c" "revert: newest runner kept"
  expect "$(cat $root/data/freetvbox-games.previous)" "runner b" "revert: own runner kept"
}

test_clean_reboot_starts_forced_reboot() {
  setup
  sed -i "s#^forced_reboot_seconds=1#forced_reboot_seconds=3#" $root/home/update.sh
  installed freetvboxd "freetvboxd c"
  saved freetvboxd "freetvboxd b"
  echo b > $root/data/update/previous/version
  export FORCED_REBOOT_LOG=$root/this-forced-reboot
  update revert c
  unset FORCED_REBOOT_LOG
  expect "$(cat $root/reboots)" "clean reboot" "forced reboot: clean reboot first"
  expect "$(cat $root/this-forced-reboot 2>/dev/null)" "" "forced reboot: waits"
  wait_for_file $root/this-forced-reboot
  expect "$(cat $root/this-forced-reboot 2>/dev/null)" "forced reboot" "forced reboot: fires after the wait"
}

test_clean_reboot_waits_for_channel_scan() {
  setup
  cat > $root/bin/wget <<EOF
#!/bin/sh
case "\$*" in *channels/scan*) ;; *) exit 1 ;; esac
echo x >> $root/scan-polls
[ \$(wc -l < $root/scan-polls) -lt 3 ] && echo '{"stage":"scanning"}' || echo '{"stage":"done"}'
EOF
  installed freetvboxd "freetvboxd c"
  saved freetvboxd "freetvboxd b"
  echo b > $root/data/update/previous/version
  update revert c
  expect "$(wc -l < $root/scan-polls | tr -d ' ')" 3 "channel scan: polls until the scan ends"
  expect "$(cat $root/reboots)" "clean reboot" "channel scan: reboots after the scan"
  rm -f $root/scan-polls $root/reboots
  update clean-reboot box-restart now
  expect "$(cat $root/scan-polls 2>/dev/null)" "" "channel scan: Restart now does not ask for it"
  expect "$(cat $root/reboots)" "clean reboot" "channel scan: Restart now reboots at once"
}

test_self_check_changes_nothing() {
  setup
  rm -rf $root/home/update
  expect "$(update self-check)" "update.sh ok" "self-check: answers"
  expect "$(test -e $root/home/update && echo made)" "" "self-check: no state folder made"
  expect "$(test -e $root/home/update.log && echo written)" "" "self-check: no log line"
}

test_short_boots_go_back_with_kids_menu_off() {
  for state in none off no_lock open; do
    short_boot_setup
    [ $state = off ] && { kids_menu 0; : > $root/data/settings-lock; }
    [ $state = no_lock ] && kids_menu 2
    [ $state = open ] && { kids_menu 1 0; : > $root/data/settings-lock; }
    three_short_boots
    expect "$(cat $root/data/freetvboxd)" "freetvboxd b" "short boots, kids menu $state: goes back"
    expect "$(cat $root/home/update/failed)" c "short boots, kids menu $state: blocks the version"
  done
}

test_short_boots_stay_with_kids_menu_on() {
  for opens in 1 2 broken '1 1' '2 1' '1 broken'; do
    short_boot_setup
    kids_menu $opens
    : > $root/data/settings-lock
    three_short_boots
    three_short_boots
    expect "$(cat $root/data/freetvboxd)" "freetvboxd c" "short boots, opens=$opens: stays"
    expect "$(test -e $root/home/update/failed && echo blocked)" "" \
      "short boots, opens=$opens: nothing blocked"
    expect "$(test -f $root/data/update/previous/freetvboxd && echo kept)" kept \
      "short boots, opens=$opens: the previous version is kept for Settings"
    expect "$(grep -c 'has no kids menu' $root/home/update.log)" 4 \
      "short boots, opens=$opens: the log says why"
  done
  short_boot_setup
  kids_menu 2
  : > $root/data/settings-lock
  printf 'kids-menu\n' > $root/data/update/previous/version
  three_short_boots
  expect "$(cat $root/data/freetvboxd)" "freetvboxd c" "short boots: a version text is no ability"
}

test_short_boots_go_back_to_a_release_with_the_kids_menu() {
  short_boot_setup
  kids_menu 2
  : > $root/data/settings-lock
  printf 'b\nkids-menu\n' > $root/data/update/previous/abilities
  three_short_boots
  expect "$(cat $root/data/freetvboxd)" "freetvboxd b" "short boots: goes back to a kids release"
}

test_failed_trial_goes_back_with_kids_menu_on() {
  short_boot_setup
  kids_menu 2
  : > $root/data/settings-lock
  echo c > $root/home/update/trial
  echo 1 > $root/home/update/attempts
  update boot
  update data-ready
  expect "$(cat $root/data/freetvboxd)" "freetvboxd b" "failed trial: goes back with the kids menu on"
  expect "$(cat $root/home/update/notice)" rolled-back "failed trial: the notice is written"
}

test_apply_saves_the_abilities_of_the_running_release() {
  for running in b a; do
    setup
    installed freetvboxd "freetvboxd b"
    release freetvboxd "freetvboxd c"
    echo c > $root/data/update/next/version
    printf '%s\nkids-menu\n' $running > $root/home/update/abilities
    update apply c b
    expect "$(grep -cxF kids-menu $root/data/update/previous/abilities 2>/dev/null)" \
      "$([ $running = b ] && echo 1)" "apply: abilities of $running while b runs"
  done
}

test_full_disk_keeps_a_complete_version() {
  short_boot_setup
  installed freetvbox-web "web c"
  saved freetvbox-web "web b"
  printf '#!/bin/sh\ncase "$1" in */freetvbox-web) exit 1 ;; esac\nexec %s "$@"\n' \
    "$(command -v cp)" > $root/bin/cp
  chmod 755 $root/bin/cp
  update revert c
  expect $? 1 "full disk: the go back is refused"
  expect "$(cat $root/data/freetvboxd $root/data/freetvbox-web)" "freetvboxd cweb c" \
    "full disk: no file goes back alone"
  expect "$(ls $root/data/*.new $root/home/update/failed $root/home/update/notice 2> /dev/null)" "" \
    "full disk: nothing is left behind"
  echo c > $root/home/update/trial
  : > $root/home/update/rollback-pending
  update data-ready
  expect "$(cat $root/data/freetvboxd $root/data/freetvbox-web)" "freetvboxd cweb c" \
    "full disk: a failed trial stays complete until it can go back"
  rm $root/bin/cp
  update data-ready
  expect "$(cat $root/data/freetvboxd $root/data/freetvbox-web)" "freetvboxd bweb b" \
    "full disk: the trial goes back once there is space"
}

test_locked_file_stops_the_update_with_the_old_files() {
  setup
  installed freetvboxd "freetvboxd b"
  installed start-alpine.sh "echo own"
  installed watchdog.sh "echo b"
  release freetvboxd "freetvboxd c"
  release start-alpine.sh "echo c"
  release watchdog.sh "echo c"
  echo c > $root/data/update/next/version
  lock_file start-alpine.sh
  update apply c b
  expect $? 1 "locked file: the update is refused"
  expect "$(cat $root/data/freetvboxd $root/data/start-alpine.sh $root/data/watchdog.sh)" \
    "freetvboxd becho ownecho b" "locked file: every old file is back"
  expect "$(cat $root/reboots 2> /dev/null)" "" "locked file: no reboot"
  expect "$(cat $root/home/update/failures)" "c 1" "locked file: the failure is counted"
  expect "$(ls $root/data/*.new $root/home/update/trial* $root/home/update/attempts 2> /dev/null)" "" \
    "locked file: no trial and no staged file is left"
  rm $root/bin/mv
  update apply c b
  expect $? 0 "unlocked file: the next try installs"
  expect "$(cat $root/data/freetvboxd $root/data/start-alpine.sh)" "freetvboxd cecho c" \
    "unlocked file: new files"
}

test_locked_file_does_not_keep_a_trial_open() {
  short_boot_setup
  installed start-alpine.sh "echo own"
  saved start-alpine.sh "echo own"
  echo c > $root/home/update/trial
  echo 1 > $root/home/update/attempts
  lock_file start-alpine.sh
  update boot
  update data-ready
  expect "$(cat $root/data/freetvboxd)" "freetvboxd b" "locked file, bad start: goes back"
  expect "$(test -e $root/home/update/trial && echo open)" "" "locked file, bad start: trial ended"
  short_boot_setup
  installed start-alpine.sh "echo c"
  saved start-alpine.sh "echo b"
  echo c > $root/home/update/trial
  echo 1 > $root/home/update/attempts
  lock_file start-alpine.sh
  update boot
  update data-ready
  expect "$(test -e $root/home/update/trial && echo open)" open \
    "locked new file, bad start: tries again at the next boot"
}

test_dead_drive_keeps_the_trial_for_the_next_start() {
  setup
  installed freetvboxd "freetvboxd b"
  installed watchdog.sh "echo b"
  release freetvboxd "freetvboxd c"
  release watchdog.sh "echo c"
  echo c > $root/data/update/next/version
  lose_drive_at watchdog.sh
  update apply c b
  expect "$(cat $root/data/freetvboxd $root/data/watchdog.sh)" "freetvboxd cecho b" \
    "dead drive: one file is new and one is old"
  expect "$(cat $root/home/update/trial 2> /dev/null)" c "dead drive: the trial stays"
  : > $root/home/update/rollback-pending
  update data-ready
  expect "$? $(cat $root/home/update/trial 2> /dev/null)" "1 c" "drive still dead: the trial stays"
  rm $root/bin/mv $root/data/update
  mv $root/data/lost $root/data/update
  update boot
  update data-ready
  expect "$(cat $root/data/freetvboxd $root/data/watchdog.sh)" "freetvboxd becho b" \
    "drive back: every old file is back"
  expect "$(ls $root/home/update/trial $root/home/update/rollback-pending 2> /dev/null)" "" \
    "drive back: the trial ended"
}

lose_drive_at() {
  printf '#!/bin/sh\nfor to; do :; done\n[ "$to" = %s ] && { %s %s %s; : > %s; exit 1; }\nexec %s "$@"\n' \
    "$root/data/$1" "$(command -v mv)" "$root/data/update" "$root/data/lost" "$root/data/update" "$(command -v mv)" > $root/bin/mv
  chmod 755 $root/bin/mv
}

test_unreadable_running_file_stops_the_update() {
  update_of_b_to_c
  unreadable $root/data/freetvbox-web
  update apply c b
  expect "$? $(cat $root/data/freetvboxd)" "1 freetvboxd b" "unreadable running file: nothing changes"
  expect "$(cat $root/home/update/failures)" "c 1" "unreadable running file: the failure is counted"
  expect "$(ls $root/data | grep -cxF freetvbox-web)" 1 "unreadable running file: it is not deleted"
  rm $root/data/freetvbox-web
  update apply c b
  expect "$? $(grep -cxF freetvbox-web $root/data/update/previous/absent)" "0 1" \
    "missing running file: the update installs and lists it"
}

test_unreadable_new_file_stops_the_update() {
  update_of_b_to_c
  rm $root/data/update/next/freetvbox-web
  unreadable $root/data/update/next/freetvbox-web
  update apply c b
  expect "$? $(cat $root/data/freetvboxd)" "1 freetvboxd b" "unreadable new file: nothing changes"
  expect "$(ls $root/data/*.new $root/home/update/trial* 2> /dev/null)" "" \
    "unreadable new file: no trial and no staged file is left"
}

test_script_that_does_not_parse_gets_a_second_try() {
  update_of_b_to_c
  release start-alpine.sh "if"
  update apply c b
  expect "$? $(cat $root/home/update/failures) $(cat $root/home/update/failed 2> /dev/null)" "1 c 1 " \
    "script does not parse: not blocked at the first try"
  update apply c b
  expect "$? $(cat $root/home/update/failed) $(cat $root/data/freetvboxd)" "1 c freetvboxd b" \
    "script does not parse: blocked at the second try"
}

update_of_b_to_c() {
  setup
  installed freetvboxd "freetvboxd b"
  release freetvboxd "freetvboxd c"
  release freetvbox-web "web c"
  echo c > $root/data/update/next/version
}

unreadable() { ln -s $1 $1; }

test_short_boots_stay_when_the_kids_menu_cannot_be_read() {
  local name
  for name in settings-lock kids-menu; do
    short_boot_setup
    kids_menu 2
    : > $root/data/settings-lock
    rm $root/data/$name
    unreadable $root/data/$name
    three_short_boots
    expect "$(cat $root/data/freetvboxd)" "freetvboxd c" "short boots, $name cannot be read: stays"
  done
}

test_unreadable_old_file_keeps_the_trial() {
  failed_trial_of_c
  installed freetvbox-web "web c"
  unreadable $root/data/update/previous/freetvbox-web
  update data-ready
  expect "$? $(cat $root/home/update/trial 2> /dev/null)" "1 c" "unreadable old file: the trial stays"
  expect "$(cat $root/data/freetvboxd $root/data/freetvbox-web)" "freetvboxd cweb c" \
    "unreadable old file: no mix of two versions"
  rm $root/data/update/previous/freetvbox-web
  saved freetvbox-web "web b"
  update data-ready
  expect "$(cat $root/data/freetvboxd $root/data/freetvbox-web)" "freetvboxd bweb b" \
    "old file reads again: every old file is back"
}

test_go_back_with_no_previous_files_ends() {
  setup
  installed freetvboxd "freetvboxd b"
  for folder in previous ""; do
    rm -r $root/data/update/$folder
    : > $root/home/update/rollback-pending
    update data-ready
    expect "$? $(ls $root/home/update/rollback-pending 2> /dev/null)" "0 " "no update/$folder: the go back ends"
  done
}

test_full_drive_with_no_previous_files_ends_the_trial() {
  local folder
  for folder in previous ""; do
    failed_trial_of_c
    rm -r $root/data/update/$folder
    refuse_writes
    update data-ready
    expect "$? $(ls $root/home/update/trial $root/home/update/rollback-pending 2> /dev/null)" "0 " \
      "full drive, no update/$folder: the trial ends"
  done
}

refuse_writes() {
  local name
  for name in touch mkdir cp mv; do printf '#!/bin/sh\nexit 1\n' > $root/bin/$name; done
  chmod 755 $root/bin/*
}

test_short_read_error_keeps_the_trial_and_the_old_files() {
  failed_trial_of_c
  mv $root/data/update/previous $root/data/update/unread
  printf '#!/bin/sh\n[ ! -d %s ] || %s %s %s\nexec %s "$@"\n' $root/data/update/unread \
    "$(command -v mv)" $root/data/update/unread $root/data/update/previous "$(command -v ls)" > $root/bin/ls
  chmod 755 $root/bin/ls
  update data-ready
  expect "$? $(cat $root/home/update/trial 2> /dev/null)" "1 c" "short read error: the trial stays"
  expect "$(cat $root/data/update/previous/freetvboxd 2> /dev/null)" "freetvboxd b" \
    "short read error: the old files stay"
  rm $root/bin/ls
  update data-ready
  expect "$(cat $root/data/freetvboxd) $(ls $root/home/update/trial 2> /dev/null)" "freetvboxd b " \
    "short read error: the next start goes back"
}

failed_trial_of_c() {
  short_boot_setup
  echo c > $root/home/update/trial
  : > $root/home/update/rollback-pending
}

test_go_back_to_an_own_version_name() {
  setup
  installed freetvboxd "freetvboxd c"
  saved freetvboxd "own"
  echo "custom 1.0.13" > $root/data/update/previous/version
  update revert c
  expect $? 0 "own version name: goes back"
  expect "$(cat $root/data/freetvboxd)" own "own version name: own file is back"
}

lock_file() {
  printf '#!/bin/sh\nfor to; do :; done\n[ "$to" = %s ] && exit 1\nexec %s "$@"\n' \
    "$root/data/$1" "$(command -v mv)" > $root/bin/mv
  chmod 755 $root/bin/mv
}

test_power_cuts() {
  command -v cut-power > /dev/null || {
    echo "update_runner_test: power cuts skipped, need cut-power from tools/box-shell"
    return 0
  }
  local phase loss runs= run
  for phase in $cut_phases; do
    for loss in keep lose; do
      cut_phase $phase $loss &
      runs="$runs $!"
    done
  done
  for run in $runs; do wait $run || failures=$((failures + 1)); done
}

cut_phase() {
  root=$root-$1-$2
  failures=0
  cut_every_step $1 $2
  rm -rf $root
  [ $failures = 0 ]
}

short_boot_setup() {
  setup
  printf '#!/bin/sh\nexit 0\n' > $root/bin/setsid
  installed freetvboxd "freetvboxd c"
  saved freetvboxd "freetvboxd b"
  echo b > $root/data/update/previous/version
  echo c > $root/home/update/installed
}

three_short_boots() {
  for boot in 1 2 3; do
    update boot
    update data-ready
  done
}

kids_menu() {
  printf 'opens=%s\nstop=0\n' "$1" > $root/data/kids-menu
  [ -z "${2:-}" ] || printf 'locked=%s\n' "$2" >> $root/data/kids-menu
}

setup() {
  rm -rf $root
  mkdir -p $root/home/update $root/data/update/next $root/data/update/previous $root/bin $root/run
  sed -e "s#^home=/root/freetvbox#home=$root/home#" \
    -e "s#^data=/tmp/sda1/freetvbox#data=$root/data#" \
    -e "s#^watchdog_run=/tmp/freetvbox-watchdog#watchdog_run=$root/run#" \
    -e "s#^forced_reboot_seconds=90#forced_reboot_seconds=1#" \
    -e "s#^channel_scan_poll_seconds=10#channel_scan_poll_seconds=1#" \
    "$source_script" > $root/home/update.sh
  printf '#!/bin/sh\n[ "${1:-}" = -f ] && { echo "forced reboot" >> "${FORCED_REBOOT_LOG:-%s/forced-reboots}"; exit 0; }\n' \
    $root > $root/bin/reboot
  printf 'echo "clean reboot" >> %s/reboots\n' $root >> $root/bin/reboot
  printf '#!/bin/sh\nexit 1\n' > $root/bin/wget
  printf '#!/bin/sh\nexec "$@"\n' > $root/bin/setsid
  chmod 755 $root/bin/reboot $root/bin/wget $root/bin/setsid
  echo '{}' > $root/data/update/next/manifest.json
  echo sig > $root/data/update/next/manifest.sig
}

update() {
  PATH=$root/bin:$PATH sh $root/home/update.sh "$@" 2> /dev/null
}

wait_for_file() {
  local waited=0
  while [ ! -s $1 ] && [ $waited -lt 60 ]; do
    sleep 1
    waited=$((waited + 1))
  done
}

installed() { printf '%s' "$2" > $root/data/$1; }
release() { printf '%s' "$2" > $root/data/update/next/$1; }
saved() { printf '%s' "$2" > $root/data/update/previous/$1; }

main
