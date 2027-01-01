#!/bin/sh
set -eu
busybox=$1
usage=$2
work=$(mktemp -d)
sed -n 's/^=== //p' "$usage" | cut -d' ' -f1 | grep -vx fstrim | sort > "$work/box-names"
"$busybox" --list | sort > "$work/names"
diff "$work/box-names" "$work/names"
for name in $(sed -n 's/^=== //p' "$usage" | grep -v skipped | grep -vx fstrim); do
  awk -v name="$name" '/^=== / { on = $2 == name; next } on && !/^BusyBox v/' "$usage" | sed '/^$/d' > "$work/box"
  "$busybox" "$name" --help 2>&1 < /dev/null | sed -e '/^BusyBox v/d' -e '/^$/d' > "$work/here"
  diff "$work/box" "$work/here" || { echo "$name does not have the options of the box" >&2; exit 1; }
done
rm -r "$work"
echo "The options of all programs are those of the box"
