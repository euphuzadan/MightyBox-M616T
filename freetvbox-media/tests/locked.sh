#!/bin/sh
. /v/freetvbox-media/tests/helpers.sh
. /v/freetvbox-media/tests/stream-network.sh
at_home() { hits | tr ' ' '\n' | grep "^$SERVER/"; }

for kind in given counted rotated ranges half moved page-type session film open-start; do
  plays "a key: $kind" locked/$kind/index.m3u8
  plays_whole "a film with a key: $kind" locked/$kind/index.m3u8
  expect "its pictures and sound are right: $kind" 0 "$(decode_errors)"
done
piped public play --address $far/locked/live/index.m3u8
expect "a live playlist with new keys plays to its end" 1 "$([ "$(frames)" -ge 700 ] && echo 1)"
expect "its pictures and sound are right" 0 "$(decode_errors)"
for kind in wrong short long missing refused expired; do
  refuses "a key: $kind" locked/$kind/index.m3u8 stream_key
  piped public play --address $far/locked/$kind/index.m3u8
  expect "a key on the player: $kind" "refused stream_key" "$(cat $out/lines)"
done
for kind in home turns-home; do
  hits > /dev/null
  refuses "a key: $kind" locked/$kind/index.m3u8 address_refused
  expect "nothing at home is asked: $kind" "" "$(at_home)"
done
hits > /dev/null
address probe --address $far/locked/home/index.m3u8 > /dev/null
expect "the key at home is asked with no address limit" "$SERVER/locked/given/key/one" "$(at_home | head -1)"
for kind in fairplay widevine playready unknown data-key; do
  hits > /dev/null
  refuses "copy protection: $kind" locked/$kind/index.m3u8 copy_protected
  expect "no key is asked: $kind" "" "$(hits | tr ' ' '\n' | grep /key/)"
done
has "a crypto address of a person" address_refused "$(public probe --address "crypto+$far/locked/given/part/0.ts")"

echo "locked streams: $passed checks passed, $failures failed"
[ $failures -eq 0 ]
