#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
image=freetvbox-recorder-test

main() {
  ./recorder/build.sh > /dev/null
  docker build -q --platform linux/arm/v7 -t $image -f recorder/tests/Dockerfile recorder/tests > /dev/null
  mkdir -p build/recorder-test
  load_held_event /usr/bin/tvheadend > build/recorder-test/alpine.txt 2>&1 &
  load_held_event /v/recorder/freetvbox-recorder > build/recorder-test/own.txt 2>&1 &
  save_settings /usr/bin/tvheadend > build/recorder-test/alpine-save.txt 2>&1 &
  save_settings /v/recorder/freetvbox-recorder > build/recorder-test/own-save.txt 2>&1 &
  reopen_stream /usr/bin/tvheadend > build/recorder-test/alpine-reopen.txt 2>&1 &
  reopen_stream /v/recorder/freetvbox-recorder > build/recorder-test/own-reopen.txt 2>&1 &
  overrun /usr/bin/tvheadend > build/recorder-test/alpine-overrun.txt 2>&1 &
  overrun /v/recorder/freetvbox-recorder > build/recorder-test/own-overrun.txt 2>&1 &
  guide_ids > build/recorder-test/own-guide-ids.txt 2>&1 &
  guide_ids skip-check > build/recorder-test/own-guide-ids-skip.txt 2>&1 &
  wait || true
  undetected_guide /usr/bin/tvheadend > build/recorder-test/alpine-undetected.txt 2>&1 &
  undetected_guide /v/recorder/freetvbox-recorder > build/recorder-test/own-undetected.txt 2>&1 &
  wait || true
  quick_stop /usr/bin/tvheadend > build/recorder-test/alpine-quick-stop.txt 2>&1 &
  quick_stop /v/recorder/freetvbox-recorder > build/recorder-test/own-quick-stop.txt 2>&1 &
  wait || true
  tail -n 20 build/recorder-test/alpine.txt build/recorder-test/own.txt \
    build/recorder-test/alpine-save.txt build/recorder-test/own-save.txt \
    build/recorder-test/alpine-reopen.txt build/recorder-test/own-reopen.txt \
    build/recorder-test/alpine-overrun.txt build/recorder-test/own-overrun.txt \
    build/recorder-test/alpine-undetected.txt build/recorder-test/own-undetected.txt \
    build/recorder-test/alpine-quick-stop.txt build/recorder-test/own-quick-stop.txt
  grep -qE '^(CRASHED|READ FREED MEMORY)' build/recorder-test/alpine.txt || {
    echo "recorder test: Alpine's program has no fault here, so the test proves nothing"
    exit 1
  }
  grep -q '^ALIVE True, next event None' build/recorder-test/own.txt || { echo "recorder test: failed"; exit 1; }
  grep -q '^UNSAFE SAVES .* True$' build/recorder-test/alpine-save.txt || {
    echo "recorder test: Alpine's program saves safely here, so the test proves nothing"
    exit 1
  }
  grep -q '^SAVED True$' build/recorder-test/own-save.txt || { echo "recorder test: nothing was saved"; exit 1; }
  grep -q '^UNSAFE SAVES 0, ' build/recorder-test/own-save.txt || {
    echo "recorder test: a power cut could empty a settings file"
    exit 1
  }
  grep -q '^JOINED NO DATA' build/recorder-test/alpine-reopen.txt || {
    echo "recorder test: Alpine's program did not join a dead stream here, so the test proves nothing"
    exit 1
  }
  grep -q '^JOINED DATA AFTER' build/recorder-test/own-reopen.txt || {
    echo "recorder test: a recording that joins a dead stream gets no data"
    exit 1
  }
  grep -q '^DROPPED DATA AFTER' build/recorder-test/own-reopen.txt || {
    echo "recorder test: a stream that drops does not come back"
    exit 1
  }
  grep -qE '^REFUSED DATA AFTER .* log lines 1$' build/recorder-test/own-reopen.txt || {
    echo "recorder test: a stream that was refused for a while does not come back, or fills the log"
    exit 1
  }
  grep -q '^OVERRUN LOST' build/recorder-test/alpine-overrun.txt || {
    echo "recorder test: Alpine's program keeps the programme on air, so the test proves nothing"
    exit 1
  }
  grep -q '^OVERRUN KEPT .* same news True$' build/recorder-test/own-overrun.txt || {
    echo "recorder test: a programme that runs into the next one leaves the guide"
    exit 1
  }
  grep -q '^SERIES RIGHT' build/recorder-test/own-overrun.txt || {
    echo "recorder test: a new series also records the episode that has just ended"
    exit 1
  }
  grep -q '^REPLACED True$' build/recorder-test/own-overrun.txt || {
    echo "recorder test: an old programme stays in the guide"
    exit 1
  }
  grep -q '^FIRST 0x301: Right, 0x303: Own$' build/recorder-test/own-guide-ids.txt || {
    echo "recorder test: guide data with the ids of another stream is not left out"
    exit 1
  }
  grep -q '^CHANGED LATER 0x301: Right, 0x302: Other ids, 0x303: Foreign+Own$' build/recorder-test/own-guide-ids.txt || {
    echo "recorder test: eit_tsid_nocheck acts in another way on a frequency that was read before"
    exit 1
  }
  grep -q '^FIRST 0x301: Right, 0x302: Other ids, 0x303: Foreign+Own$' build/recorder-test/own-guide-ids-skip.txt || {
    echo "recorder test: eit_tsid_nocheck acts in another way at the first read"
    exit 1
  }
  check_undetected_guide
  check_quick_stop
  echo "recorder test: passed"
}

check_undetected_guide() {
  local all="\['dropped', 'good', 'radio', 'silent'\]" moment
  grep -q "^AFTER A NEW VERSION \['good'\]$" build/recorder-test/alpine-undetected.txt || {
    echo "recorder test: Alpine's program reads a frequency again after a round without a guide, so the test proves nothing"
    exit 1
  }
  for moment in "A NEW VERSION" "A SCAN" "BUSY TUNERS" "A CUT" "A RESTART"; do
    grep -q "^AFTER $moment $all$" build/recorder-test/own-undetected.txt || {
      echo "recorder test: a frequency has no guide after $(echo "$moment" | tr '[:upper:]' '[:lower:]')"
      exit 1
    }
  done
  grep -q '^COPY READ False$' build/recorder-test/own-undetected.txt || {
    echo "recorder test: a frequency without channels is read for the guide"
    exit 1
  }
  [ "$(grep -cE '^(BARE|WEAK) read for 1[34][0-9] seconds, no data$' build/recorder-test/own-undetected.txt)" = 2 ] || {
    echo "recorder test: a frequency that sends no guide holds a tuner for too long"
    exit 1
  }
}

load_held_event() {
  docker run --rm --platform linux/arm/v7 -v "$PWD":/v $image \
    python3 /v/recorder/tests/stale_event.py "$1"
}

save_settings() {
  docker run --rm --platform linux/arm/v7 -v "$PWD":/v $image \
    python3 /v/recorder/tests/safe_save.py "$1"
}

reopen_stream() {
  docker run --rm --platform linux/arm/v7 -v "$PWD":/v $image \
    python3 /v/recorder/tests/reopened_stream.py "$1"
}

overrun() {
  docker run --rm --platform linux/arm/v7 -v "$PWD":/v $image \
    python3 /v/recorder/tests/overrun.py "$1"
}

check_quick_stop() {
  local line
  grep -q '^NEXT START guide reader False$' build/recorder-test/alpine-quick-stop.txt || {
    echo "recorder test: Alpine's program keeps the guide readers at a quick stop, so the test proves nothing"
    exit 1
  }
  for line in "SAVED AT THE STOP limit 700, guide reader True" "NEXT START guide reader True" \
    "EMPTY LIST guide reader True" "TURNED OFF guide reader False"; do
    grep -q "^$line$" build/recorder-test/own-quick-stop.txt || {
      echo "recorder test: a guide setting saved just before a stop is wrong: no \"$line\""
      exit 1
    }
  done
}

quick_stop() {
  docker run --rm --platform linux/arm/v7 -v "$PWD":/v $image \
    python3 /v/recorder/tests/quick_stop.py "$1"
}

undetected_guide() {
  docker run --rm --platform linux/arm/v7 -v "$PWD":/v $image \
    python3 /v/recorder/tests/undetected_guide.py /usr/bin/tvheadend "$1"
}

guide_ids() {
  docker run --rm --platform linux/arm/v7 -v "$PWD":/v $image \
    python3 /v/recorder/tests/guide_ids.py /v/recorder/freetvbox-recorder "$@"
}

main
