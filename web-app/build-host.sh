#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
build=${WEB_APP_OUT:-build}
./web-app/embed-assets.sh > /dev/null
mkdir -p $build/web-app
binary=$build/web-app/freetvbox-web-host
cc -std=gnu11 -Wall -Wextra -Werror -O2 -Iweb-app -Iui ${WEB_APP_CFLAGS:-} -o $binary.$$ \
  web-app/*.c freetvboxd/cjson/cJSON.c freetvboxd/large_file.c freetvboxd/folder_reader.c freetvboxd/game_files.c freetvboxd/game_times.c \
  freetvboxd/cancel_recording.c freetvboxd/guide_event.c freetvboxd/recording_rules.c freetvboxd/watch_words.c freetvboxd/watch_words_guide.c freetvboxd/recorded_length.c freetvboxd/pin_gate.c freetvboxd/own_stream_rules.c freetvboxd/voice_intent.c freetvboxd/voice_store.c \
  web-app/scan/audio_scan_stub.c web-app/scan/picture_maker_stub.c web-app/scan/screen_picture_stub.c \
  $build/generated/web-assets.c -lm -lpthread
mv $binary.$$ $binary
echo $binary
