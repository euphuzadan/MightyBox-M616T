#!/bin/sh
set -eu
repo=$(cd "$(dirname "$0")/.." && pwd)
here=$repo/tools/shell-tests.sh
box_image=${BOX_IMAGE:-}
network_image=${NETWORK_IMAGE:-}
places="alpine box-shell box-cuts box-installer box-network"
by_hand="drive"
at_once=${SHELL_TESTS_AT_ONCE:-6}
no_disk_sync=$repo/tools/box-shell/no-disk-sync.json

tests() {
  cat <<'EOF'
alpine        freetvboxd/tests/disk_retry_test.sh
alpine        freetvboxd/tests/dlna_missed_test.sh
alpine        freetvboxd/tests/dlna_name_test.sh
alpine        freetvboxd/tests/dlna_shared_test.sh
alpine        freetvboxd/tests/hostname_test.sh
alpine        freetvboxd/tests/network_guard_test.sh
alpine        freetvboxd/tests/recorder_program_test.sh
alpine        freetvboxd/tests/tvheadend_loopback_test.sh
alpine        freetvboxd/tests/update_runner_test.sh
alpine        freetvboxd/tests/update_script_restore_test.sh
alpine        freetvboxd/tests/watchdog_test.sh
alpine        freetvboxd/tests/wifi_network_test.sh
box-shell     freetvboxd/tests/disk_retry_test.sh
box-shell     freetvboxd/tests/hostname_test.sh
box-shell     freetvboxd/tests/network_guard_test.sh
box-shell     freetvboxd/tests/update_script_restore_test.sh
box-shell     freetvboxd/tests/watchdog_test.sh
box-shell     freetvboxd/tests/wifi_network_test.sh
box-cuts      freetvboxd/tests/update_runner_test.sh
box-installer installer/test/boot-splash.test.js
box-installer installer/test/clear-fetch.test.js
box-installer installer/test/computer-name.test.js
box-installer installer/test/disk-message.test.js
box-installer installer/test/drive-setup.test.js
box-installer installer/test/env-backup.test.js
box-installer installer/test/failed-drive.test.js
box-installer installer/test/follow-uninstall.test.js
box-installer installer/test/kept-settings.test.js
box-installer installer/test/left-files.test.js
box-installer installer/test/nothing-lost.test.js
box-installer installer/test/old-boot-program.test.js
box-installer installer/test/round-trip.test.js
box-installer installer/test/start-facts.test.js
box-installer installer/test/uninstall.test.js
box-installer installer/test/uninstall-cuts.test.js
box-installer installer/test/uninstall-installer.test.js
box-installer installer/test/uninstall-state.test.js
box-network   freetvboxd/tests/fixed_address_network_test.sh
drive         freetvboxd/tests/dead_disk_test.sh
EOF
}

main() {
  case "${1:-all}" in
    list) tests ;;
    places) echo "$places end" ;;
    check) check_list ;;
    one) run_one "$2" "$3" ;;
    all) check_list; for_each_place $places ;;
    *) check_list; for_each_place "$@" ;;
  esac
}

for_each_place() {
  local place
  for place in "$@"; do
    case " $places " in *" $place "*) ;; *) refuse "Unknown place $place; use one of: $places" ;; esac
  done
  for place in "$@"; do run_place "$place"; done
}

check_list() {
  local file place
  for file in $(find_shell_tests); do
    tests | awk '{ print $2 }' | grep -qxF "$file" ||
      refuse "$file is in no line of tools/shell-tests.sh, so nothing runs it"
  done
  for file in $(tests | awk '{ print $2 }'); do
    [ -f "$repo/$file" ] || refuse "tools/shell-tests.sh lists $file, but there is no such file"
  done
  for place in $(tests | awk '{ print $1 }' | sort -u); do
    case " $places $by_hand " in *" $place "*) ;; *) refuse "No test place $place" ;; esac
  done
  for file in $(tests_in drive); do
    grep -qF "/v/$file" "$repo/installer/test/containers/drive/run.sh" ||
      refuse "installer/test/containers/drive/run.sh does not run $file"
  done
}

find_shell_tests() {
  (cd "$repo" && find . \( -name '.?*' -o -name node_modules -o -path ./build -o -path ./dist \
    -o -path ./third-party -o -path ./vendor-harvest -o -path ./reference \) -prune \
    -o -name '*_test.sh' -print | sed 's#^\./##' | sort)
}

tests_in() { tests | awk -v place="$1" '$1 == place { print $2 }'; }

run_place() {
  local place=$1 started=$(date +%s)
  build_images "$place"
  if [ "$place" = box-installer ]; then
    run_installer_tests
  else
    tests_in "$place" | xargs -n 1 -P "$at_once" sh "$here" one "$place" ||
      refuse "Shell tests failed in $place"
  fi
  echo "shell tests, $place: all passed in $(($(date +%s) - started))s"
}

build_images() {
  [ "$1" != alpine ] || return 0
  box_image=$(sh "$repo/tools/box-shell/image.sh")
  export BOX_IMAGE="$box_image"
  [ "$1" = box-network ] || return 0
  network_image=$(sh "$repo/tools/test-image.sh" freetvbox-box-network tools/box-network --build-arg BOX_SHELL="$box_image")
  export NETWORK_IMAGE="$network_image"
}

run_one() {
  local place=$1 file=$2 started=$(date +%s) result=0 output
  output=$(run_in "$place" "$file" 2>&1) || result=$?
  printf '%s\n%s, %s: exit %s after %ss\n' "$output" "$place" "$(basename "$file" .sh)" \
    "$result" "$(($(date +%s) - started))"
  return $result
}

run_in() {
  case "$1" in
    alpine) docker run --rm --security-opt seccomp="$no_disk_sync" -v "$repo:/v:ro" \
      "$(alpine_image)" sh "/v/$2" ;;
    box-shell) docker run --rm --security-opt seccomp="$no_disk_sync" --tmpfs /tmp:exec \
      -v "$repo:/v:ro" $box_image sh "/v/$2" ;;
    box-cuts) docker run --rm --tmpfs /tmp:exec -v "$repo:/v:ro" $box_image sh "/v/$2" ;;
    box-network) docker run --rm --network none --cap-add NET_ADMIN --cap-add SYS_ADMIN \
      --security-opt apparmor=unconfined -v "$repo:/v:ro" $network_image sh "/v/$2" ;;
  esac
}

alpine_image() {
  case "$(docker info -f '{{.Architecture}}')" in
    aarch64 | arm64) echo arm64v8/alpine:3 ;;
    *) echo amd64/alpine:3 ;;
  esac
}

run_installer_tests() {
  docker run --rm --user node --tmpfs /var/tmp:exec,mode=1777 -e TMPDIR=/var/tmp \
    -e CUT_EVERY="${CUT_EVERY:-7}" -v "$repo:/v:ro" $box_image node --test --test-reporter=dot \
    $(tests_in box-installer | sed 's#^#/v/#')
}

refuse() {
  echo "$1" >&2
  exit 1
}

main "$@"
