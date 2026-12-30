#!/bin/sh
set -eu
out=$1
mkdir -p "$out"
cd "$out"
cut_cues=$(dirname "$0")/cut_cues.py
made=$(cat "$0" "$cut_cues" | cksum)
[ "$(cat ready 2> /dev/null)" = "$made" ] && exit 0
rm -rf ./*
f="ffmpeg -hide_banner -loglevel error -y"
picture="-f lavfi -i testsrc2=size=640x360:rate=25:duration=12"
tone="-f lavfi -i sine=frequency=440:sample_rate=48000:duration=12,aformat=channel_layouts=stereo"
h264="-c:v libx264 -preset veryfast -pix_fmt yuv420p -g 25 -bf 2"
$f $picture $tone $h264 -c:a aac h264-aac.mp4
$f $picture $tone $h264 -g 125 -keyint_min 125 -sc_threshold 0 -c:a aac long-gaps.mp4
$f $picture $tone -c:v libx265 -preset ultrafast -x265-params log-level=error -pix_fmt yuv420p10le -c:a eac3 hevc10.mkv
$f $picture $tone -c:v mpeg4 -vtag XVID -bf 2 -c:a libmp3lame old.avi
$f $picture $tone -c:v mpeg2video -g 12 -c:a mp2 mpeg2.mpg
$f $picture $tone $h264 -c:a flac flac.mkv
$f $picture $tone $h264 -c:a dca -strict -2 dts.mkv
$f $picture $tone $h264 -c:a ac3 ac3.mkv
$f $picture $tone $h264 -af pan=5.1\|c0=c0\|c1=c1\|c2=c0\|c3=c0\|c4=c0\|c5=c1 -c:a ac3 -b:a 640k ac3-six.mkv
$f $picture $tone $h264 -ar 44100 -c:a ac3 ac3-44.mkv
$f $picture $tone $h264 -c:a ac3 ac3.mp4
$f $picture $tone -c:v mpeg4 -vtag XVID -bf 2 -c:a ac3 ac3.avi
$f $picture $tone $h264 -c:a ac3 -mpegts_flags system_b ac3.ts
$f $picture $tone -c:v libvpx-vp9 -deadline realtime -cpu-used 8 -c:a libopus vp9.webm
$f -f lavfi -i testsrc2=size=2560x1440:rate=25:duration=2 $h264 large.mp4
$f $picture $h264 -pix_fmt yuv422p colour.mp4
$f $picture $h264 h264.ts
long_picture="-f lavfi -i testsrc2=size=640x360:rate=25:duration=36"
long_tone="-f lavfi -i sine=frequency=440:sample_rate=48000:duration=36"
for gap in 15 50 250; do
  $f $long_picture $long_tone $h264 -g $gap -keyint_min $gap -sc_threshold 0 -c:a aac gap-$gap.ts
  $f $long_picture $long_tone -c:v mpeg2video -g $gap -bf 2 -sc_threshold 1000000000 -b:v 1500k \
    -c:a mp2 gap-$gap.mpg
done
$f -i gap-50.ts -c copy -output_ts_offset 214 later.ts
$f -i gap-50.mpg -c copy -output_ts_offset 214 later.mpg
cat gap-50.ts later.ts > gap-hole.ts
cat gap-50.mpg later.mpg > gap-hole.mpg
$f -stream_loop 15 -i gap-250.ts -c copy far.ts
$f -i gap-250.ts -c copy -mpegts_m2ts_mode 1 gap-250.m2ts
$f -i gap-250.ts -c copy gap-250.mkv
$f -i gap-250.mkv -c copy -f matroska - | cat > gap-no-cues.mkv
$f -i gap-250.ts -c copy gap-250.mp4
$f -f lavfi -i testsrc2=size=640x360:rate=25:duration=120 -f lavfi -i sine=frequency=440:duration=120 \
  -c:v libx264 -preset ultrafast -b:v 1500k -g 3000 -keyint_min 1 -sc_threshold 0 -pix_fmt yuv420p \
  -force_key_frames 0,10,20,30,40,50,60,70,80,90 -c:a ac3 late.ts
$f -i late.ts -c copy late.mkv
$f -i gap-50.ts -c copy whole-cues.mkv
$f -f lavfi -i testsrc2=size=320x180:rate=25:duration=180 -c:v libx264 -preset ultrafast -g 250 \
  -keyint_min 250 -sc_threshold 0 -pix_fmt yuv420p long-cues.mkv
python3 "$cut_cues" long-cues.mkv cut-cues.mkv 30000 1 length
python3 "$cut_cues" whole-cues.mkv sparse-cues.mkv 36000 10000 length
python3 "$cut_cues" long-cues.mkv no-length.mkv 100000 1 no-length
for clip in gap-*; do
  start=$(ffprobe -v error -show_entries format=start_time -of csv=p=0 $clip | head -1)
  ffprobe -v error -select_streams v -show_entries packet=pts_time,flags -of csv=p=0 $clip | grep K |
    awk -F, -v start="$start" '{ printf "%d\n", ($1 - start) * 1000 + 0.5 }' | sort -n > keys-$clip
done
$f $long_picture $h264 -g 2000 -keyint_min 2000 -sc_threshold 0 one-key.ts
$f $tone -c:a libmp3lame -metadata title='Low "Tide"' -metadata artist='The Salt Flats' -metadata album='Bays' song.mp3
$f $tone -c:a flac song.flac
$f $tone -c:a libopus song.opus
$f $tone -c:a aac song.m4a
$f $picture $tone $h264 -af pan=5.1\|c0=c0\|c1=c1\|c2=c0\|c3=c0\|c4=c0\|c5=c1 -c:a flac six.mkv
$f $tone -c:a ac3 song.ac3
$f $tone song.wav
$f $tone -c:a adpcm_ms adpcm.wav
$f $tone -c:a pcm_s24le song24.wav
$f $tone -c:a wmav2 song.wma
$f $tone -c:a alac song-alac.m4a
$f $tone -c:a libvorbis song.ogg
$f -f lavfi -i sine=frequency=440:sample_rate=44100:duration=12 -c:a pcm_s16le mono.wav
$f $tone -c:a eac3 song.eac3
printf '1\n00:00:01,000 --> 00:00:03,000\nHello <i>there</i>\nTwo\n\n2\n00:00:08,000 --> 00:00:09,500\nCaf\xe9\n' > latin.srt
printf '1\n00:00:01,000 --> 00:00:03,000\nHello <i>there</i>\n\n2\n00:00:08,000 --> 00:00:09,500\nLater\n' > plain.srt
$f -i h264-aac.mp4 $tone -i plain.srt -map 0:v -map 0:a -map 1:a -map 2 -c:v copy -c:a aac -c:s srt \
  -metadata:s:a:0 language=eng -metadata:s:a:1 language=fre -metadata:s:s:0 language=eng tracks.mkv
for language in German Forced Hearing English Spanish; do
  printf '1\n00:00:01,000 --> 00:00:03,000\n%s one\n\n2\n00:00:08,000 --> 00:00:09,500\n%s two\n' $language $language > $language.srt
done
$f -i h264-aac.mp4 $tone $tone -i German.srt -i Forced.srt -i Hearing.srt -i English.srt -i Spanish.srt \
  -map 0:v -map 0:a -map 1:a -map 2:a -map 3 -map 4 -map 5 -map 6 -map 7 -c:v copy -c:a aac -c:s srt \
  -metadata:s:a:0 language=fre -metadata:s:a:1 language=eng -metadata:s:a:2 language=eng \
  -metadata:s:s:0 language=ger -metadata:s:s:1 language=eng -metadata:s:s:2 language=eng \
  -metadata:s:s:3 language=eng -metadata:s:s:4 language=spa -disposition:a:0 default \
  -disposition:a:1 comment -disposition:a:2 0 -disposition:s:0 0 -disposition:s:1 forced \
  -disposition:s:2 hearing_impaired -disposition:s:3 0 -disposition:s:4 0 \
  -default_mode infer_no_subs languages.mkv
cp languages.mkv beside.mkv
cp plain.srt beside.srt
many=
marks=
for number in $(seq 0 19); do
  many="$many -map 1"
  marks="$marks -metadata:s:s:$number language=$([ $number = 19 ] && echo eng || echo ger)"
done
$f -i h264-aac.mp4 -i plain.srt -map 0 $many -c copy $marks many.mkv
$f -i tracks.mkv -map 0:v -map 0:s -c:v copy -c:s mov_text text.mp4
$f -i h264-aac.mp4 -c copy -hls_time 3 -hls_list_size 0 index.m3u8
$f -i gap-50.ts -c copy -hls_time 2 -hls_list_size 0 -hls_segment_filename 'steady%d.ts' steady.m3u8
for part in steady?.ts steady??.ts index0.ts index1.ts; do
  $f -copyts -i $part -map 0 -c copy -muxdelay 0 -muxpreload 0 -output_ts_offset 5000 late-$part
  for clock in "" late-; do
    $f -copyts -i $clock$part -map 0:v -c copy -muxdelay 0 -muxpreload 0 picture-$clock$part
    $f -copyts -i $clock$part -map 0:a -c copy -muxdelay 0 -muxpreload 0 sound-$clock$part
  done
done
$f -i gap-50.ts -c copy -bsf:a aac_adtstoasc -movflags +frag_keyframe+empty_moov+delay_moov+default_base_moof pieces.mp4
key="-encryption_key 30313233343536373839616263646566 -encryption_kid 00000000000000000000000000000001"
for part in steady?.ts steady??.ts; do
  $f -copyts -i $part -c copy -bsf:a aac_adtstoasc -movflags +empty_moov+delay_moov+default_base_moof+frag_discont \
    -frag_duration 60000000 -encryption_scheme cenc-aes-ctr $key locked-${part%.ts}.mp4
done
printf '#EXTM3U\n#EXT-X-TARGETDURATION:10\n#EXTINF:10,\nhttp://127.0.0.1:8099/index0.ts\n#EXTINF:10,\nfile:///etc/passwd\n#EXT-X-ENDLIST\n' > evil.m3u8
cp evil.m3u8 evil.mp4
cp h264-aac.mp4 disguised.mp3
head -c 200000 h264-aac.mp4 > cut.mp4
head -c 300000 /dev/urandom > noise.mkv
: > empty.mp4
$f -i h264-aac.mp4 -c copy -movflags +faststart front.mp4
head -c 250000 front.mp4 > torn.mp4
$f -f lavfi -i testsrc2=size=4000x3000:rate=1 -frames:v 1 -q:v 3 large.jpg
$f -f lavfi -i "color=white:size=800x600[a];color=blue:size=400x300[b];color=red:size=400x300[c];color=green:size=400x300[d];[a][b]overlay=0:0[e];[e][c]overlay=400:0[f];[f][d]overlay=0:300" -frames:v 1 -pix_fmt yuvj420p -q:v 2 halves.jpg
$f -i halves.jpg halves.png
python3 - <<'PYTHON'
import struct
plain = open('halves.jpg', 'rb').read()
large = open('large.jpg', 'rb').read()
def turned(data, value):
    tiff = b'MM\0*\0\0\0\x08\0\x01' + struct.pack('>HHIHH', 0x112, 3, 1, value, 0) + b'\0\0\0\0'
    block = b'Exif\0\0' + tiff
    return data[:2] + b'\xff\xe1' + struct.pack('>H', len(block) + 2) + block + data[2:]
for value in range(1, 9):
    open(f'turn-{value}.jpg', 'wb').write(turned(plain, value))
open('turned.jpg', 'wb').write(turned(large, 6))
bomb = bytearray(plain)
at = bomb.index(b'\xff\xc0')
bomb[at + 5:at + 9] = struct.pack('>HH', 65000, 65000)
open('bomb.jpg', 'wb').write(bomb)
png = bytearray(open('halves.png', 'rb').read())
png[16:24] = struct.pack('>II', 60000, 60000)
open('bomb.png', 'wb').write(png)
def boxes(name, *kinds):
    data, at = open(name, 'rb').read(), 0
    while at < len(data):
        size, kind = struct.unpack('>I4s', data[at:at + 8])
        if kind in kinds:
            yield data[at:at + size]
        at += size
def at_its_time(moof, clocks):
    timed, at = bytearray(moof), 0
    for track, ticks in enumerate((3600, 1024)):
        at = timed.index(b'tfdt', at) + 8
        timed[at:at + 8] = struct.pack('>Q', clocks[track])
        at = timed.index(b'trun', at) + 8
        clocks[track] += struct.unpack('>I', timed[at:at + 4])[0] * ticks
    return bytes(timed)
locked = [f'locked-steady{i}.mp4' for i in range(18)]
with open('locked-pieces.mp4', 'wb') as film:
    film.writelines(boxes(locked[0], b'ftyp', b'moov'))
    clocks = [0, 0]
    for name in locked:
        film.write(at_its_time(next(boxes(name, b'moof')), clocks) + next(boxes(name, b'mdat')))
film = open('h264-aac.mp4', 'rb').read()
index = film.rindex(b'moov') - 4
head = film[:index]
open('huge-head.bin', 'wb').write(head + struct.pack('>I4sQ', 1, b'free', 5 * 2 ** 30 - len(head)))
open('huge-tail.bin', 'wb').write(film[index:])
open('film.mp4', 'wb').write(film)
clock = lambda at: f'{at // 3600:02d}:{at // 60 % 60:02d}:{at % 60:02d}'
open('wide.srt', 'wb').write(open('latin.srt', 'rb').read().decode('latin1').encode('utf-16'))
open('film.srt', 'w').write(''.join(
    f'{i + 1}\n{clock(i * 4)},000 --> {clock(i * 4 + 2)},500\nLine {i}\n\n' for i in range(2500)))
PYTHON
truncate -s 64M exfat.img
mkfs.exfat -q exfat.img > /dev/null
echo "$made" > ready
