#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
for path in "$@"; do find "$path" -type f; done | sort | xargs cat | shasum -a 256 | cut -c 1-12
