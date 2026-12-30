#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

full_stamp=build/health/preflight-passed
quick_stamp=build/health/preflight-quick-passed

main() {
  local version=$1 key
  git diff --quiet HEAD || refuse "The tree has uncommitted changes."
  key=$(sh tools/health/content-key.sh)
  if stamp_matches $full_stamp "$key"; then
    report full $full_stamp
  elif [ "$version" = --full ]; then
    refuse "No full preflight pass matches this tree."
  elif is_patch_release "$version" && stamp_matches $quick_stamp "$key"; then
    report quick $quick_stamp
  elif stamp_matches $quick_stamp "$key"; then
    refuse "Only the quick preflight passed, and $version is not a patch release (x.y.Z with Z above 0)."
  else
    refuse "No preflight pass matches this tree."
  fi
}

stamp_matches() {
  [ "$(cut -d ' ' -f 1 "$1" 2>/dev/null)" = "$2" ]
}

is_patch_release() {
  [ "${1##*.}" != 0 ]
}

report() {
  echo "Preflight: the $1 tier passed for this tree (tested at commit $(cut -d ' ' -f 2 "$2"))"
}

refuse() {
  echo "$1" >&2
  echo "Commit, then run sh tools/health/preflight.sh (or --quick for a patch release)." >&2
  echo "In an emergency, set FREETVBOX_SKIP_PREFLIGHT=1" >&2
  exit 1
}

main "$@"
