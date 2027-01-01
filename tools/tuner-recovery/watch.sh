#!/bin/sh
# Alpine BusyBox. Run alongside the existing secondary supervisor only.
set -u
umask 077
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
fetch() { curl -q -fsS --noproxy '*' --max-time 4 --max-filesize 1048576 "$@"; }
secondary=http://127.0.0.1:19981/api
missing() {
  tree=$(fetch "$secondary/hardware/tree?uuid=root") || return 2
  [ "$tree" = '[]' ]
}
identity() {
  [ ! -e disabled ] && [ ! -e recovery.disabled ] &&
  [ "$(cat child.pid)" = "$pid" ] &&
  [ "$(readlink /proc/$pid/exe)" = /usr/local/bin/mightysat-tvh16 ] &&
  [ "$(awk '/^PPid:/{print $2}' /proc/$pid/status)" = "$parent" ] &&
  [ "$(tr '\000' '\n' < /proc/$parent/cmdline | grep -Fx "$PWD/run16.sh")" = "$PWD/run16.sh" ] &&
  [ "$(awk '{print $22}' /proc/$pid/stat)" = "$birth" ] &&
  [ "$(tr '\000' '\n' < /proc/$pid/cmdline | grep -Fx 19981)" = 19981 ]
}
bind_child() {
  pid=$(cat child.pid) && parent=$(cat supervisor.pid) || return 1
  case "$pid:$parent" in *[!0-9:]*|:*|*:) return 1;; esac
  [ "$pid" -gt 1 ] && [ "$parent" -gt 1 ] || return 1
  birth=$(awk '{print $22}' /proc/$pid/stat) || return 1
  identity || return 1
  url=$(tr '\000' '\n' < /proc/$pid/cmdline | awk 'p{print;exit} $0=="--satip_xml"{p=1}')
  echo "$url" | grep -Eq '^http://[0-9.]+:[0-9]+/desc\.xml$'
}
available() {
  desc=$(fetch "$url") || return 1
  case "$desc" in *'DVBT-4<'*) ;; *) return 1;; esac
  host=$(echo "$url" | cut -d/ -f3 | cut -d: -f1)
  printf 'OPTIONS rtsp://%s:8554/ RTSP/1.0\r\nCSeq: 1\r\n\r\n' "$host" |
    timeout 5 nc -w 3 "$host" 8554 | grep -q '^RTSP/1\.0 200 '
}
clear_api() {
  response=$(fetch "http://127.0.0.1:$1") || return 1
  printf '%s' "$response" | ./recovery-idle "$2"
}
idle() {
  clear_api 9990/status box && clear_api 9990/channels/scan scan &&
  clear_api 9990/update update &&
  clear_api '9981/api/dvr/entry/grid_upcoming?limit=1000' dvr &&
  clear_api '19981/api/dvr/entry/grid_upcoming?limit=1000' dvr &&
  clear_api '9981/api/status/subscriptions' subs &&
  clear_api '19981/api/status/subscriptions' subs
}
discover() { fetch -d 'op=all' "$secondary/hardware/satip/discover" >/dev/null; }
restart() { kill -TERM "$pid"; }
note() {
  if [ "$last" != "$1" ]; then
    last=$1
    [ "$(wc -c < recovery.log)" -lt 32768 ] || mv -f recovery.log recovery.log.old
    echo "$(date -u +%FT%TZ) $last" >> recovery.log
  fi
}
reset_count() { misses=0; tracked=; }
tick() {
  if ! bind_child; then reset_count; note unavailable; return; fi
  if missing; then :; else
    result=$?
    reset_count
    if [ "$result" = 2 ]; then note api-unavailable; else note monitoring; fi
    return
  fi
  if ! available; then reset_count; note waiting-for-server; return; fi
  if [ "$tracked" != "$pid:$birth" ]; then misses=0; tracked="$pid:$birth"; fi
  if ! idle; then misses=0; note deferred; return; fi
  misses=$((misses+1))
  if [ "$misses" -eq 1 ]; then note missing; return; fi
  if [ "$misses" -eq 2 ]; then
    if identity && missing && discover; then note rediscovery; else note discovery-failed; fi
    return
  fi
  [ "$misses" -ge 4 ] || return 0
  now=$(cut -d. -f1 /proc/uptime)
  if [ "$now" -lt "$until_time" ]; then note cooldown; return; fi
  if [ "$attempts" -ge 2 ]; then note manual-check-required; return; fi
  if available && missing && idle && identity; then
    attempts=$((attempts+1))
    until_time=$((now+1800))
    reset_count
    if restart; then note secondary-restart; else note restart-failed; fi
  else
    reset_count
    note deferred
  fi
}
reset_count
attempts=0
until_time=0
last=
main() {
  cd "$(dirname "$0")" || exit 1
  case "$1" in
    --check) bind_child && available && idle || exit 1; echo ready; return;;
    --run) ;;
    *) exit 2;;
  esac
  exec 8>recovery.lock
  flock -n 8 || exit 1
  echo $$ > recovery.pid
  note started
  while sleep 60; do tick; done
}
main "$@"
