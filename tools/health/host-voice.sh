#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

out=build/health/voice

main() {
  local scale mode failed=0
  rm -rf $out
  mkdir -p $out
  trap 'rm -f $out/preview' EXIT
  FREETVBOX_HOST_BUILD_ONLY=1 HOST_OUT=$out ./ui/host/build-host.sh
  for scale in 1 1.5; do
    for mode in VOICE_ACTS VOICE_ROWS; do run "$scale" "$mode" || failed=1; done
  done
  [ $failed = 0 ] || { echo "VOICE CHECKS FAILED"; exit 1; }
  echo "VOICE CHECKS PASSED"
}

run() {
  local scale=$1 mode=$2 log=$out/$2-$1.log
  mkdir -p "$out/$mode-$scale"
  env FREETVBOX_HOST_DISCARD_CAPTURES=1 FREETVBOX_HOST_SCALE="$scale" "FREETVBOX_$mode=1" \
    $out/preview "$out/$mode-$scale" > "$log" 2>&1 && return 0
  grep "^FAIL" "$log" || tail -n 20 "$log"
  echo "$mode at scale $scale: the preview failed; see $log"
  return 1
}

main "$@"
