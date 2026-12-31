#!/bin/sh
# Run separately on a private Linux host with a verified vendor harvest.
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/tests
"${CC:-cc}" -std=gnu11 -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
  -Ifreetvboxd freetvboxd/tests/vendor_player_2622_test.c freetvboxd/sha256.c \
  -Wl,--gc-sections -o build/tests/vendor_player_2622_test
build/tests/vendor_player_2622_test
