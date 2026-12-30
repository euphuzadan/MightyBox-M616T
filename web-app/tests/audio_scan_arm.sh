#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
if [ -z "${IN_SCAN_CONTAINER:-}" ]; then
  mkdir -p build/ads
  make_sample() {
    [ -s build/ads/$1.ts ] || ffmpeg -loglevel error -y -f lavfi -i testsrc2=size=320x180:rate=25 \
      -f lavfi -i "aevalsrc='if(between(t,300,480)*lt(mod(t-300,30),0.5),0,0.3*sin(2*PI*440*t))':s=48000" \
      -t 900 -c:v mpeg2video -b:v $3 -minrate $3 -maxrate $3 -bufsize 1M -c:a $2 -b:a 192k \
      -output_ts_offset 50000 -f mpegts build/ads/$1.ts
  }
  make_sample ac3 ac3 1500k
  make_sample mp2 mp2 1500k
  docker run --rm -m 1g -e IN_SCAN_CONTAINER=1 -v "$PWD":/v freetvbox-re \
    sh /v/web-app/tests/audio_scan_arm.sh
  exit $?
fi
work=/tmp/ads
failures=0

main() {
  mkdir -p $work
  build_program
  for sample in ac3 mp2; do
    whole $sample
    paced $sample
    growing $sample
  done
  lost_parent ac3
  [ $failures = 0 ] || { echo "audio_scan_arm: $failures failed"; exit 1; }
  echo "audio_scan_arm: ok"
}

build_program() {
  local lib=build/arm/ffmpeg/lib
  printf '%s\n' '#include "audio_scan.h"' \
    'void ff_aom_uninit_film_grain_params(void *unused);' \
    'void ff_aom_uninit_film_grain_params(void *unused) {(void)unused;}' \
    'int main(int count, char **words) {' \
    '  return audio_scan_main(words[1], count > 2 ? words[2] : 0);' '}' > $work/main.c
  arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -static -marm -march=armv7-a \
    -mfpu=vfpv3-d16 -mfloat-abi=hard -Iweb-app -Ibuild/arm/ffmpeg/include -o $work/scan \
    $work/main.c web-app/scan/audio_scan.c web-app/scan/scan_turns.c \
    web-app/scan/recording_source.c freetvboxd/large_file.c \
    $lib/libavformat.a $lib/libavcodec.a $lib/libavutil.a -lm
}

whole() {
  $work/scan build/ads/$1.ts > $work/$1.old
  grep -q '^END ' $work/$1.old || fail "$1 ends"
  [ "$(grep -c '^SILENCE' $work/$1.old)" -ge 6 ] || fail "$1 has its silences"
  sleep 5 | $work/scan build/ads/$1.ts whole > $work/$1.whole
  cmp $work/$1.old $work/$1.whole || fail "$1 is the same with orders"
}

paced() {
  local size=$(stat -c %s build/ads/$1.ts) began=$(date +%s%N) took want
  mkfifo $work/pipe.$1
  exec 8<> $work/pipe.$1
  echo "PACE 24576" >&8
  $work/scan build/ads/$1.ts whole < $work/pipe.$1 > $work/$1.paced
  exec 8>&-
  took=$((($(date +%s%N) - began) / 1000000))
  want=$((size / 24576 * 1000 / 1024))
  echo "$1 PACED_MS=$took LEAST_MS=$want"
  [ $took -ge $((want * 8 / 10)) ] || fail "$1 keeps its pace"
  cmp $work/$1.old $work/$1.paced || fail "$1 is the same at a slow pace"
}

growing() {
  local size=$(stat -c %s build/ads/$1.ts) step part=0 seen_before_end
  step=$((size / 12 + 77))
  mkfifo $work/grow.$1
  exec 9<> $work/grow.$1
  head -c $step build/ads/$1.ts > $work/$1.ts
  $work/scan $work/$1.ts follow < $work/grow.$1 > $work/$1.follow &
  local scanner=$!
  for part in 1 2 3 4 5 6 7 8 9 10 11; do
    sleep 1
    tail -c +$((part * step + 1)) build/ads/$1.ts | head -c $step >> $work/$1.ts
  done
  sleep 4
  kill -0 $scanner 2> /dev/null || fail "$1 waits for more at the end of a growing file"
  echo FINISH >&9
  wait $scanner || fail "$1 follower ends well"
  exec 9>&-
  cmp $work/$1.old $work/$1.follow || fail "$1 is the same when it is read while it grows"
}

lost_parent() {
  timeout 20 $work/scan build/ads/$1.ts follow < /dev/null > $work/lost ||
    fail "a follower with no parent ends"
}

fail() {
  echo "FAIL $1"
  failures=$((failures + 1))
}

main
