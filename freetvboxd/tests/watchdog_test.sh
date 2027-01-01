#!/bin/sh
set -u
tests=$(cd "$(dirname "$0")" && pwd)/watchdog_test.sh
script=$(cd "$(dirname "$0")/.." && pwd)/watchdog.sh
failures=0
lanes=8
first_silent_port=39981
host_tools=
[ ! -d /host-tools ] || host_tools=/host-tools/

main() {
  local lane=0 pids= pid
  while [ $lane -lt $lanes ]; do
    run_lane $lane &
    pids="$pids $!"
    lane=$((lane + 1))
  done
  for pid in $pids; do wait $pid || failures=$((failures + 1)); done
  [ $failures = 0 ] || { echo "watchdog_test: failures in $failures lanes"; exit 1; }
  echo "watchdog_test: all $(all_tests | wc -l | tr -d ' ') tests passed"
}

run_lane() {
  local lane=$1 index=0 name
  silent_port=$((first_silent_port + lane))
  silent_url=http://127.0.0.1:$silent_port/
  for name in $(all_tests); do
    [ $((index % lanes)) != $lane ] || $name
    index=$((index + 1))
  done
  [ $failures = 0 ] && [ $index -gt 0 ]
}

all_tests() { sed -n 's/^\(test_[a-z_]*\)() {$/\1/p' "$tests"; }

test_restart_after_nexus_reboots() {
  setup
  program arms-chip-watchdog
  supervise
  expect "$(runs)" 1 "after NEXUS: no second start"
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog" "after NEXUS: clean reboot"
  expect "$(cat $root/home/watchdog-reboots)" 1 "after NEXUS: reboot counted"
  expect "$(cat $root/devmem)" "0xf040a7ac 32 0xee00,0xf040a7ac 32 0x00ee," "chip watchdog stopped"
}

test_trial_reboot_is_not_counted() {
  setup
  mkdir -p $root/home/update
  echo 0.45.1 > $root/home/update/trial
  program exits-after-nexus
  supervise
  expect "$(runs)" 1 "trial: no second start"
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog" "trial: clean reboot"
  expect "$(cat $root/home/watchdog-reboots 2>/dev/null)" "" "trial: reboot not counted"
}

test_reboot_limit_waits_then_reboots() {
  setup
  echo 3 > $root/home/watchdog-reboots
  program exits-after-nexus
  supervise
  expect "$(runs)" 1 "limit: no second start"
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog" "limit: clean reboot after the wait"
  expect "$(grep -c 'clean reboot in 1s' $root/data/watchdog.log)" 1 "limit: wait noted"
}

test_reboot_limit_restores_previous_version() {
  setup
  echo 3 > $root/home/watchdog-reboots
  previous_version 0.69.1 0.70.0
  program exits-after-nexus
  supervise
  expect "$(runs)" 1 "previous: no second start"
  expect "$(cat $root/home/reboots 2>/dev/null)" "revert 0.70.0" "previous: going back"
  expect "$(cat $root/home/watchdog-reboots 2>/dev/null)" "" "previous: reboot count cleared"
}

test_failed_restore_waits_then_reboots() {
  setup
  echo 3 > $root/home/watchdog-reboots
  previous_version 0.69.1 0.70.0
  : > $root/revert-fails
  program exits-after-nexus
  supervise
  expect "$(runs)" 1 "failed restore: no second start"
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog" "failed restore: clean reboot"
  expect "$(cat $root/home/watchdog-reboots)" 4 "failed restore: count kept"
}

test_quick_exits_at_limit_restore_previous_version() {
  setup
  echo 3 > $root/home/watchdog-reboots
  previous_version 0.69.1 0.70.0
  program exits-early-until-going-back
  supervise
  expect "$(cat $root/home/reboots 2>/dev/null)" "revert 0.70.0" "quick exits: going back"
}

test_early_crash_restarts_in_place() {
  setup
  program exits-early
  supervise
  expect "$(runs)" 2 "early crash: restarted once"
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog" "early crash: then reboots"
}

test_stop_flag_still_stops_chip_watchdog() {
  setup
  program stopped-by-hand
  supervise
  expect "$(cat $root/devmem 2>/dev/null)" "0xf040a7ac 32 0xee00,0xf040a7ac 32 0x00ee," \
    "stop flag: chip watchdog stopped"
  expect "$(cat $root/home/reboots 2>/dev/null)" "" "stop flag: no reboot"
}

test_chip_watchdog_left_alone_when_off() {
  setup
  program exits-after-nexus
  supervise
  expect "$(cat $root/devmem 2>/dev/null)" "" "switch off: no chip writes"
}

test_log_keeps_two_runs() {
  setup
  echo first > $root/data/freetvboxd.log
  echo second > $root/data/freetvboxd.previous.log
  program exits-after-nexus
  supervise
  expect "$(cat $root/data/freetvboxd.previous.log)" first "log: last run kept"
  expect "$(cat $root/data/freetvboxd.older.log)" second "log: run before kept"
}

test_hung_freetvboxd_only_logged_while_hang_kill_is_off() {
  setup
  export FREETVBOX_HANG_KILL=0
  health none
  program runs-long-then-stops
  supervise
  expect "$(runs)" 1 "kill off: left running"
  expect "$(cat $root/home/reboots 2>/dev/null)" "" "kill off: no reboot"
  expect "$(grep -c 'hang kill is off' $root/data/watchdog.log)" 1 "kill off: logged once"
}

test_hung_freetvboxd_reboots_cleanly() {
  setup
  health none
  program hangs
  supervise
  expect "$(runs)" 1 "hung: no restart in place"
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog-hang" "hung: clean reboot"
  expect "$(grep -c 'missed health check' $root/data/watchdog.log)" 4 "hung: four misses noted"
  expect "$(cat $root/home/watchdog-hang-reboots 2>/dev/null)" 1 "hung: hang reboot counted"
  expect "$(cat $root/home/watchdog-reboots 2>/dev/null)" "" "hung: crash count untouched"
}

test_hang_never_goes_back_to_the_previous_version() {
  setup
  echo 3 > $root/home/watchdog-reboots
  previous_version 0.69.1 0.70.0
  health none
  program hangs
  supervise
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog-hang" "hang: no go-back"
}

test_hang_reboot_limit_waits_then_reboots() {
  setup
  echo 3 > $root/home/watchdog-hang-reboots
  health none
  program hangs
  supervise
  expect "$(grep -c 'hang reboot limit 3 reached; clean reboot in 1s' $root/data/watchdog.log)" 1 \
    "hang limit: wait noted"
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog-hang" "hang limit: reboot"
}

test_first_miss_pauses_chip_watchdog() {
  setup
  health none
  program hangs-with-chip-armed
  supervise
  expect "$(grep -c 'chip watchdog paused' $root/data/watchdog.log)" 1 "pause: noted once"
  expect "$(cut -d, -f1-2 $root/devmem)" "0xf040a7ac 32 0xee00,0xf040a7ac 32 0x00ee" \
    "pause: timer stopped"
  expect "$(sed -n '/missed health check 1 of 4/=' $root/data/watchdog.log)" \
    "$(( $(sed -n '/chip watchdog paused/=' $root/data/watchdog.log) - 1 ))" \
    "pause: at the first miss"
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog-hang" "pause: hang reboot"
}

test_chip_watchdog_not_paused_while_hang_kill_is_off() {
  setup
  export FREETVBOX_HANG_KILL=0
  health none
  program runs-long-with-chip-armed
  supervise
  expect "$(grep -c 'chip watchdog paused' $root/data/watchdog.log)" 0 "kill off: no pause"
}

test_stalled_ui_loop_counts_as_a_miss() {
  setup
  health '{"health":"ok","ui_loop":"stalled"}'
  program hangs
  supervise
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog-hang" "stalled: clean reboot"
}

test_latched_health_is_not_a_miss() {
  setup
  health '{"health":"starting","ui_loop":"ok"}'
  program runs-then-stops
  supervise
  expect "$(grep -c 'missed health check' $root/data/watchdog.log)" 0 "latched health: no misses"
}

test_ui_off_is_not_a_miss() {
  setup
  health '{"health":"starting","ui_loop":"off"}'
  program runs-then-stops
  supervise
  expect "$(grep -c 'missed health check' $root/data/watchdog.log)" 0 "UI off: no misses"
}

test_healthy_freetvboxd_left_running() {
  setup
  health ok
  program runs-then-stops
  supervise
  expect "$(grep -c 'missed health check' $root/data/watchdog.log)" 0 "healthy: no misses"
  expect "$(cat $root/home/reboots 2>/dev/null)" "" "healthy: no reboot"
}

test_hung_web_app_restarts_in_place() {
  setup
  health none
  program hangs-once
  supervise_as freetvbox-web
  expect "$(runs)" 2 "web app: restarted in place"
  expect "$(cat $root/home/reboots 2>/dev/null)" "" "web app: no reboot"
}

test_silent_web_app_restarts_in_place() {
  setup
  start_silent_server
  health silent
  program hangs-once
  local started=$(date +%s)
  supervise_within_a_minute freetvbox-web
  expect "$(runs)" 2 "silent web app: restarted in place"
  expect "$(grep -c 'missed health check' $root/data/watchdog.log)" 4 "silent web app: four misses"
  expect "$(($(seconds_since $started) < 30))" 1 "silent web app: checks stopped at the limit"
  expect "$(silent_checks_left)" 0 "silent web app: no check left running"
}

test_silent_freetvboxd_reboots_cleanly() {
  setup
  start_silent_server
  health silent
  program hangs
  local started=$(date +%s)
  supervise_within_a_minute freetvboxd
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog-hang" "silent: clean reboot"
  expect "$(($(seconds_since $started) < 30))" 1 "silent: checks stopped at the limit"
  expect "$(silent_checks_left)" 0 "silent: no check left running"
}

test_health_checks_leave_no_timers() {
  setup
  export FREETVBOX_HEALTH_TIMEOUT_SECONDS=7
  health ok
  program hangs
  (sleep 6; health none) &
  supervise
  expect "$(timers_left 7)" 0 "timers: none left after the checks"
  expect "$(($(grep -c ui_loop $root/wget-calls) >= 2))" 1 "timers: answers read at once"
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog-hang" "timers: hang reboot"
}

test_tvheadend_skipped_after_clock_change() {
  setup
  health none
  echo 100 > $root/run/tvheadend.clock-restart
  program runs-then-stops
  supervise_as tvheadend
  expect "$(grep -c 'missed health check' $root/data/watchdog.log)" 0 "clock change: no misses"
}

test_own_clock_restart_is_no_crash() {
  setup
  health ok
  program stops-for-the-clock
  supervise_as tvheadend
  expect "$(runs)" 2 "clock restart: started again"
  expect "$(grep -c 'tvheadend exited with 0 after 20s; restarted after a clock change$' \
    $root/data/watchdog.log)" 1 "clock restart: noted"
  expect "$(grep -c 'crash' $root/data/watchdog.log)" 0 "clock restart: no crash in the log"
  expect "$(cat $root/run/tvheadend.crashes 2>/dev/null)" "" "clock restart: no crash counted"
}

test_exits_beside_a_clock_restart_are_crashes() {
  for reason in crashed before_the_start old none; do
    setup
    health ok
    case $reason in
      crashed) echo 110 > $root/clock-mark; echo 139 > $root/exit-code ;;
      before_the_start) echo 90 > $root/clock-mark ;;
      old) echo 110 > $root/clock-mark; echo "240.00 1.00" > $root/uptime-at-exit ;;
    esac
    program exits-beside-a-clock-mark
    supervise_as tvheadend
    expect "$(grep -c 'crash 1; restart in 2s' $root/data/watchdog.log)" 1 "$reason: noted as a crash"
    expect "$(cat $root/run/tvheadend.crashes 2>/dev/null)" 1 "$reason: counted"
  done
}

test_health_left_to_update_trial() {
  setup
  health none
  mkdir -p $root/home/update
  echo 0.70.0 > $root/home/update/trial
  program runs-then-stops
  supervise
  expect "$(grep -c 'missed health check' $root/data/watchdog.log)" 0 "trial: no misses"
}

test_left_over_trial_ends_when_healthy() {
  trial_setup 3600
  supervise
  expect "$(cat $root/home/update/trial 2>/dev/null)" "" "left over: trial ended"
  expect "$(cat $root/home/update/installed)" 1.0.14 "left over: version noted as installed"
  expect "$(cat $root/home/reboots 2>/dev/null)" "" "left over: no reboot"
  expect "$(cat $root/home/update/failed 2>/dev/null)" "" "left over: version not blocked"
}

test_left_over_trial_of_another_version_ends_without_install_note() {
  trial_setup 3600
  health '{"health":"ok","version":"1.0.13","ui_loop":"ok"}'
  supervise
  expect "$(cat $root/home/update/trial 2>/dev/null)" "" "other version: trial ended"
  expect "$(cat $root/home/update/installed)" 1.0.13 "other version: installed version kept"
  expect "$(cat $root/home/update/failed 2>/dev/null)" 1.0.14 "other version: not offered again"
}

test_left_over_trial_still_catches_a_hang() {
  trial_setup 3600
  health none
  program hangs
  supervise
  expect "$(cat $root/home/reboots 2>/dev/null)" "clean-reboot watchdog-hang" "left over, hung: reboot"
  expect "$(cat $root/home/update/trial)" 1.0.14 "left over, hung: the next boot decides"
}

test_trial_written_again_in_the_same_boot_is_kept() {
  trial_setup 3600
  supervise
  echo 1.0.14 > $root/home/update/trial
  rm $root/run/stop
  supervise
  expect "$(cat $root/home/update/trial 2>/dev/null)" 1.0.14 "same trial again: kept for the next boot"
}

test_start_forgets_an_older_trial() {
  trial_setup 3600
  rm $root/home/update/trial
  PATH=$root/bin:$PATH sh $script start freetvboxd $root/data/freetvboxd.log $root/freetvboxd > /dev/null
  echo 1.0.14 > $root/home/update/trial
  supervise
  expect "$(cat $root/home/update/trial 2>/dev/null)" 1.0.14 "older trial: forgotten at the next start"
}

test_running_trial_is_never_ended() {
  for reason in young this_boot watched rollback starting; do
    trial_setup 3600
    case $reason in
      young) echo "3599.00 1.00" > $root/uptime ;;
      this_boot) rm $root/run/trial-at-start ;;
      watched) mkdir $root/proc/77
        printf 'sh\0%s\0watch\0' $root/home/update.sh > $root/proc/77/cmdline ;;
      rollback) : > $root/home/update/rollback-pending ;;
      starting) health '{"health":"starting","version":"1.0.14","ui_loop":"ok"}' ;;
    esac
    supervise
    expect "$(cat $root/home/update/trial 2>/dev/null)" 1.0.14 "trial, $reason: kept"
    expect "$(cat $root/home/update/installed)" 1.0.13 "trial, $reason: not confirmed"
  done
}

trial_setup() {
  setup
  mkdir -p $root/home/update
  echo 1.0.13 > $root/home/update/installed
  echo 1.0.14 > $root/home/update/trial
  echo "$1.00 1.00" > $root/uptime
  health '{"health":"ok","version":"1.0.14","ui_loop":"ok"}'
  program runs-then-stops
  printf '#!/bin/sh\nexit 0\n' > $root/bin/setsid
  chmod +x $root/bin/setsid
  cp $script $root/data/watchdog.sh
  PATH=$root/bin:$PATH sh $script start freetvboxd $root/data/freetvboxd.log $root/freetvboxd > /dev/null
}

test_freetvboxd_is_protected_from_the_oom_killer() {
  setup
  program exits-after-nexus
  supervise
  expect "$(cat $root/proc/self/oom_score_adj 2>/dev/null)" -300 "oom: freetvboxd score"
}

test_other_programs_get_the_default_oom_score() {
  setup
  program hangs-once
  health ok
  echo 1 > $root/runs-once
  supervise_as freetvbox-web
  expect "$(cat $root/proc/self/oom_score_adj 2>/dev/null)" 0 "oom: web app score"
}

setup() {
  root=$(mktemp -d)
  mkdir -p $root/data $root/home $root/run $root/proc/self
  printf '[ "$1" = revert ] && [ -f %s/revert-fails ] && exit 1\n' $root > $root/home/update.sh
  printf 'echo "$1 $2" > %s/home/reboots\n' $root >> $root/home/update.sh
  echo "100.00 50.00" > $root/uptime
  printf 'printf "%%s," "$*" >> %s/devmem\n' $root > $root/fake-devmem
  chmod +x $root/fake-devmem
  export FREETVBOX_DATA=$root/data FREETVBOX_HOME=$root/home FREETVBOX_WATCHDOG_RUN=$root/run
  export FREETVBOX_NEXUS_OPENED=$root/nexus-opened FREETVBOX_DEVMEM=$root/fake-devmem
  export FREETVBOX_CHIP_WATCHDOG_ARMED=$root/chip-armed
  export FREETVBOX_UPTIME=$root/uptime FREETVBOX_WATCHDOG_LIMIT_WAIT=1
  export FREETVBOX_HEALTH_POLL_SECONDS=1 FREETVBOX_HEALTH_GRACE_SECONDS=2
  export FREETVBOX_PROC=$root/proc FREETVBOX_HEALTH_TIMEOUT_SECONDS=1
  unset FREETVBOX_HANG_KILL
  mkdir -p $root/bin
  printf '#!/bin/sh\nanswer=$(cat %s/health 2>/dev/null)\necho "$answer" >> %s/wget-calls\n' \
    $root $root > $root/bin/wget
  printf 'case "$answer" in silent) exec busybox wget -q -O - %s ;; esac\n' $silent_url \
    >> $root/bin/wget
  printf '[ -n "$answer" ] && [ "$answer" != none ] || exit 1\necho "$answer"\n' >> $root/bin/wget
  chmod +x $root/bin/wget
}

start_silent_server() {
  silent_server_pid=$(${host_tools}pgrep -f "nc -l -p $silent_port") && return 0
  ${host_tools}nc -l -p $silent_port < /dev/null > /dev/null 2>&1 &
  silent_server_pid=$!
  local waited=0
  until ${host_tools:+/host-tools/busybox} netstat -ltn | grep -q ":$silent_port "; do
    [ $waited -lt 10 ] || { echo "watchdog_test: no server on port $silent_port"; exit 1; }
    sleep 1
    waited=$((waited + 1))
  done
  kill -STOP $silent_server_pid
}

silent_checks_left() { ${host_tools}pgrep -f "wget -q -O - $silent_url" | wc -l | tr -d ' '; }
timers_left() { ${host_tools}ps -o args | grep -c "^sleep $1\$"; }
seconds_since() { echo $(($(date +%s) - $1)); }

health() {
  case "$1" in
    ok) echo '{"health":"ok","ui_loop":"ok"}' > $root/health ;;
    *) echo "$1" > $root/health ;;
  esac
}

previous_version() {
  mkdir -p $root/data/update/previous $root/home/update
  echo $1 > $root/data/update/previous/version
  echo $2 > $root/home/update/installed
}

program() {
  case $1 in
    exits-after-nexus) body="touch $root/nexus-opened; exit 12" ;;
    exits-early) body="exit 139" ;;
    hangs) body="exec sleep 30" ;;
    hangs-with-chip-armed) body="touch $root/nexus-opened $root/chip-armed; exec sleep 30" ;;
    runs-long-with-chip-armed) body="touch $root/chip-armed; sleep 9; touch $root/run/stop; exit 0" ;;
    hangs-once) body="[ -f $root/runs-once ] && { touch $root/run/stop; exit 0; }; touch $root/runs-once; exec sleep 30" ;;
    stops-for-the-clock) body="[ -f $root/runs-once ] && { touch $root/run/stop; exit 0; }; touch $root/runs-once; echo 119 > $root/run/tvheadend.clock-restart; echo '120.00 1.00' > $root/uptime; exit 0" ;;
    exits-beside-a-clock-mark) body="[ -f $root/runs-once ] && { touch $root/run/stop; exit 0; }; touch $root/runs-once; cp $root/clock-mark $root/run/tvheadend.clock-restart 2>/dev/null; echo '120.00 1.00' > $root/uptime; cp $root/uptime-at-exit $root/uptime 2>/dev/null; exit \$(cat $root/exit-code 2>/dev/null || echo 0)" ;;
    runs-then-stops) body="sleep 6; touch $root/run/stop; exit 0" ;;
    runs-long-then-stops) body="sleep 9; touch $root/run/stop; exit 0" ;;
    exits-early-until-going-back) body="[ -f $root/home/reboots ] && touch $root/run/stop; exit 139" ;;
    stopped-by-hand) body="touch $root/nexus-opened $root/chip-armed $root/run/stop; exit 137" ;;
    arms-chip-watchdog) body="touch $root/nexus-opened $root/chip-armed; exit 12" ;;
  esac
  printf 'echo run >> %s/runs\n%s\n' $root "$body" > $root/freetvboxd
  chmod +x $root/freetvboxd
}

supervise() { supervise_as freetvboxd; }
supervise_as() { supervise_within_a_minute $1; }
supervise_within_a_minute() {
  PATH=$root/bin:$PATH ${host_tools}timeout $(minute_for_timeout) \
    sh $script run $1 $root/data/$1.log $root/freetvboxd 2> $root/stderr
}
minute_for_timeout() { ${host_tools}timeout 5 true 2> /dev/null && echo 60 || echo "-t 60"; }
runs() { wc -l < $root/runs | tr -d ' '; }

expect() {
  [ "$1" = "$2" ] && return 0
  failures=$((failures + 1))
  echo "FAIL $3: got \"$1\", wanted \"$2\""
}

main
