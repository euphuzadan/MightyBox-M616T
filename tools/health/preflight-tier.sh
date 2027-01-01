#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

full_stamp=build/health/preflight-passed
quick_stamp=build/health/preflight-quick-passed
box_scripts='boot-hook/|alpine/|recorder/|tools/box-shell/|freetvboxd/(start-freetvboxd|watchdog|wifi-up|log-cap)\.sh$'
box_programs='freetvboxd/(update|uninstall|channel_|hidden_channels|signal_|tvh|boot_|durable_|kit|release_abilities)'
needs_full="^(install\.(sh|ps1)$|installer/|installer-app/|tvh-test/|$box_scripts|$box_programs)"

main() {
  local version=$1 key
  git diff --quiet HEAD || refuse "The tree has uncommitted changes."
  key=$(sh tools/health/content-key.sh)
  if stamp_matches $full_stamp "$key"; then
    report full $full_stamp
  elif [ "$version" = --full ]; then
    refuse "No full preflight pass matches this tree."
  elif is_patch_release "$version" && stamp_matches $quick_stamp "$key"; then
    refuse_files_for_full "$version"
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

refuse_files_for_full() {
  local before files
  before=$(git tag --merged HEAD --sort=-version:refname --list 'v[0-9]*' | grep -vxF "v$1" | head -n 1)
  [ -n "$before" ] || refuse "Only the quick preflight passed, and no earlier release tag shows what changed."
  files=$(git diff --no-renames -I'^  "version": ' --numstat "$before" HEAD | awk -F '\t' '$1 != 0 || $2 != 0 { print $3 }' |
    grep -E "$needs_full" || :)
  [ -z "$files" ] || refuse "Only the quick preflight passed, and since $before these files of the installer, the updater, the channel scan or the uninstall changed:
$files"
}

is_patch_release() {
  [ "${1##*.}" != 0 ]
}

report() {
  local missing=$(cut -s -d ' ' -f 3- "$2")
  echo "Preflight: the $1 tier passed for this tree (tested at commit $(cut -d ' ' -f 2 "$2"))"
  [ -z "$missing" ] || echo "NOT RUN for this tree, because the copy has no tvh-test: $missing"
}

refuse() {
  echo "$1" >&2
  echo "Commit, then run sh tools/health/preflight.sh (or --quick for a patch release)." >&2
  echo "In an emergency, set FREETVBOX_SKIP_PREFLIGHT=1" >&2
  exit 1
}

main "$@"
