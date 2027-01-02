#!/bin/sh
# Exercise the production loop with synthetic leases and stubbed device operations.
set -u
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
export FREETVBOX_DATA=$tmp FREETVBOX_DHCP_ROOT=$tmp/dhcp FREETVBOX_PROC=$tmp/proc
export FREETVBOX_WLAN0=$tmp/wlan0 FREETVBOX_ETH0_CARRIER=$tmp/carrier
export FREETVBOX_WL=mock_wl FREETVBOX_ETHERNET_PID=$tmp/eth.pid
export WIFI_UP_FUNCTIONS_ONLY=1
. "$(dirname "$0")/../wifi-up.sh"
fail() { echo "FAIL $*"; exit 1; }
dhcp_pid=$tmp/wifi.pid
vendor_dhcp_pid=$tmp/vendor.pid
mkdir -p "$wifi_state" "$ethernet_state" "$proc" "$wlan0"
echo 1 > "$eth0_carrier"
active_mode=0 trial= deadline=0 wifi_absent=0 failed_mode= clock_tick=1
driver_loaded() { return 0; }
associated() { return 0; }
ip() { echo "$*" >> "$tmp/actions"; }
mock_wl() { echo "$*" >> "$tmp/actions"; }
start_ethernet_client() { echo restart >> "$tmp/actions"; }
ethernet_client_runs() { return 1; }
seconds_up() { echo "$clock_tick"; }
check() { update_links || fail update; [ "$active_mode" = "$1" ] || fail "expected $1 got $active_mode"; }
check 0
[ ! -e "$tmp/actions" ] || fail default
echo 1 > "$dhcp_root/mode.try"
check 0
[ ! -e "$dhcp_root/mode.ready" ] || fail premature
echo 192.0.2.1/24 > "$ethernet_state/address"
check 1
grep -q 'radio off' "$tmp/actions" || fail radio
[ "$(cat "$dhcp_root/mode.ready")" = 1 ] || fail acknowledge
clock_tick=46
check 0
grep -q 'radio on' "$tmp/actions" || fail timeout
[ ! -e "$dhcp_root/mode.try" ] || fail expired
echo 2 > "$dhcp_root/mode.try"
check 0
echo 192.0.2.2/24 > "$wifi_state/address"
check 2
grep -q 'link set eth0 down' "$tmp/actions" || fail cable
echo 2 > "$base/network.mode"
rm "$dhcp_root/mode.try"
clock_tick=100
check 2
echo 1 > "$dhcp_root/mode.try"
check 0
grep -q restart "$tmp/actions" || fail restore
rm "$dhcp_root/mode.try"
check 2
echo invalid > "$base/network.mode"
check 0
echo 1 > "$base/network.mode"
rmdir "$wlan0"
check 1
mkdir "$wlan0"
check 1
[ "$(grep -c 'radio off' "$tmp/actions")" = 2 ] || fail late
echo 0 > "$base/network.mode"
check 0
echo 1 > "$dhcp_pid"
stop_link_client "$dhcp_pid" wlan0 && fail pid
echo 'network mode tests passed'
