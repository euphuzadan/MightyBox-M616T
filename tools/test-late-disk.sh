#!/bin/sh
set -e
# Load only the function under test.
eval "$(sed -n '/^mount_late_disk() {/,/^}/p' "$1")"
disk_retry_pause_seconds=30
sleep() { :; }
sata_present() { [ "$waited" -ge 60 ]; }
mount_data() { [ "$waited" -ge 90 ]; }
disk_came_back() { echo "returned $1"; }
if mount_late_disk 60; then exit 1; fi
result=$(mount_late_disk 90)
[ "$result" = "DISK retry after 30s: device missing or unrecognised
DISK retry after 60s: mount failed
returned 90" ]
echo "late disk tests passed"
