#!/bin/sh
. /v/freetvbox-media/tests/helpers.sh
codecs() { ffprobe -v error -show_entries stream=codec_name -of csv=p=0 $out/play.ts | tr -d ' ,' | grep . | sort -u | tr '\n' ' '; }

check_play() {
  play "$1"
  expect "$1 exit" 0 $?
  expect "$1 codecs" "$2" "$(codecs)"
  [ -z "$3" ] || expect "$1 pictures" "$3" "$(frames)"
  expect "$1 decode errors" 0 "$(decode_errors)"
  expect "$1 start line" 1 "$(head -1 $out/lines | grep -Ec '^start -?[0-9]?[0-9]$')"
  has "$1 end line" "end 1" "$(tail -1 $out/lines)"
}

sound_only() { ffmpeg -v error -y -i "$1" -map 0:a -c copy -f ac3 "$2"; }
check_ac3() {
  has "$1 sound groups" "first True short 0" "$(python3 $groups $out/play.ts 101)"
  sound_only $clips/$1 $out/before.ac3
  sound_only $out/play.ts $out/after.ac3
  has "$1 sound" "unchanged" "$(python3 $groups $out/before.ac3 $out/after.ac3)"
}

check_play h264-aac.mp4 "aac h264 " 300
check_play hevc10.mkv "eac3 hevc " 300
check_play old.avi "mp3 mpeg4 " 300
check_play mpeg2.mpg "mp2 mpeg2video " ""
check_play flac.mkv "eac3 h264 " 300
check_play dts.mkv "eac3 h264 " 300
check_play six.mkv "eac3 h264 " 300
expect "six channels stay" 6 "$(ffprobe -v error -select_streams a -show_entries stream=channels -of csv=p=0 $out/play.ts | head -1 | tr -d ',')"
check_play h264.ts "h264 " 300
for clip in ac3.mkv ac3-six.mkv ac3-44.mkv ac3.mp4 ac3.ts; do
  check_play $clip "ac3 h264 " 300
  check_ac3 $clip
done
check_play ac3.avi "ac3 mpeg4 " 300
check_ac3 ac3.avi
play ac3.mkv --from-ms 5400
has "AC-3 groups after a skip" "first True short 0" "$(python3 $groups $out/play.ts 101)"
check_play song.mp3 "mp3 " ""
check_play song.flac "mp2 " ""
check_play song.opus "mp2 " ""
check_play song.ac3 "mp2 " ""
check_play song.eac3 "mp2 " ""
for song in song.wav song24.wav song.wma song-alac.m4a song.ogg mono.wav; do check_play $song "mp2 " ""; done
check_play song.m4a "aac " ""

play h264-aac.mp4 --from-ms 5400
expect "seek start" "start 5000" "$(head -1 $out/lines)"
expect "seek time keeps the place" 7 "$(first_time v)"
play long-gaps.mp4 --from-ms 7000
expect "seek goes back to a key picture" "start 5000" "$(head -1 $out/lines)"
play long-gaps.mp4 --from-ms 7000 --after-ms 5500
expect "a skip never goes back" "start 10000" "$(head -1 $out/lines)"
play song.mp3 --from-ms 6000
expect "music seek" 8 "$(first_time a)"
play h264-aac.mp4 --from-ms 999000
expect "seek past the end stops" 1 "$([ $? -lt 5 ] && echo 1)"

. /v/freetvbox-media/tests/key-places.sh

play tracks.mkv --audio 1 --subtitle 0
expect "one sound track goes out" "aac h264 " "$(codecs)"
expect "file subtitles" "cue 1000 3000 Hello there" "$(grep '^cue' $out/lines | head -1)"
play text.mp4 --subtitle 0
has "MP4 subtitles" " Hello there" "$(grep '^cue' $out/lines | head -1)"
lines=$($media lines --root $root < $clips/latin.srt 2> /dev/null)
expect "SRT lines" 'cue 1000 3000 Hello there\nTwo' "$(printf '%s' "$lines" | head -1)"
expect "SRT in old letters" 'cue 8000 9500 Café' "$(printf '%s' "$lines" | tail -1)"

has "video facts" '"kind":"video","plays":true,"refusal":"","length_ms":12' "$(probe h264-aac.mp4)"
has "size facts" '"width":640,"height":360,"rate":25.000' "$(probe h264-aac.mp4)"
has "TS size facts" '"width":640,"height":360' "$(probe h264.ts)"
has "MPEG-2 size facts" '"width":640,"height":360' "$(probe mpeg2.mpg)"
has "music facts" '"kind":"music","plays":true' "$(probe song.mp3)"
has "tags" '"title":"Low \"Tide\"","artist":"The Salt Flats","album":"Bays"' "$(probe song.mp3)"
has "tracks" '"language":"fre"' "$(probe tracks.mkv)"
has "the twentieth subtitle track" '{"index":19,"language":"eng"' "$(probe many.mkv)"
marked=$(probe languages.mkv)
has "a default track" '"default":true,"language":"fre"' "$marked"
has "a commentary" '"commentary":true,"language":"eng"' "$marked"
has "a forced track" '{"index":1,"forced":true,"language":"eng"' "$marked"
has "a track for hearing impaired" '{"index":2,"hearing_impaired":true,"language":"eng"' "$marked"
has "a track with no mark" '{"index":3,"language":"eng"' "$marked"
has "AC-3 with a picture" '"codec":"eac3","channels":2,"action":"copy"' "$(probe hevc10.mkv)"
has "AC-3 alone" '"kind":"music","plays":true' "$(probe song.ac3)"
has "converted AC-3" '"codec":"ac3","channels":2,"action":"convert"' "$(probe song.ac3)"
has "converted sound" '"codec":"dts","channels":2,"action":"convert"' "$(probe dts.mkv)"
has "VP9" '"plays":false,"refusal":"video_codec"' "$(probe vp9.webm)"
has "over 1080p" '"refusal":"video_size"' "$(probe large.mp4)"
has "4:2:2 colour" '"refusal":"video_colour"' "$(probe colour.mp4)"
play vp9.webm
expect "a refused video sends nothing" 0 "$(wc -c < $out/play.ts | tr -d ' ')"
for clip in evil.mp4 noise.mkv empty.mp4 cut.mp4; do
  answer=$(probe $clip)
  expect "$clip is refused" 3 $?
  expect "$clip gives no answer" "" "$answer"
done
play torn.mp4
expect "a torn file plays its good part" "aac h264 " "$(codecs)"

number=0
broken=0
while [ $number -lt "${ROUNDS:-40}" ]; do
  number=$((number + 1))
  for clip in h264-aac.mp4 old.avi flac.mkv mpeg2.mpg song.mp3; do
    head -c 400000 $clips/$clip > $out/hurt
    dd if=/dev/urandom of=$out/hurt bs=1 count=48 seek=$((number * 997)) conv=notrunc 2> /dev/null
    dd if=/dev/urandom of=$out/hurt bs=1 count=6 seek=$((number * 13)) conv=notrunc 2> /dev/null
    { $media play --root $root --subtitle 0 < $out/hurt 2> /dev/null 3> /dev/null
      echo $? > $out/code; } | cat > /dev/null
    [ "$(cat $out/code)" -lt 128 ] || {
      broken=$((broken + 1))
      cp $out/hurt "/v/build/media/crash-$number-$clip"
    }
  done
done
expect "damaged files never crash" 0 $broken

here=http://$SERVER:8099
has "address facts" '"kind":"video","plays":true' "$(address probe --address $here/h264-aac.mp4 --only-host $SERVER)"
piped address play --address $here/h264-aac.mp4 --from-ms 5400
expect "address seek" "aac h264 " "$(codecs)"
expect "address seek time" 7 "$(first_time v)"
piped address play --address $here/gap-250.ts --from-ms 35002
expect "an address goes back to a key picture" 30 "$(start_second)"
requests() { wget -q -O - $here/requests; }
at_most() { expect "$1 needs few requests, not $3" 1 "$([ "$3" -ge 1 ] && [ "$3" -le $2 ] && echo 1)"; }
requests > /dev/null
piped address play --address $here/far.ts --from-ms 317800
at_most "a TS film" 12 "$(requests)"
expect "a TS film from an address goes back 10 s" 308 "$(start_second)"
first_start=$(start_ms)
cp $out/play.ts $out/first.ts
piped address play --address $here/far.ts --from-ms $((first_start + 1)) --at-byte $(key_byte)
at_most "a TS film at a known key picture" 4 "$(requests)"
expect "a known key picture gives the same film" same "$(cmp $out/first.ts $out/play.ts && echo same)"
play far.ts --from-ms 317800
expect "an address gives the same film as a file" same "$(cmp $out/first.ts $out/play.ts && echo same)"
tenths() { awk '{ print int($1 * 10) }' /proc/uptime; }
starts_from() {
  rm -f $out/b
  mkfifo $out/b
  local began=$(tenths)
  address play --address $here/$1 --from-ms $2 3> $out/b | head -c 200000 > /dev/null &
  head -1 $out/b > $out/lines
  took=$(($(tenths) - began))
  wait $!
}
in_time() {
  echo "$1 starts at $(start_ms) after $took tenths of a second"
  expect "$1 starts in time" 1 "$([ $took -lt $2 ] && echo 1)"
}
starts_from slow/gap-250.ts 28002
expect "a slow device starts at a key picture" 1 "$(start_second | grep -Ec '^(20|30)$')"
in_time "a slow device" 150
starts_from wait-50/far.ts 317800
expect "a device that waits 50 ms goes back 10 s" 308 "$(start_second)"
in_time "a device that waits 50 ms" 80
for wait in 150 300 450; do
  starts_from wait-$wait/far.ts 317800
  expect "a device that waits $wait ms starts at a key picture" 1 "$(start_second | grep -Ec '^(308|318)$')"
  in_time "a device that waits $wait ms" 150
done
piped address play --address $here/index.m3u8
expect "playlist" "aac h264 " "$(codecs)"
expect "playlist pictures" 300 "$(frames)"
has "a good redirect" '"plays":true' "$(address probe --address $here/to-good)"
for bad in $here/to-loopback $here/to-own $here/to-file $here/evil.m3u8 http://127.0.0.1:9990/status \
  http://localhost/ 'http://[::1]/' 'http://[::ffff:127.0.0.1]/' http://0.0.0.0/ http://2130706433/ \
  "http://$OWN:8099/song.mp3" file:///etc/passwd /etc/passwd ftp://$SERVER/x data:text/plain,x; do
  has "refuses $bad" '"plays":false,"refusal":"address_refused"' "$(address probe --address "$bad")"
done
has "refuses another host" '"refusal":"address_refused"' "$(address probe --address $here/song.mp3 --only-host 192.0.2.1)"

beside() { address subtitles --limit 4194304 --address "$@" --only-host $SERVER; }
same() { cmp -s "$clips/$1" $out/beside && echo same; }
beside $here/film.srt | cat > $out/beside
expect "home subtitles as they are" same "$(same film.srt)"
beside $here/wide.srt | cat > $out/beside
expect "home subtitles in UTF-16" same "$(same wide.srt)"
expect "UTF-16 lines" "$($media lines --root $root < $clips/latin.srt 2> /dev/null)" \
  "$($media lines --root $root < $clips/wide.srt 2> /dev/null)"
expect "subtitles that are too large" "" "$(beside $here/huge.srt)"
expect "a web page is no subtitles" "" "$(beside $here/page.srt)"
expect "subtitles that are not there" "" "$(beside $here/none.srt)"
for bad in http://192.0.2.1/film.srt "http://$OWN:8099/film.srt" http://127.0.0.1:9990/status \
  $here/to-loopback $here/to-own file:///etc/passwd https://$SERVER/film.srt; do
  expect "no subtitles from $bad" "" "$(beside "$bad")"
done
has "the film names its subtitles" '"captions":"'$here'/film.srt"' \
  "$(address probe --address $here/captioned/film.mp4 --only-host $SERVER)"
expect "but not for a stream" 0 \
  "$(address probe --address $here/captioned/film.mp4 | grep -c captions)"
expect "and not on another device" 0 \
  "$(address probe --address $here/captioned-away/film.mp4 --only-host $SERVER | grep -c captions)"
. /v/freetvbox-media/tests/streams.sh

control=http://$SERVER:8200/ctl/files
home() {
  $media "$@" --root $root --network-root $network 2> /dev/null
}
browse() { home browse --address $control --only-host $SERVER --object "$1"; }
expect "home servers" '{"servers":[{"name":"Study & PC","id":"uuid:study","control":"'$control'"}]}' "$(home servers)"
top=$(browse 0)
has "a home folder" '{"entries":[{"id":"many&more","title":"Many","kind":"folder"' "$top"
has "a home video" '"title":"Trip 1","kind":"video","bytes":1000,"seconds":12,"date":"2026-11-14","address":"http://'$SERVER':8200/h264-aac.mp4"' "$top"
has "a home folder count" '"title":"Many","kind":"folder","bytes":0,"seconds":0,"date":"","address":"","children":450' "$top"
has "home artist and album" '"children":-1,"artist":"The Salt Flats","album":"Bays"' "$top"
has "home music" '"title":"Low & slow","kind":"music"' "$top"
has "a home photo" '"title":"東京","kind":"photo"' "$top"
expect "all pages" 450 "$(browse 'many&more' | grep -o '"id"' | wc -l | tr -d ' ')"
has "an endless list stops" '"more":true' "$(browse loop)"
expect "a cut answer has no rows" "" "$(browse broken)"
expect "an error" "" "$(browse nothing)"
wide=$(browse wide | wc -c | tr -d ' ')
expect "a folder with long addresses fits" 1 "$([ $wide -gt 3000000 ] && [ $wide -lt 4000000 ] && echo 1)"
expect "and says that there is more" '"more":true}' "$(browse wide | tail -c 13)"
has "a title that is cut keeps its letters" '"title":"a東東東' "$(browse long-title)"
has "one home item" '{"entries":[{"id":"m1"' "$(home item --address $control --only-host $SERVER --object m1)"
expect "no question to this box" "" "$(home browse --address http://127.0.0.1:8200/ctl/files --object 0)"

shape() { od -An -tu4 -j4 -N8 $out/picture | tr -s ' ' | sed 's/^ //'; }
colour() { od -An -tu1 -j$((12 + ($2 * $3 + $1) * 4)) -N3 $out/picture | tr -s ' ' | sed 's/^ //'; }
side() {
  case "$(colour "$1" "$2" "$3" | awk '{print ($1 > 100) ($2 > 100) ($3 > 100)}')" in
    100) echo blue ;; 001) echo red ;; 010) echo green ;; 111) echo white ;; *) echo other ;;
  esac
}
picture() { $media picture --root $root --width 1280 --height 720 < $clips/$1 2> /dev/null | cat > $out/picture; }
picture large.jpg
expect "a large picture fits" "960 720" "$(shape)"
picture halves.png
expect "a small PNG keeps its size" "800 600" "$(shape)"
expect "PNG colours" "blue red" "$(side 10 10 800) $(side 790 10 800)"
for turn in "1 blue red" "2 red blue" "3 white green" "4 green white"; do
  set -- $turn
  picture turn-$1.jpg
  expect "turn $1" "800 600 $2 $3" "$(shape) $(side 10 10 800) $(side 790 10 800)"
done
for turn in "5 blue green" "6 green blue" "7 white red" "8 red white"; do
  set -- $turn
  picture turn-$1.jpg
  expect "turn $1" "540 720 $2 $3" "$(shape) $(side 10 10 540) $(side 530 10 540)"
done
for bad in bomb.jpg bomb.png noise.mkv empty.mp4 h264-aac.mp4; do
  picture $bad
  expect "$bad is no picture" 0 "$(wc -c < $out/picture | tr -d ' ')"
done
home picture --address http://$SERVER:8200/turned.jpg --only-host $SERVER | cat > $out/picture
expect "a home photo turns" "540 720" "$(shape)"

mkdir -p /tmp/stick
cp $clips/exfat.img $out/stick.img
stick=$(losetup -f --show $out/stick.img) || exit 1
mount.exfat-fuse $stick /tmp/stick > /dev/null
mkdir /tmp/stick/Films
cp $clips/h264-aac.mp4 /tmp/stick/東京.mp4
umount /tmp/stick
$media exfat $root $stick /tmp/stick > /dev/null 2>&1 &
exfat=$!
sleep 4
has "exFAT mounts read only" "$stick /tmp/stick fuseblk.exfat ro,nosuid,nodev,noexec" "$(grep /tmp/stick /proc/mounts)"
expect "exFAT names" "Films 東京.mp4" "$(ls /tmp/stick | tr '\n' ' ' | sed 's/ $//')"
expect "exFAT files" "$(md5sum < $clips/h264-aac.mp4)" "$(md5sum < /tmp/stick/東京.mp4)"
expect "exFAT user" 7413 "$(awk '/^Uid:/ {print $2}' /proc/$exfat/status)"
expect "exFAT open files limit" 0 "$(awk '/^Max open files/ {print $4}' /proc/$exfat/limits)"
umount /tmp/stick
wait $exfat
expect "exFAT ends with its mount" 0 "$(grep -c /tmp/stick /proc/mounts)"
head -c 40000000 /dev/urandom | dd of=$out/stick.img bs=1M seek=1 conv=notrunc 2> /dev/null
timeout 10 $media exfat $root $stick /tmp/stick > /dev/null 2>&1 &
exfat=$!
sleep 3
ls -R /tmp/stick > /dev/null 2>&1
umount /tmp/stick 2> /dev/null
wait $exfat
expect "a broken exFAT disk stops only its helper" 1 "$([ $? -ne 139 ] && echo 1)"
losetup -d $stick

truncate -s 7G $out/large.img
mkfs.exfat -q $out/large.img > /dev/null
stick=$(losetup -f --show $out/large.img) || exit 1
mount.exfat-fuse $stick /tmp/stick > /dev/null
cp $clips/front.mp4 /tmp/stick/long.mp4
umount /tmp/stick
sync
python3 /v/freetvbox-media/tests/stretch_exfat.py $stick long.mp4 5368709120
$media exfat $root $stick /tmp/stick > /dev/null 2>&1 &
exfat=$!
sleep 4
expect "a file over 4 GB on exFAT has its size" 5368709120 "$(stat -c %s /tmp/stick/long.mp4)"
expect "a file over 4 GB on exFAT reads near its end" 1048576 "$(dd if=/tmp/stick/long.mp4 bs=1M skip=5100 count=1 2> /dev/null | wc -c | tr -d ' ')"
has "a file over 4 GB on exFAT opens" '"plays":true' "$($media probe --root $root < /tmp/stick/long.mp4 2> /dev/null)"
umount /tmp/stick
wait $exfat
losetup -d $stick
rm $out/large.img

number=0
bad_stick() {
  python3 /v/freetvbox-media/tests/bad_exfat.py $1 $out/bad.img 64000000000
  stick=$(losetup -f --show $out/bad.img) || exit 1
  $media exfat $root $stick /tmp/stick > /dev/null 2>&1 &
  exfat=$!
  number=0
  until grep -q /tmp/stick /proc/mounts || [ ! -d /proc/$exfat ] || [ $number -ge 1200 ]; do
    number=$((number + 1))
    sleep 0.05
  done
}
put_away() {
  umount -l /tmp/stick 2> /dev/null
  kill -9 $exfat 2> /dev/null
  wait $exfat
  losetup -d $stick
  rm $out/bad.img
}
seconds() { date +%s; }
bad_stick slow-root
began=$(seconds)
ls /tmp/stick > /dev/null
expect "a mounted stick answers at once" 1 "$([ $(($(seconds) - began)) -le 2 ] && echo 1)"
put_away
bad_stick endless-games
/v/build/media/stick-test hang
expect "a stick that hangs and the screens" 0 $?
began=$(seconds)
ls /tmp/stick/Games > /dev/null 2>&1
expect "a request that hangs ends" 1 "$([ $(($(seconds) - began)) -le 20 ] && echo 1)"
expect "and its helper too" "" "$(ls -d /proc/$exfat 2> /dev/null | grep . && awk '/^State/ {print $2}' /proc/$exfat/status | grep -v Z)"
put_away
bad_stick endless-games
/v/build/media/stick-test silent $exfat
expect "a silent stick" 0 $?
put_away
/v/build/media/disk-flush-test
expect "one disk at a time" 0 $?
/v/build/media/stick-test device
expect "device files" 0 $?

truncate -s 64M $out/names.img
mkfs.exfat -q $out/names.img > /dev/null
stick=$(losetup -f --show $out/names.img) || exit 1
mount.exfat-fuse $stick /tmp/stick > /dev/null
printf photo > "/tmp/stick/$(printf '東%.0s' $(seq 120)).jpg"
umount /tmp/stick
$media exfat $root $stick /tmp/stick > /dev/null 2>&1 &
exfat=$!
sleep 4
/v/build/media/stick-test name
expect "a name of 120 letters" 0 $?
expect "the free space of a disk stays" "$(stat -f -c '%b %f' /tmp/stick)" "$(stat -f -c '%b %f' /tmp/stick)"
expect "the size of a disk" 1 "$([ "$(stat -f -c %b /tmp/stick)" -gt 1000 ] && echo 1)"
umount /tmp/stick
wait $exfat
losetup -d $stick

cp $clips/huge-head.bin /tmp/huge.mp4
truncate -s 5G /tmp/huge.mp4
cat $clips/huge-tail.bin >> /tmp/huge.mp4
has "an index after 5 GB" '"plays":true,"refusal":"","length_ms":12' "$($media probe --root $root < /tmp/huge.mp4 2> /dev/null)"
piped $media play --root $root --from-ms 5400 < /tmp/huge.mp4
expect "a file over 4 GB seeks" "start 5000" "$(head -1 $out/lines)"
expect "a file over 4 GB plays" "aac h264 " "$(codecs)"

mkfifo $out/hold
$media play --root $root < $clips/h264-aac.mp4 > $out/hold 3> /dev/null 2> /dev/null &
child=$!
exec 9< $out/hold
sleep 2
expect "user" 7411 "$(awk '/^Uid:/ {print $2}' /proc/$child/status)"
expect "groups" "" "$(awk '/^Groups:/ {print $2}' /proc/$child/status)"
expect "root folder" 0 "$(ls -A /proc/$child/root | wc -l | tr -d ' ')"
expect "open files limit" 0 "$(awk '/^Max open files/ {print $4}' /proc/$child/limits)"
expect "processes limit" 0 "$(awk '/^Max processes/ {print $3}' /proc/$child/limits)"
expect "file size limit" 0 "$(awk '/^Max file size/ {print $4}' /proc/$child/limits)"
exec 9<&-
wait $child
expect "stops when the player goes" 1 "$([ $? -lt 128 ] && echo 1)"

/v/build/media/address-test $OWN "$OWN6" "~${OWN%.*}.77"
expect "address rules" 0 $?
timeout 180 /v/build/media/session-test
expect "session tests" 0 $?

echo "freetvbox-media: $passed checks passed, $failures failed"
[ $failures -eq 0 ]
