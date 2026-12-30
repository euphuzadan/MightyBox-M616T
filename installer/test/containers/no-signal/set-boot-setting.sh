#!/bin/sh
[ "${FREETVBOX_TEST_CONTAINER:-}" = 1 ] || { echo "This script works only in its test container. Start it with the run.sh of its folder." >&2; exit 1; }
for copy in /dev/mmcblk0p1 /dev/mmcblk0p2; do
  { grep -v "^$2=" $copy; echo "$2=$3"; } > $copy.new
  cat $copy.new > $copy
done
echo "congratulation, ok"
