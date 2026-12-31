#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=${TEST_OUT:-build/tests}
mkdir -p "$out"
for test in bt_pad_test xbox_shortcut_test; do
  "${CC:-cc}" -std=gnu11 -Wall -Wextra -Werror -O2 -Ifreetvboxd \
    "freetvboxd/tests/$test.c" freetvboxd/bt_pad_report.c -o "$out/$test"
  "$out/$test"
done

# Supply native executables when built. Never silently skip a requested check.
if [ "$#" -ne 0 ]; then
  if [ "$#" -ne 2 ]; then
    echo "Usage: sh freetvboxd/tests/controllers.sh [daemon game-runner]" >&2
    exit 2
  fi
  "$1" --check-players
  "$2" --check-players
fi
