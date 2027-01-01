#!/bin/sh
[ "${FREETVBOX_TEST_CONTAINER:-}" = 1 ] || { echo "This script works only in its test container. Start it with the run.sh of its folder." >&2; exit 1; }
PATH=/usr/sbin:/usr/bin:/sbin:/bin
for container in "$@"; do
  for name in $(dmsetup ls | awk -v container="$container" 'index($1, container) { print $1 }'); do
    dmsetup --noudevsync remove --deferred "$name"
  done
  for loop in $(losetup -a | awk -F: -v container="$container" 'index($0, container) { print $1 }'); do
    [ -b "$loop" ] || mknod "$loop" b 7 "${loop#/dev/loop}"
    losetup -d "$loop"
  done
done
