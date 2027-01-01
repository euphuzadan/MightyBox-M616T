#!/bin/sh
set -eu
repo=$(cd "$(dirname "$0")/.." && pwd)
uses=${FREETVBOX_CACHE:-$HOME/.cache/freetvbox}/test-images
days_kept=1
name=$1
folder=$2
shift 2
image=$name:$(sh "$repo/tools/image-key.sh" tools/box-shell "$folder/Dockerfile")

main() {
  mkdir -p "$uses"
  touch "$(use_of "$image")"
  docker build -q "$@" -t "$image" "$repo/$folder" > /dev/null
  remove_unused
  echo "$image"
}

use_of() { echo "$uses/$(echo "$1" | tr ':/' '--')"; }

remove_unused() {
  local other
  for other in $(docker images "$name" --format '{{.Repository}}:{{.Tag}}'); do
    [ -f "$(use_of "$other")" ] || { touch "$(use_of "$other")"; continue; }
    [ -n "$(find "$(use_of "$other")" -mtime +$days_kept)" ] || continue
    ! docker rmi "$other" > /dev/null 2>&1 || rm "$(use_of "$other")"
  done
}

main "$@"
