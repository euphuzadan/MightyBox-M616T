#!/bin/sh
data=${FREETVBOX_DATA:-/tmp/sda1/freetvbox}
home=${FREETVBOX_HOME:-/root/freetvbox}
run=${FREETVBOX_WATCHDOG_RUN:-/tmp/freetvbox-watchdog}
nexus_opened=${FREETVBOX_NEXUS_OPENED:-/tmp/freetvbox-nexus-opened}
chip_watchdog_armed=${FREETVBOX_CHIP_WATCHDOG_ARMED:-/tmp/freetvbox-chip-watchdog-armed}
devmem=${FREETVBOX_DEVMEM:-/sbin/devmem}
uptime_file=${FREETVBOX_UPTIME:-/proc/uptime}
proc=${FREETVBOX_PROC:-/proc}
chip_watchdog_command=0xf040a7ac
log=$data/watchdog.log
reboot_count=$home/watchdog-reboots
hang_reboot_count=$home/watchdog-hang-reboots
previous=$data/update/previous
first_delay=2
max_delay=300
steady_seconds=60
healthy_seconds=600
quick_exit_seconds=120
reboot_limit=3
limit_wait_seconds=${FREETVBOX_WATCHDOG_LIMIT_WAIT:-1800}
limit_wait_step_seconds=10
tvheadend_stop_seconds=10
forced_reboot_seconds=90
health_poll_seconds=${FREETVBOX_HEALTH_POLL_SECONDS:-30}
health_grace_seconds=${FREETVBOX_HEALTH_GRACE_SECONDS:-300}
health_miss_limit=4
freetvboxd_hang_kill=${FREETVBOX_HANG_KILL:-1}
hang_reboot_limit=3
hang_count_clear_seconds=86400
health_timeout_seconds=${FREETVBOX_HEALTH_TIMEOUT_SECONDS:-10}
hung_stop_seconds=10
clock_restart_seconds=120
trial_limit_seconds=3600
status_url=http://127.0.0.1:9990/status
tvheadend_url=http://127.0.0.1:9981/api/serverinfo
web_url=http://127.0.0.1:80/
log_limit_bytes=262144
watchdog_oom_score=-900
freetvboxd_oom_score=-300

main() {
  case "$1" in
    start) shift; start "$@" ;;
    run) shift; supervise "$@" ;;
    stop) stop ;;
    *) echo "Use: watchdog.sh start <name> <output> <command...> | stop" >&2; exit 2 ;;
  esac
}

start() {
  local name=$1
  mkdir -p $run
  start_log_cap
  if running $name; then
    cat $run/$name.pid
    return 0
  fi
  [ $name = freetvboxd ] && { rm -f $run/trial-at-start; cp $home/update/trial $run/trial-at-start 2>/dev/null; }
  setsid sh $data/watchdog.sh run "$@" < /dev/null > /dev/null 2>&1 &
  echo $!
}

start_log_cap() {
  [ -f $data/log-cap.sh ] || return 0
  setsid sh $data/log-cap.sh loop < /dev/null > /dev/null 2>&1 &
}

stop() {
  mkdir -p $run
  : > $run/stop
  note "stopped by hand; programs that exit stay stopped until the next boot"
  echo "WATCHDOG stopped until the next boot (rm $run/stop to resume)"
}

supervise() {
  local name=$1 output=$2
  shift 2
  mkdir -p $run
  echo $$ > $run/$name.pid
  set_oom_score $$ $watchdog_oom_score
  local delay=$first_delay crashes=0 started ran code child poller hung
  while ! stopping; do
    rotate "$output"
    started=$(uptime_seconds)
    [ $crashes -gt 0 ] && export FREETVBOX_WATCHDOG_RESTART=1
    start_child $(oom_score_for $name) "$@" < /dev/null >> "$output" 2>&1 &
    child=$!
    echo $child > $run/$name.child
    [ $name = freetvboxd ] && clear_reboot_count_after_healthy_run $child &
    [ $name = freetvboxd ] && clear_hang_count_after_a_day $child &
    watch_health $name $child &
    poller=$!
    wait $child
    code=$?
    echo $code > $run/$name.exit
    kill $poller 2>/dev/null
    hung=0
    [ -f $run/$name.hung ] && hung=1
    rm -f $run/$name.child $run/$name.hung
    [ $name = freetvboxd ] && stop_chip_watchdog
    stopping && { note "$name exited with $code while stopping"; break; }
    ran=$(($(uptime_seconds) - started))
    if [ $hung = 0 ] && stopped_for_clock_change $name $code $started; then
      note "$name exited with $code after ${ran}s; restarted after a clock change"
      sleep $first_delay
      continue
    fi
    crashes=$((crashes + 1))
    echo $crashes > $run/$name.crashes
    [ $ran -ge $steady_seconds ] && delay=$first_delay
    note "$name exited with $code after ${ran}s; crash $crashes; restart in ${delay}s"
    [ $name = freetvboxd ] && [ $hung = 1 ] && { reboot_after_hang; break; }
    [ $name = freetvboxd ] && nexus_was_opened && { reboot_instead_of_restart; break; }
    [ $name = freetvboxd ] && reboot_if_restart_failed $ran $crashes
    sleep $delay
    stopping && break
    delay=$((delay * 2))
    [ $delay -gt $max_delay ] && delay=$max_delay
  done
  rm -f $run/$name.pid
}

reboot_if_restart_failed() {
  local ran=$1 crashes=$2
  [ $crashes -ge 2 ] && [ $ran -lt $quick_exit_seconds ] || return 0
  [ -f $home/update/trial ] && { note "update trial running; leaving the reboot to update.sh"; return 0; }
  [ -f $home/update.sh ] || { note "no update.sh; cannot reboot cleanly"; return 0; }
  local reboots=$(reboots_so_far)
  if [ $reboots -ge $reboot_limit ]; then
    restore_previous_version && return 0
    note "reboot limit $reboot_limit reached; restarting only"
    return 0
  fi
  echo $((reboots + 1)) > $reboot_count
  rm -f $home/update/unsettled-boots
  sync
  note "freetvboxd exits soon after restart; clean reboot $((reboots + 1)) of $reboot_limit"
  exec sh $home/update.sh clean-reboot watchdog
}

nexus_was_opened() { [ -f $nexus_opened ]; }

reboot_instead_of_restart() {
  [ -f $home/update.sh ] || { reboot_without_update_script; return 0; }
  local reboots=$(reboots_so_far)
  if [ ! -f $home/update/trial ] && [ $reboots -ge $reboot_limit ]; then
    restore_previous_version && return 0
    wait_before_reboot "reboot limit $reboot_limit reached and no previous version"
    stopping && return 0
  fi
  [ -f $home/update/trial ] || echo $((reboots + 1)) > $reboot_count
  rm -f $home/update/unsettled-boots
  sync
  note "freetvboxd opened NEXUS, so a restart could freeze the box; clean reboot instead"
  rm -f $run/$name.pid
  exec sh $home/update.sh clean-reboot watchdog
}

reboot_after_hang() {
  [ -f $home/update.sh ] || { reboot_without_update_script; return 0; }
  local hangs=$(number_in $hang_reboot_count)
  if [ $hangs -ge $hang_reboot_limit ]; then
    wait_before_reboot "hang reboot limit $hang_reboot_limit reached"
    stopping && return 0
  fi
  echo $((hangs + 1)) > $hang_reboot_count
  rm -f $home/update/unsettled-boots
  sync
  note "freetvboxd hung; clean reboot $((hangs + 1)) of $hang_reboot_limit, never a go-back"
  rm -f $run/$name.pid
  exec sh $home/update.sh clean-reboot watchdog-hang
}

reboots_so_far() { number_in $reboot_count; }

number_in() {
  local value=$(cat $1 2>/dev/null)
  case "$value" in ''|*[!0-9]*) echo 0 ;; *) echo $value ;; esac
}

restore_previous_version() {
  [ -f $previous/version ] || return 1
  local reboots=$(reboots_so_far)
  note "reboot limit $reboot_limit reached; going back to $(cat $previous/version)"
  rm -f $reboot_count
  sync
  sh $home/update.sh revert "$(cat $home/update/installed 2>/dev/null)" && return 0
  echo $reboots > $reboot_count
  sync
  note "going back to $(cat $previous/version 2>/dev/null) failed"
  return 1
}

wait_before_reboot() {
  note "$1; clean reboot in ${limit_wait_seconds}s"
  local waited=0 step
  while [ $waited -lt $limit_wait_seconds ] && ! stopping; do
    step=$limit_wait_step_seconds
    [ $step -gt $((limit_wait_seconds - waited)) ] && step=$((limit_wait_seconds - waited))
    sleep $step
    waited=$((waited + step))
  done
}

reboot_without_update_script() {
  note "no update.sh; clean reboot without it"
  : > $run/stop
  killall -TERM tvheadend 2>/dev/null
  local waited=0
  while pidof tvheadend > /dev/null && [ $waited -lt $tvheadend_stop_seconds ]; do
    sleep 1
    waited=$((waited + 1))
  done
  sync
  setsid sh -c "sleep $forced_reboot_seconds; sync; reboot -f" < /dev/null > /dev/null 2>&1 &
  reboot
}

start_child() {
  set_oom_score self $1
  shift
  exec "$@"
}

oom_score_for() {
  [ $1 = freetvboxd ] && echo $freetvboxd_oom_score || echo 0
}

set_oom_score() { { echo $2 > $proc/$1/oom_score_adj; } 2>/dev/null; }

watch_health() {
  local name=$1 child=$2 url=$(health_url $1) waited=0 misses=0 answered=0
  [ -n "$url" ] || return 0
  while sleep $health_poll_seconds; do
    waited=$((waited + health_poll_seconds))
    still_child $name $child || return 0
    health_paused $name && continue
    if answers_healthy $name $url; then
      [ $name = freetvboxd ] && trial_left_over && end_left_over_trial
      answered=1
      misses=0
      continue
    fi
    [ $answered = 1 ] || [ $waited -ge $health_grace_seconds ] || continue
    misses=$((misses + 1))
    note "$name missed health check $misses of $health_miss_limit"
    [ $misses = 1 ] && ! hang_kill_off $name && pause_chip_watchdog $name
    [ $misses -ge $health_miss_limit ] || continue
    if hang_kill_off $name; then
      [ $misses = $health_miss_limit ] &&
        note "$name missed $health_miss_limit health checks in a row; hang kill is off, so it keeps running"
      continue
    fi
    end_hung_child $name $child
    return 0
  done
}

health_url() {
  case $1 in
    freetvboxd) echo $status_url ;;
    tvheadend) echo $tvheadend_url ;;
    freetvbox-web) echo $web_url ;;
  esac
}

still_child() { [ "$(cat $run/$1.child 2>/dev/null)" = "$2" ] && kill -0 $2 2>/dev/null; }

health_paused() {
  stopping || trial_running || restarting_after_clock_change $1
}

trial_running() { [ -f $home/update/trial ] && ! trial_left_over; }

trial_left_over() {
  [ $(uptime_seconds) -ge $trial_limit_seconds ] &&
    cmp -s $home/update/trial $run/trial-at-start && ! trial_watched
}

trial_watched() {
  local file
  for file in $proc/[0-9]*/cmdline; do
    case "$(tr '\000' ' ' < $file 2>/dev/null)" in "sh $home/update.sh watch"*) return 0 ;; esac
  done
  return 1
}

end_left_over_trial() {
  [ -f $home/update/rollback-pending ] && return 0
  local version="$(cat $home/update/trial)" status="$(fetch_health $status_url)"
  case "$status" in *'"health":"ok"'*) ;; *) return 0 ;; esac
  case "$status" in
    *"\"version\":\"$version\""*) echo "$version" > $home/update/installed ;;
    *) echo "$version" > $home/update/failed ;;
  esac
  sync
  rm -f $home/update/trial $run/trial-at-start
  sync
  note "trial of $version was over but never ended; ended it"
}

restarting_after_clock_change() {
  [ $1 = tvheadend ] && [ -f $run/tvheadend.clock-restart ] || return 1
  local marked=$(number_in $run/tvheadend.clock-restart)
  [ $marked -gt 0 ] && [ $(($(uptime_seconds) - marked)) -lt $clock_restart_seconds ]
}

stopped_for_clock_change() {
  local name=$1 code=$2 started=$3
  [ $code = 0 ] || [ $code = 143 ] || return 1
  restarting_after_clock_change $name &&
    [ $(number_in $run/tvheadend.clock-restart) -ge $started ]
}

hang_kill_off() { [ $1 = freetvboxd ] && [ "$freetvboxd_hang_kill" != 1 ]; }

answers_healthy() {
  [ $1 = freetvboxd ] || { fetch_health $2 > /dev/null; return; }
  local status
  status=$(fetch_health $2) || return 1
  case "$status" in *'"ui_loop":"stalled"'*) return 1 ;; esac
  return 0
}

fetch_health() {
  within $health_timeout_seconds wget -q -T $health_timeout_seconds -O - $1 2>/dev/null
}

within() {
  local seconds=$1 pid watcher code
  shift
  "$@" &
  pid=$!
  kill_after $seconds $pid > /dev/null 2>&1 &
  watcher=$!
  wait $pid
  code=$?
  kill $watcher 2>/dev/null
  wait $watcher
  return $code
}

kill_after() {
  trap 'kill -9 $! 2>/dev/null; exit 0' TERM
  sleep $1 &
  wait $! && kill -9 $2 2>/dev/null
}

end_hung_child() {
  local name=$1 child=$2 waited=0
  still_child $name $child && ! stopping || return 0
  : > $run/$name.hung
  note "$name missed $health_miss_limit health checks in a row; stopping it so the watchdog acts"
  kill -TERM $child 2>/dev/null
  while still_child $name $child && [ $waited -lt $hung_stop_seconds ]; do
    sleep 1
    waited=$((waited + 1))
  done
  still_child $name $child && kill -KILL $child 2>/dev/null
}

pause_chip_watchdog() {
  [ $1 = freetvboxd ] && [ -f $chip_watchdog_armed ] && [ -x $devmem ] || return 0
  $devmem $chip_watchdog_command 32 0xee00 && $devmem $chip_watchdog_command 32 0x00ee &&
    note "chip watchdog paused so the hang kill acts first; the next UI loop pass starts it again"
}

stop_chip_watchdog() {
  [ -f $chip_watchdog_armed ] && [ -x $devmem ] || return 0
  $devmem $chip_watchdog_command 32 0xee00 && $devmem $chip_watchdog_command 32 0x00ee &&
    rm -f $chip_watchdog_armed && note "chip watchdog stopped after freetvboxd exited"
}

clear_hang_count_after_a_day() {
  sleep $hang_count_clear_seconds
  kill -0 $1 2>/dev/null && rm -f $hang_reboot_count
}

clear_reboot_count_after_healthy_run() {
  sleep $healthy_seconds
  kill -0 $1 2>/dev/null && rm -f $reboot_count
}

running() {
  local pid=$(cat $run/$1.pid 2>/dev/null)
  [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null
}

stopping() { [ -f $run/stop ]; }

rotate() {
  case "$1" in *.log) ;; *) return 0 ;; esac
  local previous="${1%.log}.previous.log"
  [ -f "$previous" ] && mv "$previous" "${1%.log}.older.log"
  [ -f "$1" ] && mv "$1" "$previous"
  return 0
}

note() {
  [ -f $log ] && [ $(wc -c < $log) -gt $log_limit_bytes ] && mv $log $log.old
  echo "$(date '+%F %T') WATCHDOG $*" >> $log
}

uptime_seconds() { cut -d. -f1 $uptime_file; }

main "$@"
