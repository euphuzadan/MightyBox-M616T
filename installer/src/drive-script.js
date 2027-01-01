import crypto from 'node:crypto'

export const CHUNK_BYTES = 65536
export const SAMPLES = 4096
export const READ_TESTS = 1024
export const MARK_TEXT = 'FREETVBOX DRIVE SETUP'
export const MARK_BLOCK = 255
export const GO_SECONDS = 60
export const WORK_DIR = '/tmp/freetvbox-drive'

export const driveScript = ({root = '', path = '/sbin:/usr/sbin:/bin:/usr/bin'} = {}) => SCRIPT
  .replaceAll('@ROOT@', root)
  .replaceAll('@PATH@', path)
  .replaceAll('@WORK@', WORK_DIR)
  .replaceAll('@MARK@', MARK_TEXT)
  .replaceAll('@MARK_BLOCK@', String(MARK_BLOCK))
  .replaceAll('@CHUNK@', String(CHUNK_BYTES))
  .replaceAll('@SAMPLES@', String(SAMPLES))
  .replaceAll('@READ_TESTS@', String(READ_TESTS))
  .replaceAll('@GO_SECONDS@', String(GO_SECONDS))
  .replaceAll('@ZERO_CHUNK@', md5(Buffer.alloc(CHUNK_BYTES)))
  .replaceAll('@ZERO_SECTOR@', md5(Buffer.alloc(512)))
  .replaceAll('@ZERO_BLOCK@', md5(Buffer.alloc(4096)))

const md5 = (data) => crypto.createHash('md5').update(data).digest('hex')

const SCRIPT = String.raw`#!/bin/sh
mode=$1
seen_sectors=$2
seen_model=$3
seen_print=$4
root=@ROOT@
PATH=@PATH@
export PATH
disk=$root/dev/sda
part=$root/dev/sda1
sys=$root/sys/block/sda
work=@WORK@

main() {
  mkdir -p $work || stop no-work-folder
  require_tools
  case $mode in
    look) look ;;
    read) run_alone read_drive ;;
    sort) run_alone sort_drive ;;
    prepare) run_alone prepare_drive ;;
    erase) run_alone erase_drive ;;
    *) stop unknown-mode ;;
  esac
}

require_tools() {
  for tool in awk basename cat cp cut dd fdisk grep ls md5sum mkfs.xfs mount od pidof readlink sed \
    setsid sleep sort sync tail tr umount wc; do
    type $tool > /dev/null 2>&1 || stop missing-tool $tool
  done
  [ -e $part ] || type mknod > /dev/null 2>&1 || stop missing-tool mknod
}

require_true_tools() {
  printf XFSB > $work/head
  [ "$(kind_of_head)" = xfs ] || stop bad-tool head
  printf '\000aXFSB\000\000' | has_xfs_name || stop bad-tool copy
  ! printf 'aXFSBb\000' | has_xfs_name || stop bad-tool copy
  [ "$(printf '\125\252' | od -v -b | awk 'NR == 1 { print $2 $3 }')" = 125252 ] || stop bad-tool od
}

look() {
  other_run && stop still-running
  require_true_tools
  read_drive_facts
  echo "SECTORS $sectors"
  echo "MODEL $model"
  find_state
  echo "STATE $state"
}

find_state() {
  state=used
  if [ $marked = no ]; then [ -n "$partition" ] || state=unread
  elif [ $marked = other ]; then return 0
  elif [ $erasing = yes ]; then is_past_erase && state=unfinished
  elif [ -z "$partition" ] || has_our_table; then state=unfinished
  fi
  return 0
}

is_past_erase() {
  has_our_table || return 1
  kind=$(kind_at 2048) || stop read-error 2048
  [ "$kind" = xfs ] || { [ -z "$kind" ] && ! has_old_copy; }
}

read_drive() {
  check_drive
  [ $marked = no ] || stop changed
  require_zero_places
  require_zero_samples 0
  echo "STAGE done"
}

sort_drive() {
  read_drive_facts
  require_readable
  find_data
  echo "KIND $kinds"
  echo "TRACE $trace"
  echo "CUT $erasing"
  echo "PRINT $(print_of_drive)"
  echo "STAGE done"
}

erase_drive() {
  echo "STAGE check"
  require_seen_drive
  find_data
  require_seen_drive
  wait_for_go
  require_seen_drive
  echo "STAGE erase"
  mark=$erase_mark
  [ $erasing = yes ] || write_mark
  zero_old_partitions
  zero_places
  settle
  [ "$(hash_of $disk 512 0 1)" = @ZERO_SECTOR@ ] || stop write-failed
  data_found=write-failed
  require_zero_places
  echo "STAGE write"
  write_table
  format
  finish_drive
}

wait_for_go() {
  echo "STAGE ready"
  waited=0
  while [ ! -e $work/go ]; do
    [ $waited -lt @GO_SECONDS@ ] || stop no-signal
    sleep 1
    waited=$((waited + 1))
  done
}

require_seen_drive() {
  read_drive_facts
  [ "$sectors" = "$seen_sectors" ] && [ "$model" = "$seen_model" ] &&
    [ "$(print_of_drive)" = "$seen_print" ] || stop changed
}

prepare_drive() {
  echo "STAGE check"
  require_same_drive
  if [ $marked = yes ] && [ -n "$partition" ]; then
    require_our_table
    [ $erasing = yes ] || require_zero_samples $half_step
    wait_for_go
    require_same_drive
    finish_file_system
  else
    [ $erasing = no ] || stop not-empty 0
    require_zero_places
    require_zero_samples $half_step
    wait_for_go
    require_same_drive
    [ -z "$partition" ] || stop changed
    require_zero_places
    echo "STAGE write"
    [ $marked = yes ] || write_mark
    write_table
    format
  fi
  finish_drive
}

finish_drive() {
  echo "STAGE test"
  [ $in_use = yes ] || prove
  remove_mark
  echo "STAGE done"
}

require_same_drive() {
  check_drive
  [ "$sectors" = "$seen_sectors" ] && [ "$model" = "$seen_model" ] || stop changed
}

read_drive_facts() {
  require_service_mode
  require_one_internal_drive
  read_facts
  require_free
  read_mark
  find_partition
}

check_drive() {
  read_drive_facts
  [ $marked != other ] || stop other-mark
  [ -z "$partition" ] || [ $marked = yes ] || stop has-partition
}

require_service_mode() {
  level=$(tr ' ' '\n' < $root/proc/cmdline | grep '^runlevel=' | tail -n 1)
  [ "$level" = runlevel=4 ] || stop not-service-mode
  grep -q 'LD_PRELOAD=' $root/proc/cmdline && stop not-service-mode
  pidof freetvboxd > /dev/null && stop not-service-mode
  return 0
}

require_one_internal_drive() {
  internal=
  usb=
  unknown=
  for name in $(ls $root/sys/block | grep '^sd'); do
    link=$(readlink $root/sys/block/$name)
    case "$link" in
      */usb*) usb="$usb $name" ;;
      */ata[0-9]*/host*/block/$name)
        if on_first_port "$link"; then internal="$internal $name"; else unknown="$unknown $link"; fi ;;
      *) unknown="$unknown $link" ;;
    esac
  done
  [ -z "$unknown" ] || stop unknown-port "$unknown"
  [ -n "$internal" ] || { [ -n "$usb" ] && stop only-usb; stop no-drive; }
  [ -z "$usb" ] || stop more-drives
  [ "$internal" = " sda" ] || stop more-drives
}

on_first_port() {
  controller=$(echo "$1" | sed 's|/ata[0-9].*||')
  port=$(echo "$1" | sed 's|.*/ata\([0-9]*\)/.*|\1|')
  ports=$(ls $root/sys/block/$controller | grep '^ata[0-9]*$' | sed 's/^ata//' | sort -n | tr '\n' ' ')
  set -- $ports
  [ $# -eq 2 ] && [ "$1" = "$port" ]
}

read_facts() {
  read -r sectors < $sys/size && read -r sector_bytes < $sys/queue/logical_block_size &&
    read -r number < $sys/dev && read -r read_only < $sys/ro || stop no-facts
  model=$(tr -cd 'A-Za-z0-9 ._-' < $sys/device/model | sed 's/  */ /g; s/ $//')
  [ -b $disk ] && [ "$(number_of $disk)" = "$number" ] || stop no-facts
  [ "$read_only" = 0 ] || stop read-only
  [ "$sector_bytes" = 512 ] || stop sector-size
  size=$(echo "$sectors" | awk '/^[0-9]+$/ { print ($1 < 195312500 ? "small" : ($1 >= 4294967296 ? "big" : "fits")) }')
  case "$size" in
    fits) ;;
    small) stop too-small "$sectors" ;;
    big) stop too-big "$sectors" ;;
    *) stop no-facts ;;
  esac
  set -- $(echo "$sectors" | awk '{
    chunks = int($1 / 128); step = int(chunks / @SAMPLES@)
    printf "%.0f %.0f %.0f %.0f %.0f", chunks, step, int(step / 2), $1 - 128, $1 - 2048 }')
  chunks=$1 step=$2 half_step=$3 tail_sector=$4 part_sectors=$5 last_mb=$5
  empty_mark="@MARK@ 1 sectors=$sectors model=$model"
  erase_mark="@MARK@ 2 sectors=$sectors model=$model"
  mark=$empty_mark
  after_end=$(dd if=$disk bs=512 skip=$sectors count=1 2> /dev/null | wc -c)
  [ $after_end -eq 0 ] || stop bad-tool seek
}

require_free() {
  grep -q "^$disk" $root/proc/mounts && stop mounted
  return 0
}

read_mark() {
  dd if=$disk bs=4096 skip=@MARK_BLOCK@ count=1 > /dev/null 2>&1 || stop read-error
  marked=no
  erasing=no
  found=$(dd if=$disk bs=4096 skip=@MARK_BLOCK@ count=1 2> /dev/null | tr -d '\000')
  case "$found" in
    "$empty_mark") marked=yes ;;
    "$erase_mark") marked=yes erasing=yes ;;
    "@MARK@"*) marked=other ;;
  esac
}

find_partition() {
  partition=
  for entry in $sys/sda?*; do
    [ -e $entry ] && partition="$partition $(basename $entry)"
  done
  return 0
}

require_readable() {
  sample=0
  while [ $sample -lt @READ_TESTS@ ]; do
    read_or_stop @CHUNK@ $((sample * (chunks / @READ_TESTS@))) 1 65536
    sample=$((sample + 1))
    [ $((sample % 128)) -eq 0 ] && echo "READ $sample @READ_TESTS@"
  done
  read_or_stop 512 $last_mb 2048 1048576
}

read_or_stop() {
  for try in 1 2 3; do
    [ $(dd if=$disk bs=$1 skip=$2 count=$3 2> /dev/null | wc -c) -eq $4 ] && return 0
    sleep 1
  done
  stop read-error "$2"
}

find_data() {
  kinds=
  live=no
  trace=no
  starts=" 0 $(partition_starts | sort -n | awk '!seen[$1]++' | tr '\n' ' ')"
  for start in $starts; do
    kind=$(kind_at $start) || stop read-error "$start"
    if [ "$kind" = xfs ] && [ $start = 0 ] && [ "$starts" != " 0 " ]; then trace=yes
    elif [ "$kind" = xfs ]; then stop keep-drive "$start"
    elif [ -n "$kind" ]; then live=yes; add_kind
    fi
  done
  for start in 1 63 2048; do
    case "$starts" in *" $start "*) continue ;; esac
    kind=$(kind_at $start) || stop read-error "$start"
    if [ "$kind" = xfs ]; then trace=yes; elif [ -n "$kind" ]; then add_kind; fi
  done
  has_old_copy && trace=yes
  [ $trace = no ] || [ $live = yes ] || [ $erasing = yes ] || stop keep-drive trace
}

has_old_copy() {
  copies=no
  for quarter in 1 2 3; do
    at=$((chunks / 4 * quarter - 128))
    read_or_stop @CHUNK@ $at 256 16777216
    dd if=$disk bs=@CHUNK@ skip=$at count=256 2> /dev/null | has_xfs_name && copies=yes
  done
  [ $copies = yes ]
}

has_xfs_name() {
  tr '\000' '\n' | grep -q 'XFSB$'
}

partition_starts() {
  for entry in $sys/sda?*; do
    [ -e $entry/start ] && cat $entry/start
  done
  dd if=$disk bs=512 count=4 2> /dev/null | od -v -b | awk '
    function octal(text) { return substr(text, 1, 1) * 64 + substr(text, 2, 1) * 8 + substr(text, 3, 1) }
    function number(at, bytes) { return bytes ? byte[at] + 256 * number(at + 1, bytes - 1) : 0 }
    { for (field = 2; field <= NF; field++) byte[count++] = octal($field) }
    END {
      if (byte[510] != 85 || byte[511] != 170) exit
      for (at = 446; at < 510; at += 16) if (byte[at + 4]) printf "%.0f\n", number(at + 8, 4)
      if (number(512, 4) != 541673029) exit
      for (at = 1024; at < 2048; at += 128) if (number(at, 4)) printf "%.0f\n", number(at + 32, 6)
    }'
}

kind_at() {
  [ $(echo "$1 $sectors" | awk '{ print ($1 + 144 <= $2) }') = 1 ] || return 0
  read_head $1 || return 1
  kind_of_head
}

read_head() {
  dd if=$disk bs=512 skip=$1 count=144 2> /dev/null > $work/head
  [ $(wc -c < $work/head) -eq 73728 ]
}

kind_of_head() {
  case "$(head_text 0 4)" in
    XFSB) echo xfs; return ;;
    LUKS) echo linux; return ;;
  esac
  case "$(head_text 3 8)" in
    NTFS | -FVE-FS-) echo windows; return ;;
    EXFAT) echo computer; return ;;
  esac
  case "$(head_text 32 4) $(head_text 1024 2)" in
    NXSB* | *" H+" | *" HX") echo mac; return ;;
  esac
  if [ "$(head_text 82 5)" = FAT32 ] || [ "$(head_text 54 4)" = FAT1 ]; then echo computer
  elif [ "$(head_bytes 1080 2)" = 123357 ] || [ "$(head_text 65600 8)" = _BHRfS_M ] ||
    [ "$(head_text 512 8)" = LABELONE ] || [ "$(head_bytes 0 4)" = 374116053251 ] ||
    [ "$(head_bytes 4096 4)" = 374116053251 ]; then echo linux
  fi
}

head_text() {
  dd if=$work/head bs=1 skip=$1 count=$2 2> /dev/null | tr -cd 'A-Za-z0-9_+-'
}

head_bytes() {
  dd if=$work/head bs=1 skip=$1 count=$2 2> /dev/null | od -v -b |
    awk 'NR == 1 { $1 = ""; gsub(" ", ""); print }'
}

add_kind() {
  case " $kinds " in *" $kind "*) ;; *) kinds="$kinds $kind" ;; esac
}

print_of_drive() {
  {
    readlink $sys
    dd if=$disk bs=@CHUNK@ count=16 2> /dev/null
    for quarter in 1 2 3; do
      dd if=$disk bs=@CHUNK@ skip=$((chunks / 4 * quarter)) count=16 2> /dev/null
    done
    dd if=$disk bs=512 skip=$last_mb count=2048 2> /dev/null
  } | md5sum | cut -c 1-32
}

zero_old_partitions() {
  for entry in $sys/sda?*; do
    [ -e $entry/start ] || continue
    read -r start < $entry/start && read -r length < $entry/size || stop no-facts
    zero_part $start
    zero_part $(echo "$start $length" | awk '{ printf "%.0f", $1 + $2 - 2048 }')
  done
  for start in $(partition_starts); do zero_part $start; done
}

zero_part() {
  [ $(echo "$1 $sectors" | awk '{ print ($1 >= 4096 && $1 + 2048 <= $2) }') = 1 ] || return 0
  write_zeros 512 $1 2048
}

zero_places() {
  for quarter in 1 2 3; do
    write_zeros @CHUNK@ $((chunks / 4 * quarter - 128)) 256
  done
  write_zeros @CHUNK@ 49152 16
  write_zeros @CHUNK@ $((chunks - 256)) 256
  write_zeros 512 $last_mb 2048
  write_zeros @CHUNK@ 16 2032
  write_zeros 4096 0 @MARK_BLOCK@
}

write_zeros() {
  dd if=/dev/zero of=$disk bs=$1 seek=$2 count=$3 2> /dev/null || stop write-failed "$2"
}

require_zero_places() {
  dd if=$disk bs=@CHUNK@ skip=0 count=1 > /dev/null 2>&1 || stop read-error
  if [ $marked = yes ]; then
    [ "$(hash_of $disk 512 0 1)" = @ZERO_SECTOR@ ] || stop restart-needed
    require_zeros 0 1 15
    [ "$(hash_of $disk 4096 240 15)" = "$(hash_of /dev/zero 4096 0 15)" ] || stop not-empty 0
  else
    require_zeros 0 1 16
  fi
  require_zeros 16 1 240
  require_zeros 49152 1 16
  for quarter in 1 2 3; do
    require_zeros $((chunks / 4 * quarter - 128)) 1 256
  done
  require_zeros $((chunks - 256)) 1 256
  require_zero_read 512 $tail_sector 128
}

require_zero_samples() {
  sample=0
  log_from=$((chunks / 2 - 256))
  log_to=$((chunks / 2 + 1536))
  while [ $sample -lt @SAMPLES@ ]; do
    at=$((sample * step + $1))
    if [ $marked = no ] || [ -z "$partition" ] || [ $at -lt $log_from ] || [ $at -gt $log_to ]; then
      [ $at -lt 16 ] || require_zeros $at 1 1
    fi
    sample=$((sample + 1))
    [ $((sample % 256)) -eq 0 ] && echo "READ $sample @SAMPLES@"
  done
}

require_zeros() {
  next=$1
  left=$3
  while [ $left -gt 0 ]; do
    require_zero_read @CHUNK@ $next 1
    next=$((next + $2))
    left=$((left - 1))
  done
}

require_zero_read() {
  for try in 1 2 3; do
    read_hash=$(hash_of $disk $1 $2 $3)
    [ "$read_hash" = @ZERO_CHUNK@ ] && return 0
    echo "AGAIN $2 $read_hash $(dd if=$disk bs=$1 skip=$2 count=$3 2>&1 > /dev/null | tail -n 1)"
    sleep 1
  done
  dd if=$disk bs=$1 skip=$2 count=$3 > /dev/null 2>&1 || stop read-error "$2"
  read_bytes=$(dd if=$disk bs=$1 skip=$2 count=$3 2> /dev/null | wc -c)
  [ $read_bytes -eq @CHUNK@ ] || stop read-error "$2"
  stop $data_found "$2"
}

hash_of() {
  dd if=$1 bs=$2 skip=$3 count=$4 2> /dev/null | md5sum | cut -c 1-32
}

write_mark() {
  rm -f $work/mark
  { echo "$mark"; dd if=/dev/zero bs=4096 count=1 2> /dev/null; } > $work/mark
  dd if=$work/mark of=$disk bs=4096 seek=@MARK_BLOCK@ count=1 2> /dev/null || stop write-failed
  settle
  read_mark
  [ $marked = yes ] || stop write-failed
}

write_table() {
  printf 'n\np\n1\n2048\n\nw\n' | fdisk -u $disk > $work/fdisk.log 2>&1
  fdisk_code=$?
  settle
  has_written_table || stop write-failed
  [ $fdisk_code -eq 0 ] || stop restart-needed
  waited=0
  while find_partition && ! has_our_partition && [ $waited -lt 20 ]; do
    sleep 1
    waited=$((waited + 1))
  done
  has_our_partition || stop restart-needed
  require_our_table
}

has_written_table() {
  dd if=$disk bs=512 count=1 2> /dev/null > $work/head
  [ "$(head_bytes 450 1) $(head_bytes 454 4) $(head_bytes 510 2)" = "203 000010000000 125252" ] &&
    [ "$(partition_starts | tail -n 1)" = 2048 ]
}

has_our_partition() {
  [ "$partition" = " sda1" ] && read -r start < $sys/sda1/start && read -r length < $sys/sda1/size &&
    read -r number < $sys/sda1/dev && [ "$start" = 2048 ] && [ "$length" = "$part_sectors" ]
}

has_our_table() {
  has_our_partition && [ "$(byte_at $disk 450)" = 203 ] && [ "$(byte_at $disk 510)" = 125 ] &&
    [ "$(byte_at $disk 511)" = 252 ]
}

require_our_table() {
  has_our_table || stop other-table
  waited=0
  while [ ! -b $part ] && [ $waited -lt 10 ]; do
    sleep 1
    waited=$((waited + 1))
  done
  [ -e $part ] || mknod $part b $(echo $number | tr ':' ' ')
  [ -b $part ] && [ "$(number_of $part)" = "$number" ] || stop no-partition-file
}

finish_file_system() {
  first=$(hash_of $part 512 0 1)
  name=$(dd if=$part bs=4 count=1 2> /dev/null | tr -d '\000')
  if [ "$first" = @ZERO_SECTOR@ ]; then
    [ $erasing = no ] || is_past_erase || stop other-data
    echo "STAGE write"
    format
  elif [ "$name" = XFSB ] && [ "$(byte_at $part 126)" = 001 ]; then
    echo "STAGE write"
    require_same_drive
    dd if=/dev/zero of=$part bs=4096 count=1 2> /dev/null || stop write-failed
    settle
    format
  elif [ "$name" = XFSB ]; then
    mount_part
    others=$(ls -A $work/mount | grep -v '^freetvbox-drive-test$')
    umount $work/mount || stop test-failed
    [ -z "$others" ] || in_use=yes
  else
    stop other-data
  fi
}

format() {
  require_drive_to_format
  if ! make_file_system -i size=512; then
    first_reason=$(tail -n 1 $work/mkfs.log)
    echo "AGAIN format without -i size=512: $first_reason"
    require_drive_to_format
    make_file_system || stop format-failed "$(both_reasons "$first_reason" "$(tail -n 1 $work/mkfs.log)")"
  fi
  settle
}

require_drive_to_format() {
  require_same_drive
  require_our_table
  [ $marked = yes ] || stop changed
}

both_reasons() {
  if [ "$1" = "$2" ] || [ -z "$2" ]; then echo "$1"; else echo "$1; then: $2"; fi
}

make_file_system() {
  mkfs.xfs "$@" -l size=64m,lazy-count=1 -b size=4k -d agcount=4 $part > $work/mkfs.log 2>&1
}

prove() {
  mount_part
  file=$work/mount/freetvbox-drive-test
  dd if=/dev/urandom of=$work/test bs=1048576 count=4 2> /dev/null || stop test-failed
  written=$(md5sum < $work/test)
  cp $work/test $file || stop test-failed
  rm -f $work/test
  sync
  umount $work/mount || stop test-failed
  settle
  mount_part
  [ "$(md5sum < $file)" = "$written" ] || stop test-failed
  rm $file && sync && umount $work/mount || stop test-failed
}

mount_part() {
  mkdir -p $work/mount
  mount -t xfs $part $work/mount 2> $work/mount.log || stop test-failed "$(tail -n 1 $work/mount.log)"
}

remove_mark() {
  check_drive
  [ $marked = yes ] || stop changed
  require_our_table
  dd if=/dev/zero of=$disk bs=4096 seek=@MARK_BLOCK@ count=1 2> /dev/null || stop write-failed
  settle
  [ "$(hash_of $disk 4096 @MARK_BLOCK@ 1)" = @ZERO_BLOCK@ ] || stop write-failed
}

settle() {
  sync
  echo 3 2> /dev/null > $root/proc/sys/vm/drop_caches
  return 0
}

byte_at() {
  dd if=$1 bs=1 skip=$2 count=1 2> /dev/null | od -v -b | awk 'NR == 1 { print $2 }'
}

number_of() {
  ls -l $1 | awk '{ sub(",", "", $5); print $5 ":" $6 }'
}

run_alone() {
  other_run && stop still-running
  echo $$ > $work/pid
  in_use=no
  data_found=not-empty
  require_true_tools
  $1
  rm -f $work/pid
}

other_run() {
  running=$(cat $work/pid 2> /dev/null) && [ -n "$running" ] && [ "$running" != $$ ] &&
    tr '\000' ' ' 2> /dev/null < /proc/$running/cmdline | grep -q freetvbox-drive
}

stop() {
  echo "STOP $*"
  [ "$(cat $work/pid 2> /dev/null)" = $$ ] && rm -f $work/pid
  exit 3
}

main
`
