#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
docker run --rm -v "$PWD":/v freetvbox-re sh -c '
set -eu
l=/v/vendor-harvest/lib
out=/v/boot-hook/hook.so.new
arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -fPIC -shared -nostdlib \
  -fno-stack-protector -U_FORTIFY_SOURCE -marm -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard \
  -Wl,-z,defs -Wl,--build-id=none -Wl,--hash-style=both -Wl,-soname,hook.so \
  -o $out /v/boot-hook/hook.c $l/libc.so.6 -lgcc
arm-linux-gnueabihf-readelf -d $out | grep -E "NEEDED|INIT"
arm-linux-gnueabihf-nm -D --undefined-only $out
sh /v/tools/check-box-program.sh $out
mv $out /v/boot-hook/hook.so
'
