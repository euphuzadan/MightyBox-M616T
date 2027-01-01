import path from 'node:path'
import {ENV_PARTITIONS, INSTALL_DIR} from './box.js'

const SCRIPT_FILE = '/tmp/freetvbox-env-backup.sh'
const COPY_MS = 180000

export const backUpEnvironment = async ({shell, ui}) => {
  const folder = `${INSTALL_DIR}/backup`
  await shell.upload({data: Buffer.from(SCRIPT), path: SCRIPT_FILE})
  for (const partition of ENV_PARTITIONS) {
    const {output} = await shell.run(`sh ${SCRIPT_FILE} ${partition} ${folder} ${path.posix.basename(partition)}`,
      {timeoutMs: COPY_MS})
    const [, result] = /^BACKUP_(\w+)$/m.exec(output) ?? []
    ui?.note?.(`Copy of ${partition}: ${result ?? 'no reply'}`)
    if (!DONE.includes(result)) throw new Error(`Could not back up ${partition}.`)
  }
  await shell.run(`rm -f ${SCRIPT_FILE}`)
}

const DONE = ['KEPT', 'MADE', 'NEWER', 'CHANGED', 'CHANGED_NOT_COPIED', 'UNREAD',
  'UNREAD_AND_NEWER']

const SCRIPT = String.raw`#!/bin/sh
partition=$1
folder=$2
name=$3
image=$folder/$name.img

main() {
  mkdir -p $folder || stop
  rm -f $folder/$name.*.new $image.new
  bytes=$(size_of_partition)
  [ -n "$bytes" ] && [ "$bytes" -gt 0 ] || stop
  if [ -e $image ] && ! cat $image > /dev/null 2>&1; then
    if has_our_start $partition; then finish UNREAD; fi
    save_beside newer || stop
    finish UNREAD_AND_NEWER
  fi
  if is_good $image; then
    is_same $image && finish KEPT
    has_our_start $partition && finish KEPT
    save_beside newer || finish KEPT
    finish NEWER
  fi
  if has_our_start $partition; then
    set_bad_aside || stop
    save_beside changed || finish CHANGED_NOT_COPIED
    finish CHANGED
  fi
  set_bad_aside && save_as $image || stop
  finish MADE
}

set_bad_aside() {
  [ -e $image ] || return 0
  free=$(free_name $image.bad) && mv $image $free
}

save_beside() {
  for made in $folder/$name.$1*.img; do is_same $made && return 0; done
  free=$(free_name $folder/$name.$1 .img) && save_as $free
}

free_name() {
  for number in "" 2 3 4 5 6 7 8 9; do
    [ -e $1$number$2 ] || [ -L $1$number$2 ] || { echo $1$number$2; return 0; }
  done
  return 1
}

size_of_partition() {
  sectors=$(cat /sys/class/block/$name/size 2> /dev/null)
  if [ -n "$sectors" ]; then echo $((sectors * 512)); else wc -c < $partition; fi
}

is_good() {
  is_whole $1 && ! has_our_start $1 && strings $1 | grep -q '^MEMCONFIG='
}

is_whole() {
  [ -f $1 ] && cat $1 > /dev/null 2>&1 && [ $(wc -c < $1) -eq $bytes ]
}

is_same() { cmp -s $partition $1; }

has_our_start() {
  strings $1 | grep -E '^MEMCONFIG=' | grep -qE '[= ](ip|runlevel|LD_PRELOAD)='
}

save_as() {
  if dd if=$partition of=$1.new bs=65536 2> /dev/null; then
    sync
    { echo 3 > /proc/sys/vm/drop_caches; } 2> /dev/null
    is_whole $1.new && is_same $1.new && mv $1.new $1 && sync && return 0
  fi
  rm -f $1.new
  return 1
}

finish() {
  echo BACKUP_$1
  exit 0
}

stop() {
  echo BACKUP_FAILED
  exit 1
}

main
`
