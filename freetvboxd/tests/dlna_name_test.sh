#!/bin/sh
set -u
repo=$(cd "$(dirname "$0")/../.." && pwd)
data=/host/tmp/sda1/freetvbox
log=/tmp/minidlnad-starts.log
failures=0

main() {
  install_fakes
  start_supervisor
  test_default_name
  test_rename_when_idle
  test_rename_waits_for_streaming
  test_name_with_apostrophe
  [ $failures = 0 ] || { echo "dlna_name_test: $failures failures"; exit 1; }
  echo "dlna_name_test: all passed"
}

install_fakes() {
  mkdir -p $data /usr/sbin /var/lib/minidlna /run
  rm -f $data/dlna-name $data/dlna-disabled $log
  sed -n '/^  cat > \$root\/etc\/minidlna.base.conf/,/^DLNA$/p' "$repo/alpine/start-alpine.sh" |
    sed '1d;$d' > /etc/minidlna.base.conf
  sed -n '/^  cat > \$root\/usr\/sbin\/dlna-supervise/,/^SUPERVISOR/p' $repo/alpine/start-alpine.sh |
    sed '1d;$d' > /usr/sbin/dlna-supervise
  cat > /usr/sbin/minidlnad <<'FAKE'
#!/bin/sh
grep '^friendly_name=' /etc/minidlna.conf >> /tmp/minidlnad-starts.log
exec sleep 1000
FAKE
  chmod 755 /usr/sbin/dlna-supervise /usr/sbin/minidlnad
}

start_supervisor() {
  /usr/sbin/dlna-supervise > /dev/null 2>&1 &
  wait_for_starts 1
}

test_default_name() {
  expect "$(tail -n 1 $log)" "friendly_name=MightyBox" "default name"
  expect "$(grep '^model_name=' /etc/minidlna.conf)" "model_name=MightyBox M616T" "model name"
  expect "$(grep '^port=' /etc/minidlna.conf)" "port=8200" "existing media endpoint"
  expect "$(grep -Ec '^(uuid|serial|model_number)=' /etc/minidlna.conf)" "0" "keep server identifiers and version"
}

test_rename_when_idle() {
  echo "Family telly" > $data/dlna-name
  wait_for_starts 2
  expect "$(tail -n 1 $log)" "friendly_name=Family telly" "idle: the new name starts at once"
}

test_rename_waits_for_streaming() {
  sleep 8 | nc -l -p 8200 > /dev/null 2>&1 &
  server=$!
  sleep 1
  sleep 6 | nc 127.0.0.1 8200 > /dev/null 2>&1 &
  client=$!
  sleep 1
  echo "Lounge" > $data/dlna-name
  sleep 3
  expect "$(wc -l < $log | tr -d ' ')" "2" "streaming: no restart while a connection is open"
  kill $client $server 2> /dev/null
  wait_for_starts 3
  expect "$(tail -n 1 $log)" "friendly_name=Lounge" "streaming over: the new name starts"
}

test_name_with_apostrophe() {
  echo "James's box" > $data/dlna-name
  wait_for_starts 4
  expect "$(tail -n 1 $log)" "friendly_name=James's box" "an apostrophe is kept"
}

wait_for_starts() {
  for _ in $(seq 1 20); do
    [ -f $log ] && [ "$(wc -l < $log | tr -d ' ')" -ge "$1" ] && return 0
    sleep 1
  done
  echo "FAIL waited for start $1"
  failures=$((failures + 1))
}

expect() {
  [ "$1" = "$2" ] && return 0
  echo "FAIL $3: got '$1', wanted '$2'"
  failures=$((failures + 1))
}

main
