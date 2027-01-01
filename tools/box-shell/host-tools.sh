#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
folders=$(for folder in /usr/sbin /usr/bin /sbin /bin; do [ -L $folder ] || echo $folder; done)
moved=/host-tools/moved.txt

main() {
  case "$1" in
    hide) shift; hide "$@"; link_other_applets; check "$@" ;;
    show) show ;;
  esac
}

hide() {
  local path name
  mkdir -p /host-tools
  /host-tools/busybox touch $moved
  for path in $(not_on_box "$@"); do
    name=${path##*/}
    /host-tools/busybox mv "$path" "/host-tools/$name"
    echo "$name $path" >> $moved
  done
}

not_on_box() {
  local folder path name kept
  for folder in $folders; do
    for path in "$folder"/*; do
      name=${path##*/}
      for kept in "$@"; do
        case "$name" in $kept) continue 2 ;; esac
      done
      /host-tools/busybox grep -qxF -- "$name" "$here/box-programs.txt" || echo "$path"
    done
  done
}

link_other_applets() {
  local name
  for name in $(/host-tools/busybox --list); do
    [ -e "/host-tools/$name" ] || [ -L "/host-tools/$name" ] || /host-tools/busybox ln -s busybox "/host-tools/$name"
  done
}

check() {
  local left
  left=$(not_on_box "$@")
  [ -z "$left" ] || { echo "Programs that the box lacks are in the PATH: $left" >&2; exit 1; }
}

show() {
  local name path
  while read -r name path; do /host-tools/busybox mv "/host-tools/$name" "$path"; done < $moved
  /host-tools/busybox rm $moved
}

main "$@"
