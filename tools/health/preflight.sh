#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

logs=build/health/preflight
status=$logs/status
full_stamp=build/health/preflight-passed
quick_stamp=build/health/preflight-quick-passed
stop_grace_seconds=10
checks=
left_out=
missing=
names_only=
queue=
heavy_queue=
heavy_at_once=3
chains_at_least=3
settle_seconds=${FREETVBOX_SETTLE_SECONDS:-20}
build_mac_inputs="third-party vendor-harvest alpine/alpine-rootfs.tar.gz boot-hook/hook.so
  installer/payload reference"
shared_files='./ui/embed-fonts.sh && ./ui/embed-game-art.sh && ./ui/host/build-lvgl.sh'
build_mac=${FTB_REMOTE:-$HOME/.local/bin/ftb-remote}
[ -x "$build_mac" ] && [ -z "${FREETVBOX_LOCAL_ONLY:-}" ] || build_mac=

main() {
  local tier stamp key commit started clean_at_start=yes
  tier=$(tier_from "${1:-}")
  stamp=$full_stamp
  [ "$tier" = full ] || stamp=$quick_stamp
  key=$(sh tools/health/content-key.sh)
  commit=$(git rev-parse HEAD)
  git diff --quiet HEAD || clean_at_start=no
  started=$(date +%s)
  rm -f $stamp
  rm -rf $logs
  mkdir -p $status
  trap stop_and_exit INT TERM
  echo "Preflight, $tier tier, $(place_name)"
  [ -z "$build_mac" ] || run_serial build-mac prepare_build_mac
  run_serial prepare in_checkout sh -c "$shared_files"
  [ "$tier" = full ] || name_full_only_checks
  find_missing_chains
  set -m
  "${tier}_checks"
  set +m
  if ! wait_for_checks; then
    report_failure "$started"
    exit 1
  fi
  print_table
  echo "PREFLIGHT PASSED in $(duration $(($(date +%s) - started)))"
  stamp_tree "$stamp" "$key" "$commit" "$clean_at_start"
  print_not_run
}

tier_from() {
  case "$1" in
    "") echo full ;;
    --quick) echo quick ;;
    *) echo "Usage: sh tools/health/preflight.sh [--quick]" >&2; exit 2 ;;
  esac
}

full_checks() {
  full_only_checks
  quick_checks
  start_container_tests
}

name_full_only_checks() {
  names_only=yes
  full_only_checks
  start_container_tests
  names_only=
}

full_only_checks() {
  start sanitize-leak-tests sh tools/health/host-sanitize.sh leak-tests
  start sanitize-leak-walk sh tools/health/host-sanitize.sh leak-walk
  start sanitize-asan-walk sh tools/health/host-sanitize.sh asan-walk
  start sanitize-asan-tests sh tools/health/host-sanitize.sh asan-tests
  start host-preview-1080 env FREETVBOX_HOST_SCALE=1.5 HOST_OUT=build/host-1080 ./ui/host/build-host.sh
  start soak sh tools/health/host-soak.sh
  start installer-window sh installer-app/test/e2e/container/run.sh
}

start_container_tests() {
  local chain
  read_list container-list sh tools/container-tests.sh chains
  for chain in $list; do
    start_in_turn "box-$chain" sh tools/container-tests.sh run "$chain"
  done
}

quick_checks() {
  start installer-tests sh -c 'cd installer && npm test'
  start box-programs sh -c 'sh tools/build-box.sh && sh freetvbox-games/tests/restored-colours.sh && sh freetvbox-games/tests/two-player.sh'
  start host-preview ./ui/host/build-host.sh
  start host-plain-look sh tools/health/host-plain-look.sh
  start host-game-boards sh tools/health/host-game-boards.sh
  start host-voice sh tools/health/host-voice.sh
  start games-host-build ./freetvbox-games/build-host.sh
  start unit-tests env FREETVBOX_NEEDS_MAKER_LIBRARY=1 sh freetvboxd/tests/run.sh native
  start arm-tests sh freetvboxd/tests/run.sh arm
  start_shell_tests
  start web-app-tests sh tools/health/web-tests.sh
  start release-tests sh -c 'node --test tools/release.test.mjs tools/test-image.test.mjs tools/health/preflight.test.mjs freetvbox-games/tests/core-patch.test.mjs'
  start installer-app-tests sh -c 'cd installer-app && npm test'
  start powershell-tests sh tools/test-powershell.sh
}

start_shell_tests() {
  local place
  read_list shell-list sh tools/shell-tests.sh places
  for place in $list; do
    start "shell-$place" sh tools/shell-tests.sh "$place"
  done
}

read_list() {
  local name=$1
  shift
  list=$("$@" 2> $logs/$name.log) || list=
  set -- "$*" $list
  [ $# -lt 3 ] || case "$list" in *[[:space:]]end) list=${list%end}; return 0 ;; esac
  list=
  echo "No whole list came from: $1" >> $logs/$name.log
  checks="$checks $name"
  echo "FAIL 0" > $status/$name.result
}

find_missing_chains() {
  local chain
  for chain in $(sh tools/container-tests.sh missing 2> /dev/null || echo unknown); do
    missing="$missing box-$chain"
  done
}

place_name() {
  [ -n "$build_mac" ] && echo "on the build Mac" || echo "on this Mac"
}

prepare_build_mac() {
  FTB_SUFFIX=-preflight FTB_INPUTS="$build_mac_inputs" FTB_NO_COPY_BACK=1 \
    "$build_mac" "$PWD" "sh tools/health/build-mac.sh ready"
}

in_checkout() {
  if [ -n "$build_mac" ]; then
    FTB_SUFFIX=-preflight FTB_NO_SYNC=1 FTB_NO_COPY_BACK=1 \
      "$build_mac" "$PWD" "$(remote_command "$@")"
  else
    "$@"
  fi
}

remote_command() {
  local word
  printf 'mkdir -p build/health && ps -o pgid= -p $$ >> build/health/build-mac-groups &&'
  printf ' BUILDX_NO_DEFAULT_ATTESTATIONS=1'
  for word in "$@"; do printf ' %s' "$(printf '%s' "$word" | sed 's/[^A-Za-z0-9_./=-]/\\&/g')"; done
}

stop_build_mac() {
  [ -z "$build_mac" ] || FTB_SUFFIX=-preflight FTB_NO_SYNC=1 FTB_NO_COPY_BACK=1 \
    "$build_mac" "$PWD" "sh tools/health/build-mac.sh stop" || :
}

fetch_build_mac_results() {
  [ -z "$build_mac" ] || FTB_SUFFIX=-preflight FTB_NO_SYNC=1 FTB_BACK_SKIP="host host-1080" \
    "$build_mac" "$PWD" true || :
}

run_serial() {
  local name=$1
  shift
  checks="$checks $name"
  run_check "$name" "$@"
  passed "$name" || { report_failure "$started"; exit 1; }
}

start() {
  local name=$1 earlier=$heavy_queue
  shift
  [ -z "$names_only" ] || { left_out="$left_out $name"; return 0; }
  checks="$checks $name"
  heavy_queue="$heavy_queue $name"
  { wait_for_place "$name" "$earlier"; run_check "$name" in_checkout "$@"; } &
  echo $! > $status/$name.group
}

start_in_turn() {
  local name=$1 earlier=$queue
  shift
  [ -z "$names_only" ] || { left_out="$left_out $name"; return 0; }
  checks="$checks $name"
  queue="$queue $name"
  { wait_for_turn "$name" "$earlier"; run_check "$name" in_checkout "$@"; } &
  echo $! > $status/$name.group
}

wait_for_place() {
  while ! all_have_turn $2 || [ "$(running_in "$2")" -ge $heavy_at_once ]; do sleep 0.2; done
  : > $status/$1.turn
}

wait_for_turn() {
  while [ "$(running_in "$heavy_queue")" -gt 0 ]; do sleep 1; done
  while ! all_have_turn $2; do sleep 1; done
  while [ "$(running_in "$2")" -ge $chains_at_least ]; do
    sleep "$settle_seconds"
    [ "$(free_processors)" -lt 1 ] || break
  done
  : > $status/$1.turn
}

all_have_turn() {
  local name
  for name in "$@"; do [ -f $status/$name.turn ] || return 1; done
}

running_in() {
  local name count=0
  for name in $1; do [ -f $status/$name.result ] || count=$((count + 1)); done
  echo $count
}

free_processors() {
  in_checkout sh tools/health/free-processors.sh 2> /dev/null | grep -E '^[0-9]+$' || echo 0
}

run_check() {
  local name=$1 check_started result=pass
  shift
  check_started=$(date +%s)
  "$@" > $logs/$name.log 2>&1 < /dev/null || result=FAIL
  echo "$result $(($(date +%s) - check_started))" > $status/$name.result.tmp
  mv $status/$name.result.tmp $status/$name.result
}

wait_for_checks() {
  while ! all_finished; do
    fail_dead_checks
    [ -z "$(first_failure)" ] || { stop_checks 2> /dev/null; return 1; }
    sleep 1
  done
  wait
  [ -z "$(first_failure)" ]
}

fail_dead_checks() {
  local name group
  for name in $checks; do
    [ ! -f $status/$name.result ] && [ -f $status/$name.group ] || continue
    group=$(cat $status/$name.group)
    ! kill -0 "$group" 2> /dev/null || continue
    [ ! -f $status/$name.result ] || continue
    echo "The process of this check stopped with no result" >> $logs/$name.log
    echo "FAIL 0" > $status/$name.result
  done
}

all_finished() {
  local name
  for name in $checks; do
    [ -f $status/$name.result ] || return 1
  done
}

first_failure() {
  local name
  for name in $checks; do
    if failed "$name"; then
      echo "$name"
      return 0
    fi
  done
}

passed() {
  [ "$(result_of "$1")" = pass ]
}

failed() {
  [ "$(result_of "$1")" = FAIL ]
}

result_of() {
  cut -d ' ' -f 1 $status/$1.result 2>/dev/null || :
}

stop_checks() {
  local groups
  groups=$(running_groups)
  signal_groups TERM $groups
  sh tools/health/stop-containers.sh
  stop_build_mac
  wait_until_gone $groups
  signal_groups KILL $groups
  sh tools/health/stop-containers.sh
  wait 2>/dev/null || :
}

running_groups() {
  local name
  for name in $checks; do
    [ ! -f $status/$name.group ] || [ -f $status/$name.result ] || cat $status/$name.group
  done
}

signal_groups() {
  local signal=$1 group
  shift
  for group in "$@"; do
    kill -"$signal" -- "-$group" 2>/dev/null || :
    kill -CONT -- "-$group" 2>/dev/null || :
  done
}

wait_until_gone() {
  local waited=0
  while any_group_alive "$@" && [ $waited -lt $stop_grace_seconds ]; do
    sleep 1
    waited=$((waited + 1))
  done
}

any_group_alive() {
  local group
  for group in "$@"; do
    pgrep -g "$group" > /dev/null && return 0
  done
  return 1
}

stop_and_exit() {
  trap - INT TERM
  echo
  echo "Preflight interrupted: stopping the checks"
  stop_checks 2> /dev/null
  print_table
  print_not_run
  exit 130
}

report_failure() {
  local name
  name=$(first_failure)
  fetch_build_mac_results
  print_table
  print_not_run
  echo "== Last lines of $logs/$name.log"
  tail -n 30 $logs/$name.log
  echo "PREFLIGHT FAILED at $name after $(duration $(($(date +%s) - $1))): see $logs/$name.log"
}

print_table() {
  local name result seconds
  for name in $checks; do
    if [ -f $status/$name.result ]; then
      read -r result seconds < $status/$name.result
      printf '%-20s %-8s %s\n' "$name" "$result" "$(duration "$seconds")"
    else
      printf '%-20s %s\n' "$name" stopped
    fi
  done
}

print_not_run() {
  local name
  grep -sh '^WEB BROWSER TESTS SKIPPED' $logs/web-app-tests.log || :
  cat $logs/*.log | grep '^NOT RUN: ' | sort -u || :
  for name in $checks; do skipped_tests "$name"; done
  [ -z "$missing" ] || echo "NOT RUN, because this copy has no tvh-test:$missing"
  [ -z "$left_out" ] || echo "NOT RUN in the quick tier:$left_out"
}

skipped_tests() {
  sed -n -E "s/^ *﹣ (.*) \([0-9.]+ms\) # (.*)$/NOT RUN: \1: skipped in $1 (\2)/p" $logs/$1.log 2> /dev/null || :
}

stamp_tree() {
  local stamp=$1 key=$2 commit=$3 clean_at_start=$4
  if [ "$clean_at_start" = no ] || ! git diff --quiet HEAD; then
    echo "Not stamped: the tree has uncommitted changes, so the pass does not match commit $commit"
    return 0
  fi
  if [ "$(sh tools/health/content-key.sh)" != "$key" ]; then
    echo "Not stamped: HEAD changed during the run"
    return 0
  fi
  echo "$key $commit$missing" > $stamp
  echo "Stamped $stamp for the tree of commit $commit (the version line does not count)"
}

duration() {
  printf '%dm %02ds' $(($1 / 60)) $(($1 % 60))
}

main "$@"
