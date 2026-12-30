#!/bin/sh
. /v/freetvbox-media/tests/helpers.sh
. /v/freetvbox-media/tests/stream-network.sh

at_home() { echo "$seen" | tr ' ' '\n' | grep "^$SERVER/"; }
stays_out() {
  hits > /dev/null
  checks "lists/$2" > /dev/null
  seen=$(hits)
  expect "$1 is read" 1 "$(asked "^$PUBLIC/lists/$2")"
  expect "$1 asks nothing at home" "" "$(at_home)"
}
stays_out_by_address() {
  hits > /dev/null
  address probe --address "$far/lists/$2" > /dev/null
  seen=$(hits)
  expect "$1 at home is asked with no address limit" "$SERVER/lists/$3" "$(at_home | head -1)"
  stays_out "$1" "$2"
}
opens_nothing() {
  hits > /dev/null
  address probe --address "$far/lists/$2" > /dev/null
  seen=$(hits)
  expect "$1 is asked" 1 "$([ "$(asked "^$PUBLIC/lists/$3")" -ge 1 ] && echo 1)"
  expect "$1 opens no address" "" "$(at_home)"
  stays_out "$1" "$2"
}

plays_whole "a film in byte ranges" lists/parts.m3u8
plays_whole "a film in byte ranges behind a redirect" lists/moved-parts.m3u8
plays_whole "an MP4 film with its start in a byte range" lists/pieces.m3u8
expect "its pictures and sound are right" 0 "$(decode_errors)"
plays_whole "an MP4 film with a key and byte ranges" lists/locked-pieces.m3u8
expect "its pictures and sound are right with a key" 0 "$(decode_errors)"

stays_out_by_address "a start" start-home.m3u8 start
stays_out_by_address "a sound track" sound-home.m3u8 sound
stays_out_by_address "a key" key-home.m3u8 key
stays_out_by_address "a key behind a redirect" key-turns-home.m3u8 key
for kind in file ftp data; do
  refuses "a master with a $kind address" lists/master-of-$kind.m3u8 address_refused
done
refuses "a master in a master" lists/master-of-master.m3u8 unreadable
refuses "a master that names itself" lists/master-of-itself.m3u8 unreadable
opens_nothing "a playlist in a part" list-in-list.m3u8 list-inside
opens_nothing "a master in a part" master-in-list.m3u8 master-inside

echo "playlists: $passed checks passed, $failures failed"
[ $failures -eq 0 ]
