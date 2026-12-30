#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/tests
cc -std=gnu11 -Wall -Wextra -Werror -O2 -Iui -o build/tests/golf_players \
  freetvboxd/tests/golf_players.c freetvboxd/tests/golf_route.c ui/ui_golf_rules.c \
  ui/ui_game_difficulty.c -lm -lpthread
build/tests/golf_players "$@"
