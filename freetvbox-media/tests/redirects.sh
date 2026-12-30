#!/bin/sh
. /v/freetvbox-media/tests/helpers.sh
. /v/freetvbox-media/tests/stream-network.sh
cp /v/build/media/secure/authority.pem $network/etc/ca.pem

play_refuses() {
  piped public play --address "$far/$2"
  expect "$1 on the player" "refused $3" "$(cat $out/lines)"
}
shown() { local count=$(frames 2> /dev/null); echo ${count:-0}; }
later_parts() { echo "$seen" | tr ' ' '\n' | grep /steady | tail -n +8; }
largest_gap() {
  ffprobe -v error -select_streams v -show_entries packet=pts_time -of csv=p=0 $out/play.ts | tr -d ',' |
    grep . | sort -n | awk 'NR > 1 && $1 - last > gap { gap = $1 - last } { last = $1 } END { printf "%.2f", gap }'
}

hits > /dev/null
plays "a redirected playlist with relative parts" watch/whole.m3u8
plays "a redirected master with relative qualities" watch/master.m3u8
hits > /dev/null
checks watch/master.m3u8 > /dev/null
seen=$(hits)
expect "relative qualities are asked at the final address" 1 "$([ "$(asked "/edge/.*/quality/2/list.m3u8")" -ge 1 ] && echo 1)"
expect "and never beside the first address" 0 "$(asked "/watch/quality")"
hits > /dev/null
checks watch/whole.m3u8 > /dev/null
seen=$(hits)
expect "relative parts are asked at the final address" 1 "$([ "$(asked "/edge/.*/steady")" -ge 1 ] && echo 1)"
expect "and no part beside the first address" 0 "$(asked "/watch/steady")"
plays "a first address with no ending" watch/whole
plays "a first address of a master with no ending" watch/master
plays "four redirects" hop/3/whole.m3u8
plays "a redirect to https" watch/whole@secure.m3u8
plays "a redirect to HTTP in capitals" watch/whole@capitals.m3u8
plays "a redirect to HTTPS in capitals" watch/whole@secure-capitals.m3u8
plays "parts with HTTP in capitals" direct/capital-parts/index.m3u8
has "an https redirect to a bad certificate" '"plays":false,"refusal":"certificate"' \
  "$(public probe --address https://public.test:8443/watch/whole@other-name.m3u8)"
plays "a final address with no ending" watch/plain
plays "a final address with a type and no ending" watch/typed
plays_whole "a redirected playlist" watch/whole.m3u8
plays_whole "a redirected master" watch/master.m3u8
refuses "a redirect loop" loop-a too_many_redirects
hits > /dev/null
piped public play --address $far/watch/live-list.m3u8
seen=$(hits)
expect "a live playlist keeps each picture when its token expires" 0.04 "$(largest_gap)"
expect "a live playlist plays to its end" 1 "$([ "$(shown)" -ge 700 ] && echo 1)"
expect "it asked the first address again" 1 "$([ "$(asked /watch/)" -ge 3 ] && echo 1)"
hits > /dev/null
piped public play --address "HTTP://${far#http://}/watch/live-capitals.m3u8"
seen=$(hits)
expect "a live address in capitals plays to its end" 1 "$([ "$(shown)" -ge 700 ] && echo 1)"
expect "its first address was asked again" 1 "$([ "$(asked /watch/)" -ge 3 ] && echo 1)"
piped public play --address $far/watch/live-master.m3u8
seen=$(hits)
expect "a live master keeps each picture when its token expires" 0.04 "$(largest_gap)"
expect "a live master plays to its end" 1 "$([ "$(shown)" -ge 700 ] && echo 1)"
expect "it asked the first address of the master again" 1 "$([ "$(asked /watch/)" -ge 3 ] && echo 1)"
for turned in qualities sounds; do
  hits > /dev/null
  piped public play --address $far/watch/live-turned-$turned.m3u8
  seen=$(hits)
  expect "$turned in another order keep each picture" 0.04 "$(largest_gap)"
  expect "the first address with $turned was asked again" 1 "$([ "$(asked /watch/)" -ge 3 ] && echo 1)"
  expect "$turned in another order are not mixed" 1 "$(later_parts | cut -d/ -f5,6 | sort -u | grep -c .)"
done
plays_whole "a film with a token for 7 requests" watch/film.m3u8
hits > /dev/null
piped public play --address $far/watch/live-turns-home.m3u8
seen=$(hits)
expect "a new redirect to a home address was followed by the server list" 1 "$([ "$(asked /watch/)" -ge 2 ] && echo 1)"
expect "and nothing at home was asked" 0 "$(asked "^$SERVER/")"

for count in 5 6 7 8 12; do
  plays "a master with $count qualities" direct/many-$count/index.m3u8
done
qualities_asked() {
  hits > /dev/null
  checks "direct/$1/index.m3u8" > /dev/null
  hits | tr ' ' '\n' | sed -n 's|.*/quality/\([0-9]*\)/list.m3u8|\1|p' | sort -n | tr '\n' ' '
}
expect "only the best of 6 qualities is read" "6 " "$(qualities_asked many-6)"
expect "only the best of 12 qualities is read" "12 " "$(qualities_asked many-12)"
expect "qualities wider than 1920 are passed over" "30 " "$(qualities_asked too-large)"
expect "a codec that can't play is passed over" "7 " "$(qualities_asked new-codec)"
plays "a redirected master with 12 qualities" watch/many-12.m3u8
plays_whole "a master with 12 qualities" direct/many-12/index.m3u8
plays "a master with 9 sound tracks" direct/sounds-9/index.m3u8
has "its first sound track is there" '"audio":[{"index":0' "$(checks direct/sounds-9/index.m3u8)"
plays "a master with no best quality" direct/top-missing/index.m3u8

hits > /dev/null
refuses "a playlist with the name of a film" file/evil.mp4 address_refused
expect "and nothing at home was asked for it" "$PUBLIC/file/evil.mp4" "$(hits)"

for kind in drm fairplay; do
  refuses "a stream with $kind parts" direct/$kind/index.m3u8 copy_protected
done
play_refuses "a stream with protected parts" direct/drm/index.m3u8 copy_protected
for status in 401 403 429 451; do refuses "status $status" status/$status refused_by_site; done
refuses "status 410" status/410 address_expired
play_refuses "status 410" status/410 address_expired
for place in "status/403?expires=1700000000" "status/404?a=1&EXP=1700000000" "status/403/~exp=1700000000~x"; do
  refuses "a time that has passed in $place" "$place" address_expired
done
refuses "a time to come" "status/403?expires=4100000000" refused_by_site
plays "a time that has passed at a site that answers" "direct/whole/index.m3u8?expires=1700000000"
play_refuses "a video codec that the box refuses" file/vp9.webm video_codec
play_refuses "a picture that is too large" file/large.mp4 video_size
play_refuses "a sound that the box refuses" file/adpcm.wav audio_codec
play_refuses "a web page" page web_page
play_refuses "a site that is silent" silent timeout
refuses "status 404" status/404 not_found
refuses "status 500" status/500 site_error
play_refuses "status 403" status/403 refused_by_site
play_refuses "status 404" status/404 not_found
refuses "a DASH address" film.mpd kind_not_supported
refuses "a DASH type" dash kind_not_supported
refuses "a long redirect" watch/long address_too_long
piped public play --address https://public.test:8443/watch/whole@other-name.m3u8
expect "a bad certificate on the player" "refused certificate" "$(cat $out/lines)"
refuses "a long part" watch/long-part address_too_long
refuses "a silent site" silent timeout
has "a certificate for another name" '"refusal":"certificate"' "$(public probe --address https://cdn.test:8443/film.mpd)"
has "a site that nobody serves" '"refusal":"no_response"' "$(public probe --address http://$PUBLIC:9/)"
has "a name that does not exist" '"refusal":"no_response"' "$(public probe --address http://nobody.test/)"

packets_of() { ffprobe -v error -select_streams $1 -show_entries packet=pts_time -of csv=p=0 $out/play.ts | tr -d ',' | grep .; }
gap_of() { packets_of $1 | sort -n | awk 'NR > 1 && $1 - last > gap { gap = $1 - last } { last = $1 } END { printf "%.2f", gap }'; }
under() { awk -v value="$1" -v limit="$2" 'BEGIN { print value < limit }'; }
for kind in live short later earlier untagged split split-later split-earlier; do
  hits > /dev/null
  piped public play --address $far/ads/watch/$kind.m3u8
  seen=$(hits)
  pictures=$(shown)
  sessions=$(asked "/ads/start/")
  shows=$(echo "$seen" | tr ' ' '\n' | grep -v sound- | grep -c steady)
  ads=$(echo "$seen" | tr ' ' '\n' | grep -v sound- | grep -c "^$PUBLIC/clip/.*index[01].ts")
  ends=$(for track in v a; do packets_of $track | sort -n | tail -1; done | tr '\n' ' ')
  echo "ads, $kind: $shows show parts, $ads ad parts, $pictures pictures, gaps $(gap_of v) $(gap_of a), ends $ends, $sessions sessions"
  expect "both ads are asked, $kind" 2 "$ads"
  expect "each part shows its pictures, $kind" $((shows * 50 + ads * 75)) "$pictures"
  expect "no gap in the picture, $kind" 1 "$(under $(gap_of v) 0.09)"
  expect "no gap in the sound, $kind" 1 "$(under $(gap_of a) 0.09)"
  expect "picture and sound end together, $kind" 1 "$(echo "$ends" | awk '{ print ($1 - $2 < 0.3 && $2 - $1 < 0.3) }')"
  expect "a session is kept while it lasts, $kind" 1 "$([ $kind = short -a "$sessions" -ge 2 -o "$sessions" = 1 ] && echo 1)"
done

away=http://$PUBLIC:8108
hits > /dev/null
began=$(date +%s)
has "a far master with 9 sound tracks" '"plays":true' "$(public probe --address $away/direct/sounds-9/index.m3u8)"
took=$(($(date +%s) - began))
seen=$(hits)
echo "far check: $took s, $(asked far-connection) connections, $(asked "far/") requests"
expect "it is checked in time" 1 "$([ $took -le 12 ] && echo 1)"
expect "one sound track is opened" 1 "$(asked "far/direct/sounds-9/sound/.*list")"
expect "and it is the default one" 1 "$(asked "far/direct/sounds-9/sound/9/list")"
expect "one quality is opened" 1 "$(asked "far/direct/sounds-9/quality/.*list")"
expect "connections are used again" 1 "$([ "$(asked far-connection)" -le 3 ] && echo 1)"
piped public play --address $away/direct/whole/index.m3u8
expect "a far film ends well" 0 $?
expect "a far film shows each picture" $all_frames "$(frames)"
piped public play --address $away/dropped.m3u8
expect "a site that drops each connection plays" 300 "$(frames)"
hits > /dev/null
piped public play --address $away/to-home.m3u8
expect "a used connection that turns to a home address asks nothing there" "" "$(hits | tr ' ' '\n' | grep "^$SERVER/clip")"

echo "redirected streams: $passed checks passed, $failures failed"
[ $failures -eq 0 ]
