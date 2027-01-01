#!/bin/sh
# Run in the host shell, independent of the application and data mount.
for file in boot.previous.log boot.log; do
  echo "$file"
  grep -E '^(STAGE |DISK |STOP )' "/root/freetvbox/$file" 2>/dev/null | tail -30
done
[ -b /dev/sda ] && echo "disk present" || echo "disk absent"
grep -q ' /tmp/sda1 ' /proc/mounts && echo mounted || echo unmounted
pidof freetvboxd >/dev/null && echo running || echo "daemon absent"
