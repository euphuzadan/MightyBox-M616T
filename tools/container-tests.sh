#!/bin/sh
set -eu
repo=$(cd "$(dirname "$0")/.." && pwd)
installer=installer/test/containers
recorder=tvh-test/weak-scan
first_no_signal='^known version: '
second_no_signal='^a repair '
fourth_no_signal='adds each channel once|a second install'
first_journey='update server|default settings'
second_journey='own version name|never starts'

needs_recorder="$recorder/|/(journey|no-signal)/"

tests() {
  if has_recorder; then all_tests; else all_tests | grep -vE "$needs_recorder"; fi
}

has_recorder() { [ -d "$repo/$recorder" ]; }

all_tests() {
  cat <<EOF
dead-disk   freetvboxd/tests/dead_disk_test.sh
drive-1     $installer/drive/run.sh       1/2
drive-2     $installer/drive/run.sh       2/2
no-signal-1 $installer/no-signal/run.sh
scan-7      $recorder/cut-copies.mjs  2/4
no-signal-2 $installer/no-signal/run.sh
no-signal-3 $installer/no-signal/run.sh
no-signal-4 $installer/no-signal/run.sh
scan-4      $recorder/better-copy.mjs 2/3
scan-5      $recorder/better-copy.mjs 3/3
scan-2      $recorder/rig.mjs
network     $installer/run.sh
network     $installer/silent/run.sh
journey-1   $installer/journey/run.sh
journey-2   $installer/journey/run.sh
scan-3      $recorder/better-copy.mjs 1/3
short       $installer/clear/run.sh
short       $installer/fetch-file/run.sh
short       $installer/copy/run.sh
short       $installer/windows/run.sh
short       $installer/restore/run.sh
scan-9      $recorder/cut-copies.mjs  4/4
scan-1      $recorder/no-channels.mjs
scan-1      $recorder/both-copies.mjs
scan-6      $recorder/cut-copies.mjs  1/4
scan-8      $recorder/cut-copies.mjs  3/4
journey-3   $installer/journey/run.sh
ssh         $installer/ssh/run.sh
scan-10     $recorder/second-region.mjs 1/12
scan-11     $recorder/second-region.mjs 2/12
scan-12     $recorder/second-region.mjs 3/12
scan-13     $recorder/second-region.mjs 4/12
scan-14     $recorder/second-region.mjs 5/12
scan-15     $recorder/second-region.mjs 6/12
scan-16     $recorder/second-region.mjs 7/12
scan-17     $recorder/second-region.mjs 8/12
scan-18     $recorder/second-region.mjs 9/12
scan-19     $recorder/second-region.mjs 10/12
scan-20     $recorder/second-region.mjs 11/12
scan-21     $recorder/second-region.mjs 12/12
by-hand     $installer/drive/erase.container.mjs
EOF
}

why_by_hand() {
  case "$1" in
    */erase.container.mjs) echo "drive-2 runs a part of it; after a change to the drive set-up run $installer/drive/run.sh, about 1 hour" ;;
  esac
}

main() {
  case "${1:-}" in
    chains) chains; echo end ;;
    missing) missing_chains ;;
    list) tests ;;
    check) check_list ;;
    run) check_list; run_chain "$2" ;;
    *) refuse "Use: sh tools/container-tests.sh chains|missing|list|check|run <chain>" ;;
  esac
}

chains() { tests | awk '$1 != "by-hand" && !seen[$1]++ { print $1 }'; }

missing_chains() {
  has_recorder || all_tests | grep -E "$needs_recorder" | awk '$1 != "by-hand" && !seen[$1]++ { print $1 }'
}

tests_in() { tests | awk -v chain="$1" '$1 == chain { print $2 }'; }

share_of() { tests | awk -v chain="$1" -v file="$2" '$1 == chain && $2 == file { print $3 }'; }

check_list() {
  local file
  for file in $(find_container_tests); do
    all_tests | awk '{ print $2 }' | grep -qxF "$file" || refuse "$file is in no line of tools/container-tests.sh, so nothing runs it"
  done
  for file in $(tests | awk '{ print $2 }'); do
    [ -f "$repo/$file" ] || refuse "tools/container-tests.sh lists $file, but there is no such file"
  done
  tests | awk '$3 { split($3, part, "/"); seen[$2]++; sum[$2] += part[1]; of[$2] = part[2] }
    END { for (file in of) if (seen[file] != of[file] || sum[file] != of[file] * (of[file] + 1) / 2) print file }' |
    grep . && refuse "The shares of these tests do not add up"
  for file in $(tests_in by-hand); do
    [ -n "$(why_by_hand "$file")" ] || refuse "$file has no reason to be left out"
    echo "NOT RUN: $file: $(why_by_hand "$file")"
  done
  has_recorder || for file in $(all_tests | grep -E "$needs_recorder" | awk '!seen[$2]++ { print $2 }'); do
    echo "NOT RUN: $file: this copy of the repository has no $recorder"
  done
}

find_container_tests() {
  cd "$repo"
  ls $installer/run.sh $installer/*/run.sh
  ! has_recorder || grep -l '^await main()' $recorder/*.mjs
}

run_chain() {
  local chain=$1 file started
  [ -n "$(tests_in "$chain")" ] || refuse "Unknown chain $chain; use one of: $(chains | tr '\n' ' ')"
  for file in $(tests_in "$chain"); do
    started=$(date +%s)
    run_one "$chain" "$file" || refuse "Container tests failed in $file"
    echo "$file: passed in $(($(date +%s) - started))s"
  done
}

run_one() {
  local chain=$1 file=$2 share
  share=$(share_of "$1" "$2")
  case "$chain $file" in
    "no-signal-1 "*) sh "$repo/$file" "$first_no_signal" "$fourth_no_signal" ;;
    "no-signal-2 "*) sh "$repo/$file" "$second_no_signal" ;;
    "no-signal-3 "*) sh "$repo/$file" . "$first_no_signal|$second_no_signal" ;;
    "no-signal-4 "*) sh "$repo/$file" "$fourth_no_signal" ;;
    "journey-1 "*) sh "$repo/$file" "$first_journey" ;;
    "journey-2 "*) sh "$repo/$file" "$second_journey" ;;
    "journey-3 "*) sh "$repo/$file" . "$first_journey|$second_journey" ;;
    *dead_disk_test.sh) SHARD=dead-disk sh "$repo/$installer/drive/run.sh" ;;
    *.mjs) RIG=$(basename "$file" .mjs) SHARD=$share LIMIT_SECONDS=${LIMIT_SECONDS:-2700} \
      sh "$repo/$recorder/run.sh" ;;
    *) SHARD=$share sh "$repo/$file" ;;
  esac
}

refuse() {
  echo "$1" >&2
  exit 1
}

main "$@"
