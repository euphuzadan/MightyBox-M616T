#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
docker run --rm -v "$PWD":/v freetvbox-re sh -c '
set -eu
program=/v/installer/receiver/receive-files
out=$program.new
arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -ffreestanding -static -nostdlib \
  -fno-stack-protector -fno-pie -no-pie -U_FORTIFY_SOURCE -marm -march=armv7-a -mfpu=vfpv3-d16 \
  -mfloat-abi=hard -fno-tree-loop-distribute-patterns -Wl,--build-id=none -Wl,-z,noexecstack \
  -o $out /v/installer/receiver/receive-files.c -lgcc
sh /v/tools/check-box-program.sh $out
arm-linux-gnueabihf-strip $out
arm-linux-gnueabihf-readelf -l $out | grep -E "LOAD|STACK"
[ "$(wc -c < $out)" -lt 16384 ] || { echo "receive-files is too big for the copy over telnet" >&2; exit 1; }
mv $out $program
'
