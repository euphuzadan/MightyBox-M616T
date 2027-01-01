#!/bin/sh
home=/root/freetvbox
data=/tmp/sda1/freetvbox
alpine=$data/alpine
state=$home/update
trial=$state/trial
attempts=$state/attempts
trial_files=$state/trial-files
trial_manifest=$state/trial-manifest.json
trial_signature=$state/trial-manifest.sig
baseline=$state/baseline
rollback_pending=$state/rollback-pending
failures=$state/failures
unsettled=$state/unsettled-boots
abilities=$state/abilities
kids_menu_rules=$data/kids-menu
settings_lock=$data/settings-lock
planned_reboot=$state/planned-reboot
next=$data/update/next
previous=$data/update/previous
update_log=$home/update.log
watchdog_run=/tmp/freetvbox-watchdog
status_url=http://127.0.0.1:9990/status
web_url=http://127.0.0.1:80/
tvheadend_url=http://127.0.0.1:9981/api/serverinfo
channel_scan_url=http://127.0.0.1:9990/channels/scan
data_files="freetvboxd freetvbox-web start-freetvboxd.sh start-alpine.sh wifi-up.sh watchdog.sh freetvbox-recorder"
confirm_seconds=300
poll_seconds=5
healthy_polls=3
tvheadend_stop_seconds=10
forced_reboot_seconds=90
channel_scan_poll_seconds=10
channel_scan_wait_seconds=2400
settle_seconds=600
quick_boot_limit=3
retry_limit=2
clock_floor=1577836800
self_check_answer="update.sh ok"

main() {
  [ "$1" = self-check ] && { echo "$self_check_answer"; return 0; }
  mkdir -p $state
  case "$1" in
    boot) guard_boot ;;
    data-ready) prepare_data ;;
    watch) watch_trial ;;
    settle) settle ;;
    apply) apply "$2" "$3" ;;
    revert) revert "$2" ;;
    clean-reboot) clean_reboot "${2:-manual}" "$3" ;;
    *) echo "Use: update.sh boot | data-ready | watch | apply <new> <current> |" \
      "revert <current> | clean-reboot [reason] [now] | self-check" >&2
      exit 2 ;;
  esac
}

guard_boot() {
  count_boot
  [ -f $trial ] || return 0
  local version=$(cat $trial)
  if [ "$(cat $attempts 2>/dev/null)" != 0 ]; then
    note "trial of $version never confirmed; rolling back before start"
    : > $rollback_pending
    sync
    return 0
  fi
  echo 1 > $attempts
  sync
  note "trial boot of $version"
  setsid sh $home/update.sh watch < /dev/null > /dev/null 2>&1 &
  return 0
}

count_boot() {
  if [ -f $planned_reboot ]; then
    rm -f $planned_reboot $unsettled
    sync
    return 0
  fi
  local count=$(number_in $unsettled)
  echo $((count + 1)) > $unsettled
  sync
  setsid sh $home/update.sh settle < /dev/null > /dev/null 2>&1 &
}

settle() {
  local up=$(uptime_seconds)
  [ "$up" -lt $settle_seconds ] && sleep $((settle_seconds - up))
  rm -f $unsettled
  sync
}

prepare_data() {
  if [ -f $rollback_pending ]; then
    restore_previous || { note "restore failed; trying again at the next boot"; return 1; }
    [ -f $trial ] || { end_go_back; return 0; }
    end_trial rolled-back
    return 0
  fi
  if [ -f $trial ] && ! files_match; then
    note "installed files of $(cat $trial) do not match the release; rolling back before start"
    restore_previous || { : > $rollback_pending; sync; return 1; }
    end_trial rolled-back
    return 0
  fi
  [ -f $trial ] || discard_staged_data
  revert_after_quick_boots
  return 0
}

revert_after_quick_boots() {
  [ "$(number_in $unsettled)" -ge $quick_boot_limit ] || return 0
  [ -f $previous/version ] || { note "$quick_boot_limit short boots in a row; no previous version"; return 0; }
  if kids_menu_on && ! previous_has kids-menu; then
    note "$quick_boot_limit short boots in a row; staying, because $(cat $previous/version) has no kids menu"
    return 0
  fi
  local from=$(cat $state/installed 2>/dev/null)
  note "$quick_boot_limit short boots in a row; going back to $(cat $previous/version)"
  restore_previous || return 1
  [ -n "$from" ] && echo "$from" > $state/failed
  echo reverted > $state/notice
  rm -rf $previous
  rm -f $unsettled
  sync
}

kids_menu_on() {
  is_gone $settings_lock || is_gone $kids_menu_rules && return 1
  ! grep -qE '^(opens=0|locked=0)$' $kids_menu_rules
}

previous_has() { grep -qxF "$1" $previous/abilities 2>/dev/null; }

watch_trial() {
  local version=$(cat $trial 2>/dev/null) waited=0 good=0
  while [ $waited -lt $confirm_seconds ]; do
    sleep $poll_seconds
    waited=$((waited + poll_seconds))
    [ -f $trial ] || return 0
    if healthy "$version"; then good=$((good + 1)); else good=0; fi
    [ $good -ge $healthy_polls ] || continue
    if files_match; then
      confirm "$version"
      return 0
    fi
    note "installed files of $version do not match the release"
    break
  done
  note "$version not healthy; rolling back at the next boot"
  : > $rollback_pending
  sync
  clean_reboot "rollback from $version"
}

healthy() {
  local status=$(wget -q -O - $status_url 2>/dev/null)
  case "$status" in *'"health":"ok"'*) ;; *) return 1 ;; esac
  [ -z "$1" ] || case "$status" in *"\"version\":\"$1\""*) ;; *) return 1 ;; esac
  if [ -f $trial_manifest ]; then
    case "$status" in *'"self_check":"ok"'*) ;; *) return 1 ;; esac
  fi
  if expected tvheadend; then wget -q -O /dev/null $tvheadend_url 2>/dev/null || return 1; fi
  if expected web && web_app_enabled; then wget -q -O /dev/null $web_url 2>/dev/null || return 1; fi
  return 0
}

expected() {
  [ -f $baseline ] || return 0
  grep -qxF "$1" $baseline
}

record_baseline() {
  : > $baseline.new
  wget -q -O /dev/null $tvheadend_url 2>/dev/null && echo tvheadend >> $baseline.new
  web_app_enabled && wget -q -O /dev/null $web_url 2>/dev/null && echo web >> $baseline.new
  mv $baseline.new $baseline
  note "health before the update: $(tr '\n' ' ' < $baseline)"
}

web_app_enabled() {
  [ -x $data/freetvbox-web ] && { [ -f $data/freetvbox-web.enabled ] || [ -f $data/phone-web.enabled ]; }
}

files_match() {
  [ -f $trial_files ] || return 0
  local sum name
  while read sum name; do
    [ "$(md5_of $name)" = "$sum" ] || { note "$name differs from the release"; return 1; }
  done < $trial_files
  return 0
}

md5_of() { md5sum $data/$1 2>/dev/null | cut -d' ' -f1; }

confirm() {
  end_trial installed
  note "$1 confirmed"
}

restore_previous() {
  [ -d $previous ] || { previous_is_gone; return; }
  stage_previous && place_previous
}

previous_is_gone() {
  is_gone $previous || { note "could not read the previous files"; return 1; }
  note "no previous files to restore"
}

stage_previous() {
  for name in $data_files; do
    is_gone $previous/$name && continue
    cp $previous/$name $data/$name.new && chmod 755 $data/$name.new ||
      { discard_staged_data; return 1; }
  done
  sync
}

place_previous() {
  local failed=0
  for name in $data_files; do
    if ! is_gone $previous/$name; then
      mv $data/$name.new $data/$name || cmp -s $previous/$name $data/$name || failed=1
    elif grep -qxF "$name" $previous/absent 2>/dev/null; then
      rm -f $data/$name
    fi
  done
  sync
  [ $failed = 0 ] && disk_answers || return 1
  note "previous files restored"
}

disk_answers() {
  [ -z "$(ls -l $previous 2>&1 > /dev/null)" ] &&
    touch $data/.write-check 2> /dev/null && rm -f $data/.write-check
}

end_go_back() {
  rm -rf $previous
  sync
  rm -f $rollback_pending
  sync
}

end_trial() {
  local version=$(cat $trial 2>/dev/null)
  if [ $1 = installed ]; then
    echo "$version" > $state/installed
    rm -f $failures
  else
    record_failure "$version"
    echo rolled-back > $state/notice
    rm -rf $previous
  fi
  rm -f $trial
  sync
  rm -f $attempts $rollback_pending $trial_files $trial_manifest $trial_signature $baseline
  sync
}

record_failure() {
  [ -n "$1" ] || return 0
  local count=$(awk -v version="$1" '$1 == version { print $2 }' $failures 2>/dev/null)
  count=$((${count:-0} + 1))
  echo "$1 $count" > $failures
  [ $count -ge $retry_limit ] && echo "$1" > $state/failed
  note "$1 failed $count of $retry_limit times"
}

apply() {
  local version=$1 current=$2
  [ -n "$version" ] && [ "$(cat $next/version 2>/dev/null)" = "$version" ] || {
    note "apply of $version stopped: no verified download"
    exit 1
  }
  [ -f $trial ] && { note "apply of $version stopped: a trial of $(cat $trial) is running"; exit 1; }
  [ -f $home/uninstall/requested ] && { note "apply of $version stopped: an uninstall is waiting"; exit 1; }
  check_scripts "$version"
  record_baseline
  save_previous "$current" || stop_apply "$version" "could not save the running files"
  stage_files || stop_apply "$version" "could not copy the new files"
  echo 0 > $attempts
  echo "$version" > $trial
  sync
  place_new_files || undo_apply "$version"
  note "$version applied"
  clean_reboot "update to $version"
}

place_new_files() {
  local failed=0
  for name in $data_files; do
    [ -f $data/$name.new ] || continue
    mv $data/$name.new $data/$name || failed=1
  done
  sync
  return $failed
}

undo_apply() {
  restore_previous || { note "restore failed; the next boot rolls back"; return 0; }
  rm -f $trial
  sync
  rm -rf $attempts $previous
  stop_apply "$1" "could not replace the installed files"
}

check_scripts() {
  for name in $data_files; do
    case $name in *.sh) ;; *) continue ;; esac
    [ -f $next/$name ] || continue
    sh -n $next/$name || stop_apply "$1" "$name does not parse"
  done
}

save_previous() {
  rm -rf $previous.new
  mkdir -p $previous.new || return 1
  : > $previous.new/absent
  for name in $data_files; do
    if is_gone $data/$name; then echo $name >> $previous.new/absent
    else cp $data/$name $previous.new/$name || return 1
    fi
  done
  echo "$1" > $previous.new/version || return 1
  save_abilities "$1"
  sync
  rm -f $previous/version && rm -rf $previous && mv $previous.new $previous && sync
}

save_abilities() {
  local version=
  read version 2>/dev/null < $abilities
  [ -n "$1" ] && [ "$version" = "$1" ] && cp $abilities $previous.new/abilities
  return 0
}

stage_files() {
  : > $trial_files.new || return 1
  for name in $data_files; do
    is_gone $next/$name && continue
    cp $next/$name $data/$name.new && chmod 755 $data/$name.new || return 1
    echo "$(md5sum $next/$name | cut -d' ' -f1) $name" >> $trial_files.new || return 1
  done
  cp $next/manifest.json $trial_manifest && cp $next/manifest.sig $trial_signature || return 1
  mv $trial_files.new $trial_files
  sync
}

discard_staged_data() {
  for name in $data_files; do rm -f $data/$name.new; done
}

stop_apply() {
  rm -f $trial_files.new $trial_files $trial_manifest $trial_signature
  discard_staged_data
  note "apply of $1 stopped: $2"
  record_failure "$1"
  sync
  exit 1
}

revert() {
  [ -f $trial ] && { note "go back stopped: a trial is running"; exit 1; }
  [ -f $home/uninstall/requested ] && { note "go back stopped: an uninstall is waiting"; exit 1; }
  [ -f $previous/version ] || { note "go back stopped: no previous version"; exit 1; }
  local to="$(cat $previous/version)"
  note "going back from ${1:-the running version} to $to"
  stage_previous || { note "go back stopped: could not copy the previous files"; exit 1; }
  [ -n "$1" ] && echo "$1" > $state/failed
  echo reverted > $state/notice
  : > $rollback_pending
  sync
  place_previous || { note "go back stopped: restore failed; trying again at the next boot"; exit 1; }
  end_go_back
  clean_reboot "go back to $to"
}

clean_reboot() {
  note "clean reboot: $1"
  [ "$2" = now ] || wait_for_channel_scan
  stop_watchdog
  stop_legacy_tvheadend_supervisor
  save_clock
  stop_tvheadend
  : > $planned_reboot
  sync
  start_forced_reboot
  reboot
}

wait_for_channel_scan() {
  local waited=0
  while channel_scan_running && [ $waited -lt $channel_scan_wait_seconds ]; do
    [ $waited = 0 ] && note "waiting for the channel scan to finish"
    sleep $channel_scan_poll_seconds
    waited=$((waited + channel_scan_poll_seconds))
  done
}

channel_scan_running() {
  case "$(wget -q -O - $channel_scan_url 2>/dev/null)" in
    *'"stage":"checking_frequencies"'* | *'"stage":"scanning"'*) return 0 ;;
    *'"stage":"adding_channels"'*) return 0 ;;
  esac
  return 1
}

start_forced_reboot() {
  setsid sh -c "sleep $forced_reboot_seconds; sync; reboot -f" < /dev/null > /dev/null 2>&1 &
}

stop_watchdog() {
  mkdir -p $watchdog_run
  : > $watchdog_run/stop
}

stop_legacy_tvheadend_supervisor() {
  [ -x $alpine/usr/bin/pkill ] || return 0
  chroot $alpine /usr/bin/env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin \
    pkill -f tvheadend-supervise > /dev/null 2>&1
  return 0
}

save_clock() {
  local now=$(date +%s)
  [ "$now" -ge $clock_floor ] 2>/dev/null || return 0
  echo $now > $data/clock.saved.new && mv $data/clock.saved.new $data/clock.saved
}

stop_tvheadend() {
  pidof tvheadend > /dev/null || return 0
  killall -TERM tvheadend 2>/dev/null
  local waited=0
  while pidof tvheadend > /dev/null && [ $waited -lt $tvheadend_stop_seconds ]; do
    sleep 1
    waited=$((waited + 1))
  done
  if pidof tvheadend > /dev/null; then note "TVHeadend still running after ${waited}s"
  else note "TVHeadend stopped after ${waited}s"
  fi
}

is_gone() {
  case "$(ls -d $1 2>&1)" in *": No such file or directory") return 0 ;; esac
  return 1
}

number_in() {
  local value=$(cat $1 2>/dev/null)
  case "$value" in ''|*[!0-9]*) echo 0 ;; *) echo $value ;; esac
}

uptime_seconds() { cut -d. -f1 /proc/uptime; }

note() {
  echo "$(date '+%F %T') UPDATE $*" >> $update_log
  echo "UPDATE $*" >&2
}

main "$@"
