export const WORK_DIR = '/tmp/freetvbox-clear'
export const SCRIPT_FILE = `${WORK_DIR}/run.sh`
export const LOG_FILE = `${WORK_DIR}/log`

export const clearScript = ({root = '', work = WORK_DIR} = {}) => SCRIPT
  .replaceAll('@ROOT@', root)
  .replaceAll('@WORK@', work)

const SCRIPT = String.raw`#!/bin/sh
root=@ROOT@
work=@WORK@
disk=$root/tmp/sda1
home=$root/root/freetvbox
data=$disk/freetvbox
imported=$data/alpine/recordings/Imported
relink_hold=$data/fetch-relink-hold
entries=$data/alpine/var/lib/tvheadend/dvr/log
originals=fetch-originals
recordings_per_pause=4

main() {
  case $1 in
    look) look ;;
    clear) clear_all ;;
    *) stop unknown ;;
  esac
}

look() {
  enter_fetch_folder
  list_files | awk '
    $2 == 3 { recordings++ }
    { files++; bytes += $3 }
    END { printf "RECORDINGS %d\nFILES %d\nBYTES %.0f\n", recordings, files, bytes }'
  other_fetch_files
  drive_space
  echo END
}

other_fetch_files() {
  for folder in $disk/hyhlshare $disk/PVOD; do
    [ -L $folder ] || [ ! -d $folder ] || du -sk $folder 2> /dev/null
  done | awk '{ kb += $1 } END { printf "STAYS %.0f\n", kb * 1024 }'
}

clear_all() {
  echo $$ > $work/pid
  lower_priority
  enter_fetch_folder
  list_files | with_totals > $work/list || stop unknown
  delete_listed
  rmdir $originals 2> /dev/null
  sync
  drive_space
  echo DONE
}

lower_priority() {
  type renice > /dev/null 2>&1 && renice -n 19 -p $$ > /dev/null 2>&1
  type ionice > /dev/null 2>&1 && ionice -c 3 -p $$ > /dev/null 2>&1
  return 0
}

enter_fetch_folder() {
  [ -f $home/boot.sh ] || stop not-installed
  grep -q " $disk " $root/proc/mounts || stop not-mounted
  for note in requested started plan; do
    [ ! -e $home/uninstall/$note ] || stop uninstalling
  done
  [ ! -L $disk/PVR ] || stop link
  [ -d $disk/PVR ] || nothing_there
  cd $disk/PVR && ls -A > /dev/null 2>&1 || stop unknown
  [ "$(pwd -P)" = "$(cd $disk && pwd -P)/PVR" ] || stop link
}

nothing_there() {
  printf 'RECORDINGS 0\nFILES 0\nBYTES 0\n'
  drive_space
  echo END
  echo DONE
  exit 0
}

list_files() {
  find_needed_details
  {
    list_records .
    [ -L $originals ] || [ ! -d $originals ] || { list_records $originals; list_set_aside; }
  } | without_needed_details | sort -n
}

list_records() {
  ls -lnA $1 2> /dev/null | awk -v folder=$1 '
    BEGIN { rank["nav"] = 1; rank["mda"] = 2; rank["mpg"] = 3 }
    /^-/ && NF == 9 && $9 ~ /^(record[0-9]+[.](mpg|mda|nav)|delete_record[0-9]+[.](mpg|mda|nav)_[0-9]+)$/ {
      number = $9
      sub(/^(delete_)?record/, "", number)
      kind = number
      sub(/[.].*/, "", number)
      sub(/^[0-9]+[.]/, "", kind)
      sub(/_.*/, "", kind)
      print number, rank[kind], $5, folder "/" $9
    }'
}

list_set_aside() {
  for file in $originals/imported-*.ts $originals/relink-*.ts; do
    [ -f "$file" ] && [ ! -L "$file" ] || continue
    is_one_line "$file" || continue
    echo "999999999 3 $(ls -ln "$file" | awk 'NR == 1 { print $5 }') $file"
  done
}

is_one_line() {
  [ "$(printf '%s\n' "$1" | wc -l)" -eq 1 ]
}

find_needed_details() {
  needed=" "
  known=0
  for entry in $(grep -lE '"comment": *"fetch-import [0-9]+ record[0-9]+"' $entries/* 2> /dev/null); do
    entry_has_file "$entry" || continue
    known=$((known + 1))
    needed="$needed$(sed -n 's/.*"fetch-import [0-9]* record\([0-9]*\)".*/\1/p' "$entry" | head -n 1) "
  done
  need_all=0
  [ $known -ge "$(count_imported)" ] || need_all=1
}

entry_has_file() {
  file=$(sed -n 's/.*"filename": *"\(.*\)".*/\1/p' "$1" | head -n 1 | sed 's|\\/|/|g')
  case $file in *\\*) return 0 ;; esac
  [ -n "$file" ] && [ -f "$data/alpine$file" ]
}

count_imported() {
  count=0
  for file in $imported/*.ts $relink_hold/*; do
    case $file in *.json) continue ;; esac
    [ ! -f "$file" ] || count=$((count + 1))
  done
  echo $count
}

without_needed_details() {
  awk -v needed="$needed" -v need_all=$need_all '
    { line[NR] = $0; number[NR] = $1; rank[NR] = $2; path[NR] = $4 }
    $4 == "./record" $1 ".mpg" { has_video[$1] = 1 }
    END {
      for (at = 1; at <= NR; at++) {
        is_needed = rank[at] < 3 && (need_all || index(needed, " " number[at] " ")) &&
          !(path[at] ~ /^[.]\// && has_video[number[at]])
        if (!is_needed) print line[at]
      }
    }'
}

with_totals() {
  awk '
    { bytes += $3; if ($2 == 3) count++
      path = $0; sub(/^[^ ]+ [^ ]+ [^ ]+ /, "", path)
      printf "%d %d %.0f %s\n", $2, count, bytes, path }'
}

delete_listed() {
  while read -r rank count bytes path; do
    is_fetch_file "$path" || stop unknown
    rm -f "$path"
    [ ! -e "$path" ] || stop not-deleted
    [ $rank -eq 3 ] || continue
    echo "DELETED $count $bytes"
    [ $((count % recordings_per_pause)) -ne 0 ] || sleep 1
  done < $work/list
}

is_fetch_file() {
  case $1 in
    */*/*) return 1 ;;
    ./record[0-9]*|./delete_record[0-9]*) return 0 ;;
    $originals/*) [ ! -L $originals ] ;;
    *) return 1 ;;
  esac
}

drive_space() {
  df -P -k $disk | awk 'NR > 1 { size = $2; free = $4 } END { printf "SIZE %.0f\nFREE %.0f\n", size, free }'
}

stop() {
  echo "STOP $1"
  exit 1
}

main "$@"
`
