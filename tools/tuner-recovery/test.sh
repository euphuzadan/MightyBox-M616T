#!/bin/sh
set -eu
# Run in a staging folder with the ARM helper. Never call the live actions.
test -x ./recovery-idle
echo '{"total":0,"entries":[]}' | ./recovery-idle dvr
echo '{"totalCount":0,"entries":[]}' | ./recovery-idle subs
fixture=$(mktemp)
trap 'rm -f "$fixture"' EXIT
sed '/^main() {/,$d' watch.sh > "$fixture"
. "$fixture"
bind_child() { pid=999; birth=123; }
identity() { [ "$same" = yes ]; }
missing() { if [ "$empty" = error ]; then return 2; fi; [ "$empty" = yes ]; }
available() { [ "$reachable" = yes ]; }
idle() { [ "$safe" = yes ]; }
discover() { discoveries=$((discoveries+1)); }
restart() { signals=$((signals+1)); }
note() { last="$1"; }
four() { tick; tick; tick; tick; }
signals=0 discoveries=0 same=yes empty=no reachable=yes safe=yes
four
[ "$last" = monitoring ] && [ "$discoveries" = 0 ] || exit 1
empty=error
four
[ "$last" = api-unavailable ]
empty=yes reachable=no
four
[ "$last" = waiting-for-server ]
reachable=yes safe=no
four
[ "$last" = deferred ]
[ "$discoveries" = 0 ]
safe=yes
tick; tick
[ "$discoveries" = 1 ]
empty=no
four
[ "$signals" = 0 ]
empty=yes same=no
four
[ "$signals" = 0 ]
same=yes
four
[ "$signals" = 1 ]
four
[ "$last" = cooldown ]
[ "$signals" = 1 ]
until_time=0
tick
[ "$signals" = 2 ]
until_time=0
four
[ "$last" = manual-check-required ]
[ "$signals" = 2 ]
deny() { if echo "$2" | ./recovery-idle "$1"; then exit 1; fi; }
deny dvr '{}'
deny dvr '{"total":1,"entries":[]}'
deny dvr '{"total":0,"entries":[]}junk'
deny subs '{"totalCount":1,"entries":[{}]}'
deny scan '{"stage":"running","weak_checking":0}'
deny update '{"state":"idle","install_requested":true}'
deny box '{"health":"ok","standby":0}'
now=$(date +%s)
echo "{\"total\":1,\"entries\":[{\"sched_status\":\"scheduled\",\"start\":$((now+4000)),\"start_real\":$((now+3900)),\"stop\":$((now+5000))}]}" | ./recovery-idle dvr
for mode in scheduled recording; do
  deny dvr "{\"total\":1,\"entries\":[{\"sched_status\":\"$mode\",\"start\":$((now+1900)),\"start_real\":$((now+1700)),\"stop\":$((now+3000))}]}"
done
echo 'Recovery and recording safety tests passed'
