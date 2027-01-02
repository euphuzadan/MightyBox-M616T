#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
runner=$PWD/${1:-freetvbox-games/freetvbox-games}
released=$PWD/third-party/released-1.0.15/freetvbox-games
games=$PWD/build/restored-colours-games
box_libraries=$PWD/vendor-harvest/lib
out=/tmp/restored-colours
first_mega_drive_colour=ff42ff00
start_tries=5
failures=0

main() {
  mkdir -p $out
  ln -sf $box_libraries/ld-linux-armhf.so.3 /lib/ld-linux-armhf.so.3
  build check -Ifreetvboxd
  for system in md nes snes sms gg gba a26; do check_place $system $runner $runner; done
  check_first_colour
  build released-check -I$PWD/freetvbox-games/tests/released-1.0.15 -Ifreetvboxd
  check_place md $released $runner
  check_size
  [ $failures = 0 ] && echo "RESTORED COLOURS CHECK PASSED" && return
  echo "RESTORED COLOURS CHECK FAILED $failures"
  exit 1
}

build() {
  local name=$1
  shift
  arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -static -marm -march=armv7-a \
    -mfpu=vfpv3-d16 -mfloat-abi=hard "$@" -o $out/$name \
    freetvbox-games/tests/restored_colours_check.c
}

check_place() {
  local system=$1 keeper=$2 restorer=$3 kept restored
  rm -rf $out/saves
  mkdir -p $out/saves
  kept=$(check keep $keeper $system $out/saves) || kept=none
  [ $keeper = $runner ] || cp -R $out/saves $out/released-saves
  restored=$(show_restored $restorer $system) || restored="no picture"
  if [ "$(echo "$restored" | sort -u)" = "$kept" ] && [ "$(echo "$restored" | wc -l)" = 4 ]; then
    echo "$system: place of $(name $keeper), 4 pictures equal: $kept"
    return
  fi
  echo "FAIL $system: place of $(name $keeper)"
  echo "  before: $kept"
  echo "$restored" | sed 's/^/  after:  /'
  failures=$((failures + 1))
}

show_restored() {
  local tries=0 result
  while [ $tries -lt $start_tries ]; do
    rm -rf $out/copy
    cp -R $out/saves $out/copy
    result=0
    check restored $1 $2 $out/copy || result=$?
    [ $result = 3 ] || return $result
    tries=$((tries + 1))
  done
  return 1
}

check_first_colour() {
  rm -rf $out/saves
  mkdir -p $out/saves
  local shown=$(check first $runner md $out/saves)
  [ "$shown" = $first_mega_drive_colour ] && echo "md: first colour of a new game $shown" && return
  echo "FAIL md: first colour of a new game $shown, not $first_mega_drive_colour"
  failures=$((failures + 1))
}

check_size() {
  rm -rf $out/saves
  mkdir -p $out/saves
  check keep $runner md $out/saves > /dev/null
  local old=$(stat -c %s $out/released-saves/*.state) new=$(stat -c %s $out/saves/*.state)
  [ "$old" = "$new" ] && echo "md: a place has $new bytes, as in 1.0.15" && return
  echo "FAIL md: a place has $new bytes, $old in 1.0.15"
  failures=$((failures + 1))
}

check() {
  local program=$out/check
  [ $2 = $released ] && program=$out/released-check
  env LD_LIBRARY_PATH=$box_libraries $program $1 $2 "$(game $3)" $3 $4 $out/shared
}

game() {
  [ $1 = snes ] && echo $games/colours.sfc || echo $games/colours.$1
}

name() {
  [ $1 = $released ] && echo 1.0.15 || echo "this build"
}

main
