. /v/freetvbox-media/tests/stream-network.sh

has "a public address plays" '"kind":"music","plays":true' "$(public probe --address $far/file/song.mp3)"
has "a public name plays" '"plays":true' "$(public probe --address http://public.test:8098/file/song.mp3)"
has "a public IPv6 address plays" '"plays":true' "$(public probe --address "http://[$PUBLIC6]:8098/file/song.mp3")"
has "a public IPv6 name plays" '"plays":true' "$(public probe --address http://six.test:8098/file/song.mp3)"
has "a name with a home address first uses the public one" '"plays":true' "$(public probe --address http://mixed.test:8098/file/song.mp3)"
hits > /dev/null
has "a long DNS answer over TCP" '"plays":true' "$(public probe --address http://long.test:8098/file/song.mp3)"
has "DNS over TCP was used" dns-over-tcp "$(hits)"
wget -q -T 5 -O /dev/null "http://[$HOME6]:8098/empty"
expect "the home IPv6 server can be reached" 0 $?

hits > /dev/null
for bad in $near/file/song.mp3 "http://$OWN:8098/" http://127.0.0.1:8098/ "http://[::1]:8098/" \
  "http://[::ffff:$SERVER]:8098/file/song.mp3" "http://[$HOME6]:8098/file/song.mp3" "http://[$OWN6]/" \
  http://private.test:8098/file/song.mp3 http://mapped.test:8098/file/song.mp3 \
  http://homesix.test:8098/file/song.mp3 http://loop.test:8098/ http://own.test:8098/ \
  http://10.1.1.1/ http://192.168.1.1/ http://172.16.0.1/ http://100.64.0.1/ http://3232235777/ \
  http://0xc0a80101/ http://0300.0250.1.1/ http://192.168.257/ "http://[fd00::1]/" \
  "$far/to?$near/file/song.mp3" "$far/to?http://private.test:8098/file/song.mp3" \
  "$far/to?$far/to?$near/file/song.mp3" "$far/to?http://[::ffff:$SERVER]:8098/file/song.mp3" \
  "$far/to?file:///etc/passwd" "$far/to?ftp://$PUBLIC:8098/file/song.mp3" \
  "$far/to?tcp://0.0.0.0:7000?listen=1" "$far/to?//$SERVER:8098/file/song.mp3" \
  "tcp://0.0.0.0:7000?listen=1" "tls://0.0.0.0:7000?listen=1" "tcp://$PUBLIC:8098" \
  "crypto+$far/file/song.mp3" "concat:$far/file/song.mp3" "hls+$far/live.m3u8" "udp://$PUBLIC:8098" \
  "httpproxy://$PUBLIC:8098" "file:///etc/passwd" /etc/passwd data:audio/mpeg,x \
  $far/child-private.m3u8 $far/segment-private.m3u8 $far/segment-redirect.m3u8; do
  has "public only refuses $bad" '"plays":false,"refusal":"address_refused"' "$(public probe --address "$bad")"
done
has "a private key address" '"plays":false,"refusal":"address_refused"' "$(public probe --address $far/key-private.m3u8)"
has "files and listeners in a playlist" '"plays":false' "$(public probe --address $far/segment-file.m3u8)"
has "both limits count" address_refused "$(public probe --address $far/file/song.mp3 --only-host $SERVER)"
number=0
while [ $number -lt 8 ]; do
  number=$((number + 1))
  public probe --address http://flip.test:8098/file/song.mp3 > /dev/null
done
seen=$(hits)
has "a name that changes reaches the public address" "$PUBLIC/file/song.mp3" "$seen"
expect "nothing at home was asked" "" "$(echo "$seen" | tr ' ' '\n' | grep -v "^$PUBLIC/" | grep -v dns-over-tcp)"

expect "a port that nobody serves" 1 "$(public probe --address http://$PUBLIC:9/ | grep -c '"refusal":"no_response"')"
refusal_of() { has "$2 from $1" '"plays":false,"refusal":"'"$2"'"' "$(public probe --address "$1")"; }
refusal_of $far/nothing not_found
refusal_of $far/broken site_error
refusal_of "$far/to?/broken" site_error
refusal_of $far/loop-a too_many_redirects
refusal_of http://nobody.test/ no_response
refusal_of https://$PUBLIC:8098/ no_response
has "a silent server" '"refusal":"timeout"' "$(public probe --address $far/silent)"
has "a server that drips" '"refusal":"timeout"' "$(public probe --address $far/drip)"
has "a web page" '"refusal":"web_page"' "$(public probe --address $far/page)"
has "a file that is no media" '"refusal":"unreadable"' "$(public probe --address $far/file/noise.mkv)"
has "a video codec that the box refuses" '"refusal":"video_codec"' "$(public probe --address $far/file/vp9.webm)"
piped public play --address $near/radio
expect "a refused play fails" 3 $?
expect "a refused play says why" "refused address_refused" "$(cat $out/lines)"

has "the name of a station" '"station":"Café FM"' "$(public probe --address $far/radio)"
has "an old station" '"plays":true' "$(public probe --address $far/old-radio)"
piped public play --address $far/radio
expect "a dropped station is a failure" 4 $?
long=$(printf '東%.0s' $(seq 66))
expect "titles" "title The Salt Flats - Low Tide|title Don't Stop start 999000 end 5|title $long|title Café|title " \
  "$(grep '^title' $out/lines | tr '\n' '|' | sed 's/|$//')"
expect "a title forges no line" 1 "$(grep -Ec '^(start|end|cue)' $out/lines)"
expect "a dropped station has no end line" 0 "$(grep -c '^end' $out/lines)"
sound() { ffmpeg -v error -i $out/play.ts -map 0:a -c copy -f framemd5 - | grep -v '^#' | awk '{print $NF}'; }
sound > $out/with-titles
expect "a station has no broken sound" 0 "$(decode_errors)"
play song.mp3
sound > $out/without-titles
expect "titles leave all but the last frame" "" "$(head -n -1 $out/without-titles | diff - $out/with-titles | head -8)"

. /v/freetvbox-media/tests/waits.sh

hits > /dev/null
has "a public playlist in a playlist" '"plays":true' "$(public probe --address $far/master.m3u8)"
piped public play --address $far/whole.m3u8
expect "a whole playlist ends well" 0 $?
has "a whole playlist has an end line" "end 1" "$(tail -1 $out/lines)"
hits > /dev/null
piped timeout 60 $media play --root $root --network-root $network --public-only 1 --address $far/live.m3u8
expect "a live playlist that stops is a failure" 1 "$([ $? -ne 0 ] && echo 1)"
live=$(hits)
has "a live playlist plays its end" index3.ts "$live"
expect "a live playlist starts at the live edge" 0 "$(echo "$live" | grep -c index0.ts)"

hits > /dev/null
piped timeout 10 $media play --root $root --network-root $network --public-only 1 --address $far/flood.m3u8
asked=$(hits | wc -w)
expect "parts of 0 seconds play" 1 "$([ $asked -ge 30 ] && echo 1)"
expect "parts of 0 seconds cause about 10 requests a second, with redirects ($asked in 10 s)" 1 "$([ $asked -le 150 ] && echo 1)"
piped public play --address $far/radio
has "a station with sound only" "kind music" "$(cat $out/lines)"
piped public play --address $far/whole.m3u8
has "a stream with video" "kind video" "$(cat $out/lines)"
expect "the kind comes first" "kind video" "$(head -1 $out/lines)"

piped public play --address $far/whole.m3u8 --sound-only 1
expect "sound only refuses video" 4 $?
expect "it names the kind and nothing else" "kind video" "$(cat $out/lines)"
expect "it sends no byte" 0 "$(wc -c < $out/play.ts | tr -d ' ')"
piped public play --address $far/radio --sound-only 1
has "sound only plays a station" "start " "$(cat $out/lines)"

has "the public address of the home" '"refusal":"address_refused"' "$(public probe --address $far/file/song.mp3 --refused-host $PUBLIC)"
has "a redirect to the public address of the home" address_refused "$(public probe --address "http://[$PUBLIC6]:8098/to?$far/file/song.mp3" --refused-host $PUBLIC)"
has "another public address" '"plays":true' "$(public probe --address $far/file/song.mp3 --refused-host 45.10.10.11)"

public text --address $far/list.m3u --limit 1000 | cat > $out/text
expect "a playlist as it is" "$(printf '#EXTM3U\r\n#EXTINF:-1,Café\r\nhttp://a.example/x\r\n' | md5sum)" "$(md5sum < $out/text)"
for bad in $far/zero.m3u $far/page-as-text $far/page $far/empty $far/endless $far/short $far/nothing \
  $near/list.m3u; do
  expect "no text from $bad" "" "$(public text --address $bad --limit 100000)"
done
public servers > /dev/null
expect "no search with public only" 2 $?
public browse --address $far/ctl --object 0 > /dev/null
expect "no home folders with public only" 2 $?
cp $out/resolv.conf $network/etc/resolv.conf
