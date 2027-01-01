export const COPY_WORK_DIR = '/tmp/freetvbox-fetch-copy'
export const COPY_SCRIPT_FILE = `${COPY_WORK_DIR}/run.sh`
export const COPY_LIMITS = {file: 40, reads: 120, writes: 200, pulse: 10}

export const fetchCopyScript = ({sources, copy, work = COPY_WORK_DIR, limits = COPY_LIMITS}) => SCRIPT
  .replaceAll('@SOURCES@', () => sources.join(' '))
  .replaceAll('@COPY@', () => copy)
  .replaceAll('@WORK@', () => work)
  .replace(/@(file|reads|writes|pulse)@/g, (_, name) => limits[name])

const SCRIPT = String.raw`#!/bin/sh
sources="@SOURCES@"
copy=@COPY@
work=@WORK@
file_seconds=@file@
read_seconds=@reads@
write_seconds=@writes@
pulse_seconds=@pulse@
too_late=124
tab=$(printf '\t')

main() {
  : > $work/found
  : > $work/readable
  : > $work/unread
  : > $work/late
  : > $work/proven
  started=$(seconds)
  read_in_time ls $copy/taken && finish KEPT
  is_not_there || finish UNFINISHED
  read_in_time cp $copy/proven $work/proven || is_not_there || finish UNFINISHED
  for source in $sources; do find_files $source; done
  while IFS="$tab" read -r folder name; do check_file "$folder" "$name"; done < $work/found
  runs_within $write_seconds save_copy
  result=$?
  cat $work/unread $work/late | not_proven | sed 's/^/NOT_COPIED /'
  case $result in
    0) [ -s $work/late ] && finish UNFINISHED; finish SAVED ;;
    $too_late) is_moving && finish UNFINISHED ;;
  esac
  grep -q 'No space left' $work/errors && finish FULL
  finish NOT_WRITTEN
}

is_not_there() { grep -q 'No such file' $work/errors; }

find_files() { read_in_time list_files $1 || leave_out $? "$(basename $1)"; }

list_files() {
  if ! ls -d $1 2> $work/missing; then grep -q 'No such file' $work/missing; return; fi
  folder=$(dirname $1)
  cd $folder || return
  find $(basename $1) -type f 2> $work/missing > $work/names
  awk -v folder="$folder" '{ print folder "\t" $0 }' $work/names >> $work/found
  sed 's/^find: //; s/: [^:]*$//' $work/missing >> $work/unread
}

check_file() {
  if read_in_time cat "$1/$2"; then echo "$1$tab$2" >> $work/readable; else leave_out $? "$2"; fi
}

leave_out() {
  [ $1 = $too_late ] && list=late || list=unread
  echo "$2" >> $work/$list
}

read_in_time() {
  left=$((started + read_seconds - $(seconds)))
  [ $left -gt 0 ] || return $too_late
  [ $left -lt $file_seconds ] || left=$file_seconds
  runs_within $left "$@"
}

save_copy() {
  mkdir -p $copy && chmod 700 $copy && rm -f $copy/not-copied || return
  while IFS="$tab" read -r folder name; do
    mkdir -p "$copy/$(dirname "$name")" && cp -p "$folder/$name" "$copy/$name.part" ||
      is_unread_now || return
  done < $work/readable
  sync
  { echo 3 > /proc/sys/vm/drop_caches; } 2> /dev/null
  while IFS="$tab" read -r folder name; do
    [ -e "$copy/$name.part" ] || continue
    cmp -s "$folder/$name" "$copy/$name.part" && mv "$copy/$name.part" "$copy/$name" &&
      echo "$name" >> $copy/proven || is_unread_now || return
  done < $work/readable
  not_proven < $work/unread > $work/left-out
  while IFS= read -r name; do remove_unproven "$name" || return; done < $work/left-out
  [ ! -s $work/left-out ] || cp $work/left-out $copy/not-copied || return
  chmod -R go-rwx $copy || return
  [ -s $work/late ] || date > $copy/taken || return
  sync
}

not_proven() {
  awk -v list=$work/proven 'BEGIN { while ((getline name < list) > 0) proven[name] } !($0 in proven)'
}

remove_unproven() {
  rm -f "$copy/$1.part" || return
  [ -e "$copy/$1" ] || return 0
  find "$copy/$1" -type f | sed "s#^$copy/##" | not_proven > $work/unproven
  while IFS= read -r file; do rm -f "$copy/$file" || return; done < $work/unproven
}

is_unread_now() {
  cat "$folder/$name" > /dev/null 2>&1 && return 1
  echo "$name" >> $work/unread
  rm -f "$copy/$name.part"
}

runs_within() {
  limit=$(($(seconds) + $1))
  shift
  "$@" > /dev/null 2> $work/errors < /dev/null &
  worker=$!
  looks=0
  while kill -0 $worker 2> /dev/null; do
    looks=$((looks + 1))
    if [ $looks -le 20 ]; then
      usleep 10000 2> /dev/null || sleep 0.01 2> /dev/null || sleep 1
    elif [ $(seconds) -ge $limit ]; then
      before=$(finished_requests)
      sleep $pulse_seconds
      after=$(finished_requests)
      kill -9 $worker 2> /dev/null
      return $too_late
    else
      usleep 100000 2> /dev/null || sleep 0.1 2> /dev/null || sleep 1
    fi
  done
  wait $worker
}

is_moving() { [ -n "$after" ] && [ "$before" != "$after" ]; }

finished_requests() {
  number=$(awk '$5 == "/tmp/sda1" { print $3 }' /proc/self/mountinfo 2> /dev/null | tail -n 1)
  [ -z "$number" ] || awk '{ print $1 + $5 }' /sys/dev/block/$number/stat 2> /dev/null
}

seconds() {
  local whole rest
  { IFS=. read -r whole rest < /proc/uptime; } 2> /dev/null || whole=$(date +%s)
  echo $whole
}

finish() {
  echo SNAPSHOT_$1
  exit 0
}

main
`
