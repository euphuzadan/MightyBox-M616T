#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
logs=build/box-programs
probe="a test tool, never installed on a box by the installer or an update"

programs() {
  cat <<'EOF'
main     freetvbox-games/build.sh
main     freetvbox-media/build.sh
main     freetvboxd/build.sh
main     web-app/build.sh
recorder recorder/build.sh
small    boot-hook/build.sh
small    library-check/build.sh
small    installer/receiver/build.sh
small    freetvbox-bt/build.sh
small    tailnet/build.sh
EOF
}

left_out() {
  cat <<EOF
voice/build.sh         it needs the unpacked sherpa-onnx folder; run it before a new voice kit
display-probe/build.sh $probe
live-probe/build.sh    $probe
tuner-probe/build.sh   $probe
EOF
}

main() {
  case "${1:-all}" in
    list) programs ;;
    check) check_list ;;
    all) check_list; build_all ;;
    *) refuse "Use: sh tools/build-box.sh [list|check]" ;;
  esac
}

check_list() {
  local script
  for script in $(find_box_builds); do
    { programs | awk '{ print $2 }'; left_out | awk '{ print $1 }'; } | grep -qxF "$script" ||
      refuse "$script is in no list of tools/build-box.sh, so nothing links its program"
  done
  for script in $(programs | awk '{ print $2 }'); do
    [ -f "$script" ] || refuse "tools/build-box.sh lists $script, but there is no such file"
  done
  left_out | while read -r script why; do
    [ ! -f "$script" ] || echo "NOT RUN: $script: $why"
  done
}

find_box_builds() {
  find . \( -name '.?*' -o -name node_modules -o -path ./build -o -path ./dist -o -path ./third-party \
    -o -path ./vendor-harvest -o -path ./reference \) -prune -o -name build.sh -print |
    xargs grep -lE 'arm-linux-gnueabihf|linux/arm/v7|GOARCH=arm' | sed 's#^\./##' | sort
}

build_all() {
  local line lines started=$(date +%s)
  unset FREETVBOXD_TEST_FLAGS
  rm -rf $logs
  mkdir -p $logs
  docker run --rm -v "$PWD":/v:ro freetvbox-re sh /v/tools/check-box-program-test.sh
  lines=$(programs | awk '!seen[$1]++ { print $1 }')
  for line in $lines; do build_line "$line" & done
  wait
  for line in $lines; do [ -f "$logs/$line.passed" ] || refuse "Not every program for the box links"; done
  echo "Every program for the box links, in $(($(date +%s) - started))s"
}

build_line() {
  local script log started failed=
  for script in $(programs | awk -v line="$1" '$1 == line { print $2 }'); do
    started=$(date +%s)
    log=$logs/$(echo "$script" | tr / -).log
    "./$script" > "$log" 2>&1 < /dev/null || {
      printf '%s\n%s\n' "$(tail -n 30 "$log")" "FAILED: $script, see $log"
      failed=yes
      continue
    }
    echo "$script: linked in $(($(date +%s) - started))s"
  done
  [ -n "$failed" ] || : > "$logs/$1.passed"
}

refuse() {
  echo "$1" >&2
  exit 1
}

main "$@"
