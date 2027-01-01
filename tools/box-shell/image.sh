#!/bin/sh
set -eu
tools=$(cd "$(dirname "$0")/.." && pwd)
platform=${1:-}
sh "$tools/test-image.sh" "freetvbox-box-shell${platform:+-$(echo "$platform" | tr / -)}" tools/box-shell \
  ${platform:+--platform "$platform"}
