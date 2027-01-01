#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

out=$(pwd)/build/health/sanitize
parts="asan-tests asan-walk leak-tests leak-walk"
leak_checks_at_once=4
leak_check_seconds=1800
longest_leak_check=game_art_repair_test
sanitizers="-g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
  -Wno-deprecated-declarations"
walk_modes="FREETVBOX_SCREENSAVER_CLIP FREETVBOX_SCREENSAVER_COLLISION_CLIP FREETVBOX_GAME_MOTION
  FREETVBOX_LIVE_MENU_VARIANTS"
export ASAN_OPTIONS=detect_stack_use_after_return=1:strict_string_checks=1:check_initialization_order=1
export UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1
export FREETVBOX_HOST_DISCARD_CAPTURES=1

main() {
  local part
  for part in ${1:-$parts}; do
    case " $parts " in *" $part "*) ;; *) echo "Unknown part $part; use one of: $parts" >&2; exit 2 ;; esac
    (run_part "$part")
  done
  echo "HOST SANITIZE PASSED"
}

run_part() {
  directory=$out/$1
  rm -rf "$directory"
  mkdir -p "$directory"
  trap remove_builds EXIT
  "$(echo "$1" | tr - _)"
}

asan_tests() {
  step "Unit tests with AddressSanitizer and UndefinedBehaviorSanitizer"
  TEST_CFLAGS="$sanitizers" TEST_OUT=$directory/build sh freetvboxd/tests/run.sh native \
    > $directory/asan-tests.log 2>&1 || fail_with $directory/asan-tests.log
}

asan_walk() {
  step "Host capture walk with AddressSanitizer and UndefinedBehaviorSanitizer"
  build_preview "$sanitizers"
  walk_all run_plain
}

leak_tests() {
  local test tests
  step "Leak check of the unit tests (leaks --atExit)"
  TEST_CFLAGS="-g" TEST_OUT=$directory/build sh freetvboxd/tests/run.sh native > $directory/tests.log 2>&1 \
    || fail_with $directory/tests.log
  tests=$(longest_first $directory/build/*_test)
  [ "$(echo "$tests" | wc -l)" -eq "$(ls $directory/build/*_test | wc -l)" ] ||
    { echo "HOST SANITIZE FAILED: the list of the leak checks is not whole" >&2; exit 1; }
  for test in $tests; do
    wait_for_free_slot
    check_leaks "$(basename "$test")" "$test" &
  done
  wait_for_all
}

longest_first() {
  printf '%s\n' "$@" | awk -v longest="/$longest_leak_check" '
    index($0, longest) { print; next }
    { others = others $0 "\n" }
    END { printf "%s", others }'
}

wait_for_free_slot() {
  while [ "$(jobs -p | wc -l)" -ge $leak_checks_at_once ]; do sleep 0.2; done
}

wait_for_all() {
  local pid failures=0
  for pid in $(jobs -p); do
    wait "$pid" || failures=$((failures + 1))
  done
  [ ! -s "$directory/failures" ] || failures=$(wc -l < "$directory/failures" | tr -d ' ')
  [ "$failures" = 0 ] || { echo "HOST SANITIZE FAILED: $failures checks failed" >&2; exit 1; }
}

leak_walk() {
  step "Leak check of the host capture walk (leaks --atExit)"
  build_preview -g
  walk_all check_leaks
}

build_preview() {
  UI_HOST_FLAGS="$1" FREETVBOX_HOST_BUILD_ONLY=1 HOST_OUT=$directory/build ./ui/host/build-host.sh
}

walk_all() {
  local runner=$1 mode
  (walk "$runner" walk) &
  (export FREETVBOX_HOST_SCALE=1.5; walk "$runner" walk-1080) &
  for mode in $walk_modes; do
    (export "$mode=1"; walk "$runner" "$(echo "$mode" | sed 's/^FREETVBOX_//' | tr 'A-Z_' 'a-z-')") &
  done
  wait_for_all
}

walk() {
  local runner=$1 name=$2 preview=$directory/build/preview-$2
  cp $directory/build/preview "$preview"
  $runner "$name" "$preview" "$directory/walk-$name"
}

run_plain() {
  local name=$1 preview=$2 walk_directory=$3 log=$directory/asan-$1.log
  mkdir -p "$walk_directory"
  "$preview" "$walk_directory" > "$log" 2>&1 || fail_with "$log"
  echo "  $name: clean"
}

check_leaks() {
  local name=$1 program=$2 walk_directory=${3:-}
  local log=$directory/leaks-$name.log
  [ -z "$walk_directory" ] || mkdir -p "$walk_directory"
  if run_leaks "$log" "$program" $walk_directory; then
    echo "  $name: no leaks"
    return 0
  fi
  grep -E "leaks for|total leaked bytes|^Leak:|^STACK OF|^ *[0-9]+ +[^ ]+ +0x" "$log" | head -n 40 >&2
  fail_with "$log"
}

run_leaks() {
  local log=$1 program=$2 attempt result
  shift
  for attempt in 1 2 3; do
    MallocStackLogging=1 leaks --atExit -- "$@" > "$log" 2>&1 &
    wait_for_leaks $! "$log" && result=0 || result=$?
    pkill -KILL -f "$program( |$)" 2>/dev/null
    [ "$result" -eq 0 ] && return 0
    grep -q "unable to instantiate a memory scanner" "$log" || return 1
  done
  return 1
}

wait_for_leaks() {
  local leaks_pid=$1 log=$2 waited=0 child
  while kill -0 "$leaks_pid" 2>/dev/null; do
    for child in $(stopped_grandchildren "$leaks_pid"); do kill -CONT "$child" 2>/dev/null; done
    sleep 0.2
    waited=$((waited + 1))
    [ $waited -lt $((leak_check_seconds * 5)) ] || { abandon_leaks "$leaks_pid" "$log"; break; }
  done
  wait "$leaks_pid"
}

stopped_grandchildren() {
  ps -axo pid=,ppid=,stat= | awk -v root="$1" '
    { parent[$1] = $2; state[$1] = $3 }
    END {
      for (pid in parent) {
        ancestor = pid
        depth = 0
        while (ancestor in parent && ancestor != root && depth < 20) { ancestor = parent[ancestor]; depth++ }
        if (ancestor == root && depth >= 2 && state[pid] ~ /^T/) print pid
      }
    }'
}

abandon_leaks() {
  echo "TIMEOUT: leaks ran over $leak_check_seconds seconds; killing it and its test" >> "$2"
  pkill -KILL -P "$1" 2>/dev/null
  kill -KILL "$1" 2>/dev/null
}

remove_builds() {
  rm -rf "$directory/build" "$directory"/walk-*
}

step() {
  echo "== $*"
}

fail_with() {
  echo "$1" >> "$directory/failures"
  tail -n 40 "$1" >&2
  echo "HOST SANITIZE FAILED: see $1" >&2
  exit 1
}

main "$@"
