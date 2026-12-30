quick="--public-wait-ms 1000 --playing-wait-ms 3000"
took() {
  local began=$(date +%s)
  "$@"
  code=$?
  seconds=$(($(date +%s) - began))
}
frames_heard() { sound | wc -l | tr -d ' '; }
piped public play --address "$far/blocks?pause=0"
expect "blocks with no pause" 4 $?
whole=$(frames_heard)
piped public play --address "$far/blocks?pause=2" $quick
expect "a pause that is longer than the wait at the start keeps the station" "$whole" "$(frames_heard)"
expect "a station with pauses starts one time" 1 "$(grep -c '^start' $out/lines)"
took piped public play --address "$far/blocks?pause=30&count=1&first=150000" $quick
expect "a station that dies ends" 4 $code
expect "it ends after the wait of a station that plays ($seconds s)" 1 "$([ $seconds -ge 3 ] && [ $seconds -le 9 ] && echo 1)"
took piped public play --address "$far/blocks?pause=30&first=0" $quick
expect "a station with no sound at the start ends" 3 $code
expect "it says why" "refused timeout" "$(cat $out/lines)"
expect "it ends after the wait at the start ($seconds s)" 1 "$([ $seconds -le 7 ] && echo 1)"
took piped public play --address $far/silent $quick
expect "a server with no answer says why" "refused timeout" "$(cat $out/lines)"
expect "it ends soon ($seconds s)" 1 "$([ $seconds -le 7 ] && echo 1)"
took piped public play --address "$far/hung.m3u8" --public-wait-ms 1000 --playing-wait-ms 20000
has "a part that hangs is left out, and a repeated part plays" "end 119" "$(cat $out/lines)"
expect "a part that hangs does not get the long wait ($seconds s)" 1 "$([ $seconds -le 15 ] && echo 1)"
piped public play --address "$far/blocks?pause=12&count=1"
expect "a pause of 12 s with the usual limits" 1 "$([ $(frames_heard) -gt $((whole * 5 / 6)) ] && echo 1)"
rm -f $out/b
mkfifo $out/b
cat $out/b > $out/lines &
$media play --root $root --network-root $network --public-only 1 --address "$far/blocks?pause=30&first=150000" \
  > /dev/null 2>&1 3> $out/b &
station=$!
number=0
until grep -q start $out/lines || [ $number -ge 20 ]; do number=$((number + 1)); sleep 1; done
sleep 1
expect "a station has two processes" 2 "$(pgrep -f 'media-program play' | wc -l | tr -d ' ')"
kill -9 $station
wait $station 2> /dev/null
sleep 1
expect "Stop in a pause leaves no process" 0 "$(pgrep -f 'media-program play' | wc -l | tr -d ' ')"
