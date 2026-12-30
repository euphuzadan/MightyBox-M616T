#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
./web-app/embed-assets.sh > /dev/null
./web-app/build-ffmpeg.sh > /dev/null
docker run --rm -v "$PWD":/v freetvbox-re sh -c '
set -eu
l=/v/vendor-harvest/lib
S=/usr/arm-linux-gnueabihf/lib
B=$(arm-linux-gnueabihf-gcc -print-file-name=crtbegin.o)
E=$(arm-linux-gnueabihf-gcc -print-file-name=crtend.o)
arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
  -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie \
  -marm -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -I/v/web-app -I/v/ui -I/v/build/arm/ffmpeg/include \
  -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 -Wl,--build-id=none -Wl,--no-as-needed -Wl,--hash-style=both \
  -Wl,-rpath-link,$l -Wl,--gc-sections \
  -o /v/web-app/freetvbox-web $S/crt1.o $S/crti.o $B /v/web-app/*.c /v/freetvboxd/cjson/cJSON.c \
  /v/freetvboxd/large_file.c /v/freetvboxd/game_files.c /v/freetvboxd/game_times.c /v/freetvboxd/cancel_recording.c /v/freetvboxd/guide_event.c /v/freetvboxd/recording_rules.c /v/freetvboxd/watch_words.c /v/freetvboxd/watch_words_guide.c \
  /v/freetvboxd/recorded_length.c /v/freetvboxd/pin_gate.c /v/freetvboxd/own_stream_rules.c /v/freetvboxd/voice_intent.c \
  /v/build/generated/web-assets.c /v/web-app/scan/audio_scan.c \
  /v/web-app/scan/scan_turns.c /v/web-app/scan/recording_source.c /v/web-app/scan/picture_maker.c /v/web-app/scan/small_picture.c \
  /v/web-app/scan/screen_picture.c \
  /v/freetvboxd/recording_pictures_file.c \
  /v/build/arm/ffmpeg/lib/libavformat.a /v/build/arm/ffmpeg/lib/libavcodec.a \
  /v/build/arm/ffmpeg/lib/libavutil.a \
  $l/libm.so.6 $l/libpthread.so.0 $l/libdl.so.2 $l/libc.so.6 $l/ld-linux-armhf.so.3 -lgcc $E $S/crtn.o
cd /v/web-app
cp freetvbox-web /v/build/arm/freetvbox-web.debug
arm-linux-gnueabihf-strip freetvbox-web
arm-linux-gnueabihf-readelf -h freetvbox-web | grep -E "Flags:"
arm-linux-gnueabihf-readelf -d freetvbox-web | grep NEEDED | sed "s/.*library: //" | tr "\n" " "; echo
arm-linux-gnueabihf-nm -D --undefined-only freetvbox-web | grep -E "@GLIBC_2\.(19|2[0-9]|3[0-9])|__isoc23" && { echo "ERROR: symbol newer than glibc 2.18"; exit 1; } || true
arm-linux-gnueabihf-nm -D --undefined-only freetvbox-web | grep GLIBC | sed "s/.*@//" | sort | uniq -c
ls -l freetvbox-web | awk "{print \"SIZE\", \$5}"
'
