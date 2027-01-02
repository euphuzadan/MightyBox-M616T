#!/bin/sh
[ "${FREETVBOX_TEST_CONTAINER:-}" = 1 ] || { echo "This script works only in its test container. Start it with the run.sh of its folder." >&2; exit 1; }
set -eu
number=0
while [ $number -lt 128 ]; do
  [ -b /dev/loop$number ] || mknod /dev/loop$number b 7 $number
  number=$((number + 1))
done
/usr/bin/unshare --mount --propagation private "$@" &
program=$!
trap 'kill $program 2> /dev/null || :' INT TERM
code=0
wait $program || code=$?
wait
sh "$(dirname "$0")/free-drives.sh" "$(hostname)"
exit $code
