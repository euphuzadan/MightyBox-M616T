#!/bin/bash
set -eu
if [ "${1:-}" = render ]; then
FREETVBOX_HOST_BUILD_ONLY=1 sh ui/host/build-host.sh > /tmp/region-build.txt 2>&1 || { grep -E "error|warning" /tmp/region-build.txt | head -20; exit 1; }
rm -rf build/region-mock; mkdir -p build/region-mock
FREETVBOX_SECOND_REGION=1 build/host/preview build/region-mock | grep -v bmp || :
cd build/region-mock; for f in *.bmp; do sips -s format png $f --out ${f%.bmp}.png > /dev/null; rm $f; done
exit 0
fi
cd "$(dirname "$0")/../../build/region-mock"
f=../../ui/fonts/Figtree-Bold.ttf; bg=0x26303a
l() { printf '%s' "$3" > $1.txt; nice -n 19 ffmpeg -threads 1 -loglevel error -y -i $2.png -vf "scale=1280:720:flags=lanczos,pad=1320:820:20:80:color=$bg,drawtext=fontfile=$f:textfile=$1.txt:fontsize=32:fontcolor=white:x=20:y=28" $1.png; }
l a region-1-joined-50 "1 - 1.0.15 after a scan on the TV: 50 channels, 70 and 71 are missing"
l b region-2-separate-57 "2 - New: 57 channels, the same list as after an install"
l c region-3-live-350 "3 - New: a second region (Wollongong) in Live TV, from 350"
l d region-4-guide-350 "4 - New: the same channels in the guide"
l e region-5-result-second-region "5 - Scan result: the box found a second region"
l g region-6-result-separate "6 - Scan result: from 50 to 57 channels"
l h region-7-result-all "7 - Scan result with every new line at once"
at=110
note=
for line in "Real channels: Sydney from your box," "Wollongong from the Freeview list." "The programme names are samples. No logos here." "" "350 is the usual place on Australian TVs for a" "channel whose number is taken. Wollongong keeps" "its own numbers where they are free: 6 and 8." "" "Please approve:" "A - channels of a second region show from 350" "B - 50 channels become 57 at the next scan" "C - the words in 5, 6 and 7"; do
  [ -z "$line" ] || { printf '%s' "$line" > k$at.txt; note="$note,drawtext=fontfile=$f:textfile=k$at.txt:fontsize=38:fontcolor=white:x=60:y=$at"; }
  at=$((at + 54))
done
nice -n 19 ffmpeg -threads 1 -loglevel error -y -f lavfi -i "color=$bg:s=1320x820" -frames:v 1 -vf "${note#,}" k.png
nice -n 19 ffmpeg -threads 1 -loglevel error -y -i a.png -i b.png -i c.png -i d.png -i e.png -i g.png -i h.png -i k.png -filter_complex "[0][1]hstack[p];[2][3]hstack[q];[4][5]hstack[r];[6][7]hstack[s];[p][q][r][s]vstack=4" second-region.png
