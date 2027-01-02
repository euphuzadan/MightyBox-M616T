#!/bin/sh
base=${FREETVBOX_DATA:-/tmp/sda1/freetvbox}
conf=$base/wifi.conf
unconfirmed_backup=$base/wifi.conf.previous
fetch_conf=${FREETVBOX_FETCH_WIFI:-/root/hybroad_wifi.ini}
wl=${FREETVBOX_WL:-/home/hybroad/bin/wl}
wlan0=${FREETVBOX_WLAN0:-/sys/class/net/wlan0}
driver_load=$base/wifi.attempt
dhcp_script=/root/freetvbox/udhcpc.script
dhcp_pid=/tmp/freetvbox-udhcpc-wlan0.pid
ethernet_pid=${FREETVBOX_ETHERNET_PID:-/tmp/freetvbox-udhcpc.pid}
dhcp_log=${FREETVBOX_DHCP_LOG:-/root/freetvbox/dhcp.log}
proc=${FREETVBOX_PROC:-/proc}
vendor_dhcp_pid=/tmp/udhcpc.wlan0.pid
dhcp_root=${FREETVBOX_DHCP_ROOT:-/tmp/freetvbox-dhcp}
ethernet_state=$dhcp_root/eth0
wifi_state=$dhcp_root/wlan0
resolv=${FREETVBOX_RESOLV:-/etc/resolv.conf}
alpine_resolv=$base/alpine/etc/resolv.conf
eth0_carrier=${FREETVBOX_ETH0_CARRIER:-/sys/class/net/eth0/carrier}
rejoin_request=/tmp/freetvbox-wifi-rejoin
power_save_switch=/tmp/freetvbox-wifi-power-save
power_save_applied=0
uptime_file=${FREETVBOX_UPTIME:-/proc/uptime}
tcp_connections=${FREETVBOX_TCP:-/proc/net/tcp /proc/net/tcp6}
lan_address=${FREETVBOX_LAN_ADDRESS:-/tmp/freetvbox-lan-address}
ethernet_first_wait=${FREETVBOX_ETHERNET_WAIT:-120}
ethernet_longest_wait=1800
check_seconds=3
rejoin_after_checks=5
interface_wait_seconds=120
driver_wait_seconds=20

log() { echo "$(date +%H:%M:%S) $*"; }
setting() { sed -n "s/^$1=//p" "$2" | tr -d '\r' | head -n 1; }

restore_unconfirmed_settings() {
  [ -f $unconfirmed_backup ] || return 0
  if [ -s $unconfirmed_backup ]; then
    mv -f $unconfirmed_backup $conf
  else
    rm -f $conf $unconfirmed_backup
  fi
  log "RESTORED Wi-Fi settings from before an unconfirmed join"
}

import_fetch_settings() {
  is_gone $conf || return 0
  [ -f $fetch_conf ] || return 1
  local psk security
  psk=$(setting passwd $fetch_conf)
  security=$(security_of "$(setting authmode $fetch_conf)" "$psk")
  umask 077
  printf 'ssid=%s\npsk=%s\nsecurity=%s\ncipher=%s\n' "$(setting ssid $fetch_conf)" "$psk" \
    "$security" "$(cipher_of "$(setting encrypttype $fetch_conf)")" > $conf
  log "IMPORTED Fetch Wi-Fi settings security=$security"
}

is_gone() {
  case "$(ls -d $1 2>&1)" in *": No such file or directory") return 0 ;; esac
  return 1
}

security_of() {
  local mode
  mode=$(echo "$1" | tr 'a-z' 'A-Z' | tr -d ' _-')
  case "$mode" in
    *WPA2*) echo wpa2 ;;
    *WPA*DISABLED*|NONE|OPEN) echo open ;;
    *WPA*) echo wpa ;;
    *WEP*|*SHARED*) echo wep ;;
    '') [ -n "$2" ] && echo wpa2 || echo open ;;
    *) echo "$mode" ;;
  esac
}

cipher_of() {
  local type
  type=$(echo "$1" | tr 'a-z' 'A-Z')
  case "$type" in
    *TKIP*AES*|*AES*TKIP*) echo both ;;
    *TKIP*) echo tkip ;;
    *AES*|*CCMP*) echo aes ;;
    *) echo "" ;;
  esac
}

wsec_for() {
  case "$2" in
    both) echo 6 ;;
    tkip) echo 2 ;;
    aes) echo 4 ;;
    *) [ "$1" = wpa ] && echo 6 || echo 4 ;;
  esac
}

answer_arp_per_interface() {
  echo 1 > /proc/sys/net/ipv4/conf/all/arp_ignore
  echo 2 > /proc/sys/net/ipv4/conf/all/arp_announce
}

announce_wifi_address() {
  local cidr
  cidr=$(cat $wifi_state/address 2>/dev/null)
  [ -n "$cidr" ] && chroot $base/alpine /bin/busybox arping -U -c 2 -I wlan0 "${cidr%/*}" \
    >/dev/null 2>&1
}

radio_up() {
  $wl -i wlan0 mpc 0
  $wl -i wlan0 country AU
  $wl -i wlan0 up
}

associated() {
  $wl -i wlan0 bssid 2>/dev/null | grep -qv '00:00:00:00:00:00'
}

join() {
  local ssid security cipher
  ssid=$(setting ssid $conf)
  security=$(setting security $conf)
  cipher=$(setting cipher $conf)
  [ -n "$ssid" ] || return 1
  case "${security:-wpa2}" in
    open|wpa|wpa2) ;;
    *) log "UNSUPPORTED Wi-Fi security $security"; return 1 ;;
  esac
  $wl -i wlan0 disassoc
  $wl -i wlan0 infra 1
  $wl -i wlan0 auth 0
  case "${security:-wpa2}" in
    open) join_open "$ssid" ;;
    wpa) join_with_password "$ssid" "$(wsec_for wpa "$cipher")" 4 wpapsk ;;
    wpa2) join_with_password "$ssid" "$(wsec_for wpa2 "$cipher")" 128 wpa2psk ;;
  esac
  log "JOIN requested security=${security:-wpa2}"
}

join_open() {
  $wl -i wlan0 wsec 0
  $wl -i wlan0 wpa_auth 0
  $wl -i wlan0 sup_wpa 0
  $wl -i wlan0 join "$1" imode bss amode open
}

join_with_password() {
  $wl -i wlan0 wsec "$2"
  $wl -i wlan0 wpa_auth "$3"
  $wl -i wlan0 sup_wpa 1
  $wl -i wlan0 set_pmk "$(setting psk $conf)"
  $wl -i wlan0 join "$1" imode bss amode "$4"
}

requested_address() {
  sed -n "s/^$1=//p" "${FREETVBOX_FIXED_CONF:-/root/freetvbox/fixed-address.conf}" 2>/dev/null |
    awk -F. 'NR == 1 { if (NF != 4) exit
      for (i = 1; i <= 4; i++) if ($i !~ /^[0-9]+$/ || $i > 255) exit
      print "-r " $0 }'
}

start_dhcp() {
  [ -f $vendor_dhcp_pid ] && kill "$(cat $vendor_dhcp_pid)" 2>/dev/null
  [ -f $dhcp_pid ] && kill "$(cat $dhcp_pid)" 2>/dev/null
  udhcpc -i wlan0 -b -t 5 -T 3 -A 30 -s $dhcp_script \
    -x "hostname:$(hostname)" $(requested_address wlan0) -p $dhcp_pid
}

ethernet_up() {
  [ "$(cat $eth0_carrier 2>/dev/null)" = 1 ] && [ -f $ethernet_state/address ]
}

wifi_dns() {
  if [ -s $wifi_state/resolv.conf ]; then
    cat $wifi_state/resolv.conf
  elif [ -s $wifi_state/router ]; then
    echo "nameserver $(cat $wifi_state/router)"
  fi
}

keep_wifi_dns_without_ethernet() {
  ethernet_up && return 0
  [ -f $wifi_state/address ] || return 0
  local wanted
  wanted=$(wifi_dns)
  [ -n "$wanted" ] || return 0
  [ "$wanted" = "$(cat $resolv 2>/dev/null)" ] && return 0
  echo "$wanted" > $resolv
  [ -d $base/alpine/etc ] && echo "$wanted" > $alpine_resolv
  log "DNS from Wi-Fi"
}

release_ethernet() {
  [ -f $ethernet_state/router ] && \
    ip route del default via "$(cat $ethernet_state/router)" dev eth0 metric 0 2>/dev/null
  [ -f $ethernet_state/address ] && ip addr del "$(cat $ethernet_state/address)" dev eth0 2>/dev/null
  rm -f $ethernet_state/router $ethernet_state/address
}

preferred_address() {
  local carrier
  carrier=$(ethernet_carrier)
  if [ "$carrier" = 1 ] && [ -f $ethernet_state/address ]; then
    cat $ethernet_state/address
  elif [ -f $wifi_state/address ]; then
    cat $wifi_state/address
  fi
}

apply_power_save() {
  local wanted=0
  [ "$1" = 1 ] && [ -f $power_save_switch ] && wanted=2
  [ "$wanted" = "$power_save_applied" ] && return 0
  $wl -i wlan0 PM $wanted && power_save_applied=$wanted
  log "WI-FI POWER_SAVE PM=$wanted ETHERNET=$1 NOW=$($wl -i wlan0 PM 2>/dev/null)"
}

ethernet_carrier() { cat $eth0_carrier 2>/dev/null; }

seconds_up() { cut -d. -f1 $uptime_file; }

watch_ethernet() {
  local carrier=$(ethernet_carrier)
  if [ "$carrier" != "$last_carrier" ]; then
    if [ "$carrier" = 1 ]; then
      log "ETHERNET connected"
      [ -f $ethernet_pid ] && kill -USR1 "$(cat $ethernet_pid)" 2>/dev/null
    else
      log "ETHERNET disconnected"
      release_ethernet
      announce_wifi_address
    fi
    last_carrier=$carrier
    ethernet_alone_since=
  fi
  rescue_ethernet "$carrier"
}

rescue_ethernet() {
  if [ -f $ethernet_state/address ]; then
    ethernet_alone_since=
    ethernet_wait=$ethernet_first_wait
    return 0
  fi
  if [ "$1" = 0 ] || fallback_address_in_use || { [ "$1" != 1 ] && [ -f $wifi_state/address ]; }; then
    ethernet_alone_since=
    return 0
  fi
  [ -n "$ethernet_alone_since" ] || ethernet_alone_since=$(seconds_up)
  local alone=$(($(seconds_up) - ethernet_alone_since))
  [ $alone -ge $ethernet_wait ] || return 0
  restart_ethernet_port $alone
}

fallback_address_in_use() {
  cat $tcp_connections 2>/dev/null |
    grep -qE '^ *[0-9]+: ([0-9A-F]{24})?[0-9A-F]{4}FEA9:[0-9A-F]{4} [0-9A-F]+:[0-9A-F]{4} 01 '
}

restart_ethernet_port() {
  log "ETHERNET no address for ${1}s CARRIER=$(ethernet_carrier); taking eth0 down and up"
  ip link set eth0 down
  sleep 2
  ip link set eth0 up
  ethernet_client_runs || start_ethernet_client
  last_carrier=
  ethernet_alone_since=$(seconds_up)
  ethernet_wait=$((ethernet_wait * 2))
  [ $ethernet_wait -le $ethernet_longest_wait ] || ethernet_wait=$ethernet_longest_wait
}

ethernet_client_runs() {
  local pid=$(cat $ethernet_pid 2>/dev/null)
  [ -n "$pid" ] && grep -q udhcpc $proc/$pid/cmdline 2>/dev/null
}

start_ethernet_client() {
  log "ETHERNET no DHCP client; starting one"
  udhcpc -i eth0 -b -t 5 -T 3 -A 30 -s $dhcp_script -x "hostname:$(hostname)" \
    $(requested_address eth0) -p $ethernet_pid >> $dhcp_log 2>&1 &
}

start_wifi() {
  [ $wifi_step != joined ] || return 0
  [ -f $base/wifi.enabled ] || [ -f $driver_load ] || return 0
  [ -e $wlan0 ] || { note_missing_interface; return 0; }
  if [ $wifi_step = missing ]; then
    driver_loaded || return 0
    radio_up
    wifi_step=on
  fi
  import_fetch_settings || { note_missing_settings; return 0; }
  [ $settings_missing = 0 ] || rm -f $rejoin_request
  join
  start_dhcp
  wifi_step=joined
}

driver_loaded() {
  [ -f $driver_load ] || return 0
  [ -n "$interface_since" ] || interface_since=$(seconds_up)
  local waited=$(($(seconds_up) - interface_since))
  [ $waited -ge $driver_wait_seconds ] || return 1
  log "DRIVER load not finished after $waited s; joining with $(cat $wlan0/address)"
}

note_missing_interface() {
  [ $interface_missing = 0 ] && [ $(($(seconds_up) - started_at)) -ge $interface_wait_seconds ] ||
    return 0
  interface_missing=1
  log "NO wlan0 after $interface_wait_seconds s; still watching the cable"
}

note_missing_settings() {
  [ $settings_missing = 0 ] || return 0
  settings_missing=1
  log "NO Wi-Fi settings yet"
}

watch_wifi() {
  [ $wifi_step = joined ] || return 0
  if [ -f $rejoin_request ]; then
    rm -f $rejoin_request
    log "REJOIN requested by settings"
    join && start_dhcp
    missed=0
  fi
  apply_power_save "$last_carrier"
  if associated; then
    missed=0
    return 0
  fi
  missed=$((missed + 1))
  [ $missed -ge $rejoin_after_checks ] && { join; missed=0; }
}

publish_address() {
  local address=$(preferred_address)
  [ -n "$address" ] && [ "$address" != "$(cat $lan_address 2>/dev/null)" ] &&
    echo "$address" > $lan_address
}

pause_between_checks() {
  local running=$(($(seconds_up) - started_at))
  if [ $wifi_step != joined ] && [ $running -lt $interface_wait_seconds ]; then sleep 1
  else sleep $check_seconds
  fi
}

# The TV writes a volatile request first. Only a second OK saves network.mode.
network_mode() {
  local mode=
  if [ -f "$base/network.mode" ]; then
    { read -r mode && ! read -r extra; } < "$base/network.mode" || mode=
  fi
  case "$mode" in
    1) echo 1 ;;
    2) echo 2 ;;
    *) echo 0 ;;
  esac
}

stop_link_client() {
  local pid
  pid=$(cat "$1" 2>/dev/null) || return 0
  case "$pid" in ''|*[!0-9]*|0|1) return 1 ;; esac
  [ -d "$proc/$pid" ] || return 0
  [ "$(cat "$proc/$pid/comm")" = udhcpc ] || return 1
  tr '\000' ' ' < "$proc/$pid/cmdline" | grep -q " -i $2 " || return 1
  kill "$pid" || return 1
  rm -f "$1"
}

disable_wifi() {
  [ -e "$wlan0" ] || return 0
  driver_loaded || return 1
  stop_link_client "$dhcp_pid" wlan0 || return 1
  stop_link_client "$vendor_dhcp_pid" wlan0 || return 1
  "$wl" -i wlan0 disassoc >/dev/null 2>&1
  "$wl" -i wlan0 down || return 1
  "$wl" -i wlan0 radio off || return 1
  ip addr flush dev wlan0 || return 1
  ip link set wlan0 down || return 1
  rm -f "$wifi_state/address" "$wifi_state/router" "$wifi_state/resolv.conf"
  wifi_step=missing
  power_save_applied=0
  missed=0
}

disable_ethernet() {
  stop_link_client "$ethernet_pid" eth0 || return 1
  release_ethernet
  ip link set eth0 down || return 1
  last_carrier=0
  ethernet_alone_since=
}

switch_links() {
  local wanted=$1
  if [ "$active_mode" = 1 ] && [ "$wanted" != 1 ] && [ -e "$wlan0" ]; then
    wifi_step=missing
    "$wl" -i wlan0 radio on || return 1
    ip link set wlan0 up || return 1
  fi
  if [ "$active_mode" = 2 ] && [ "$wanted" != 2 ]; then
    ip link set eth0 up || return 1
    last_carrier=
    ethernet_client_runs || start_ethernet_client
  fi
  active_mode=$wanted
  case "$wanted" in
    1) disable_wifi || return 1 ;;
    2) disable_ethernet || return 1 ;;
  esac
  log "NETWORK mode=$wanted"
}

link_ready() {
  case "$1" in
    1) ethernet_up && [ -s "$ethernet_state/address" ] ;;
    2) [ -s "$wifi_state/address" ] && associated ;;
    *) return 1 ;;
  esac
}

update_links() {
  local saved wanted request now
  saved=0
  if [ -f "$base/network.mode" ]; then saved=$(network_mode); fi
  if [ "$failed_mode" = "$saved" ]; then saved=0; else failed_mode=; fi
  wanted=$saved
  request=
  if [ -f "$dhcp_root/mode.try" ]; then read -r request < "$dhcp_root/mode.try" || request=; fi
  case "$request" in
    1|2)
      now=$(seconds_up)
      if [ "$trial" != "$request" ]; then
        trial=$request
        deadline=$((now + 45))
      fi
      if [ "$now" -ge "$deadline" ]; then
        rm -f "$dhcp_root/mode.try"
        trial=
      elif link_ready "$request"; then
        wanted=$request
      else
        # Allow the target interface to acquire a lease before cutting the other.
        wanted=0
      fi ;;
    *) trial= ;;
  esac
  if [ "$wanted" = 1 ] && [ -e "$wlan0" ] && ! driver_loaded; then return 1; fi
  if [ "$wanted" != "$active_mode" ] ||
     { [ "$wanted" = 1 ] && [ "$wifi_absent" = 1 ] && [ -e "$wlan0" ]; }; then
    wifi_absent=0
    [ -e "$wlan0" ] || wifi_absent=1
    if ! switch_links "$wanted"; then
      failed_mode=$wanted
      log "NETWORK switch failed, recovering Automatic"
      rm -f "$dhcp_root/mode.try" "$dhcp_root/mode.ready"
      trial=
      switch_links 0 || return 1
    fi
  fi
  if [ -n "$trial" ] && [ "$trial" = "$active_mode" ] && link_ready "$trial"; then
    echo "$trial" > "$dhcp_root/mode.ready"
  else
    if [ -e "$dhcp_root/mode.ready" ]; then rm -f "$dhcp_root/mode.ready"; fi
  fi
}


watch_links() {
  local failed_mode= active_mode=0 trial= deadline=0 wifi_absent=0
  rm -f "$dhcp_root/mode.try" "$dhcp_root/mode.ready"
  local last_carrier= ethernet_alone_since= ethernet_wait=$ethernet_first_wait
  local wifi_step=missing interface_since= interface_missing=0 settings_missing=0 missed=0
  local started_at=$(seconds_up)
  while true; do
    update_links || { sleep 3; continue; }
    [ "$active_mode" = 1 ] || start_wifi
    [ "$active_mode" = 2 ] || watch_ethernet
    [ "$active_mode" = 1 ] || watch_wifi
    keep_wifi_dns_without_ethernet
    publish_address
    pause_between_checks
  done
}

main() {
  restore_unconfirmed_settings
  answer_arp_per_interface
  watch_links
}

[ -n "${WIFI_UP_FUNCTIONS_ONLY:-}" ] || main
