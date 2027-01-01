#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
docker run --rm -v "$PWD":/v freetvbox-re sh -c '
set -eu
v=/v/vendor-harvest
h=$v/home/hybroad/lib
l=$v/lib
S=/usr/arm-linux-gnueabihf/lib
B=$(arm-linux-gnueabihf-gcc -print-file-name=crtbegin.o)
E=$(arm-linux-gnueabihf-gcc -print-file-name=crtend.o)
arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
  -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie \
  -marm -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -I/v/ui -I/v/freetvboxd \
  -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 -Wl,--build-id=none -Wl,--no-as-needed \
  -Wl,--hash-style=both -Wl,-rpath-link,$h:$l \
  -o /v/freetvbox-bt/freetvbox-bt $S/crt1.o $S/crti.o $B /v/freetvbox-bt/main.c \
  /v/freetvboxd/bt_service.c /v/freetvboxd/bt_audio.c /v/freetvboxd/bt_bond.c \
  /v/freetvboxd/bt_keymap.c /v/freetvboxd/remote.c /v/freetvboxd/monotonic.c \
  /v/freetvboxd/bt_connect_scan.c /v/freetvboxd/sha256.c /v/freetvboxd/bt_gatt_cache.c /v/freetvboxd/voice_clip.c \
  /v/freetvboxd/bt_device_kind.c /v/freetvboxd/bt_pad_report.c /v/freetvboxd/bt_pad.c \
  /v/freetvboxd/bt_second.c /v/freetvboxd/bt_hid_device.c /v/freetvboxd/bt_driver.c /v/freetvboxd/bt_command.c \
  /v/freetvboxd/voice_sbc.c /v/freetvboxd/voice_link.c /v/freetvboxd/voice_press.c /v/freetvboxd/disk_flush.c \
  /v/freetvboxd/bsa_sizes.c /v/freetvboxd/struct_size.c \
  -L$h -l:libbsa.so $l/libdl.so.2 $l/libpthread.so.0 $l/libc.so.6 -lgcc $E $S/crtn.o
arm-linux-gnueabihf-nm -D --undefined-only /v/freetvbox-bt/freetvbox-bt | grep -E "@GLIBC_2\.(19|2[0-9]|3[0-9])|__isoc23|64@" \
  && { echo "ERROR: symbol newer than glibc 2.18"; exit 1; } || true
sh /v/tools/check-box-program.sh /v/freetvbox-bt/freetvbox-bt
'
