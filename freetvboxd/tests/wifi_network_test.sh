#!/bin/sh
set -u
repo=$(cd "$(dirname "$0")/../.." && pwd)
dhcp_script=$repo/boot-hook/udhcpc.script
wifi_up=$repo/freetvboxd/wifi-up.sh
failures=0

main() {
  test_ethernet_lease_writes_dns
  test_wifi_lease_with_cable_in_keeps_ethernet_dns
  test_wifi_lease_without_cable_writes_dns
  test_wifi_lease_before_alpine_exists
  test_cable_out_moves_dns_to_wifi
  test_old_lease_without_dns_uses_router
  test_fetch_security_types
  test_join_matches_security
  test_password_never_logged
  test_unreadable_settings_are_not_replaced
  test_no_fixed_address_changes_nothing
  test_fixed_address_replaces_the_lease
  test_fixed_address_outside_the_network
  test_fixed_address_that_is_reserved
  test_fixed_address_follows_the_network_size
  test_fixed_address_taken_by_another_device
  test_fixed_address_taken_by_the_other_link
  test_links_have_their_own_fixed_address
  test_trial_wins_and_ends
  test_damaged_settings_fall_back
  test_address_that_cannot_be_added_falls_back
  test_reapply_after_an_older_script
  test_self_check
  test_cable_out_and_in_with_a_fixed_address
  test_requested_address
  test_join_waits_for_the_driver_load
  test_join_with_a_finished_load_does_not_wait
  test_join_after_a_load_that_never_finishes
  test_cable_is_watched_without_wlan0
  test_wlan0_that_comes_late_joins
  test_cable_is_watched_without_wifi_settings
  test_port_without_an_address_restarts_with_growing_gaps
  test_port_with_an_address_is_left_alone
  test_new_address_starts_the_gaps_again
  test_port_is_left_alone_while_a_computer_uses_the_fallback_address
  test_port_with_no_cable_is_left_alone_on_wifi
  test_port_with_no_cable_and_no_wifi_is_left_alone
  test_cable_that_comes_back_gets_an_address
  test_port_that_is_down_comes_up
  test_first_cable_on_a_wifi_box_gets_the_full_wait
  test_port_waits_after_a_computer_stops_using_the_fallback_address
  test_port_restart_starts_a_dead_dhcp_client
  test_port_restart_keeps_a_running_dhcp_client
  [ $failures = 0 ] || { echo "wifi_network_test: $failures failures"; exit 1; }
  echo "wifi_network_test: all passed"
}

test_ethernet_lease_writes_dns() {
  setup
  carrier 1
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  expect "$(cat $root/resolv.conf)" "nameserver 192.168.1.1" "eth0: DNS written"
  expect "$(cat $root/lan-address)" "192.168.1.41/24" "eth0: LAN address written"
}

test_wifi_lease_with_cable_in_keeps_ethernet_dns() {
  setup
  carrier 1
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  lease wlan0 192.168.1.51 192.168.1.1 "9.9.9.9"
  expect "$(cat $root/resolv.conf)" "nameserver 192.168.1.1" "cable in: Ethernet DNS kept"
  expect "$(cat $root/lan-address)" "192.168.1.41/24" "cable in: Ethernet address kept"
  expect "$(cat $root/dhcp/wlan0/resolv.conf)" "nameserver 9.9.9.9" "cable in: Wi-Fi DNS saved"
}

test_wifi_lease_without_cable_writes_dns() {
  setup
  carrier 0
  lease wlan0 192.168.1.51 192.168.1.1 "192.168.1.1 1.1.1.1"
  expect "$(cat $root/resolv.conf)" "nameserver 192.168.1.1
nameserver 1.1.1.1" "cable out: Wi-Fi DNS written"
  expect "$(cat $root/alpine/etc/resolv.conf)" "$(cat $root/resolv.conf)" "cable out: Alpine copy"
  expect "$(cat $root/lan-address)" "192.168.1.51/24" "cable out: Wi-Fi address written"
}

test_wifi_lease_before_alpine_exists() {
  setup
  rm -rf $root/alpine $root/data/alpine
  carrier 0
  lease wlan0 192.168.1.51 192.168.1.1 "192.168.1.1"
  expect "$(cat $root/resolv.conf)" "nameserver 192.168.1.1" "no Alpine: DNS still written"
  expect "$([ -e $root/data/alpine ] && echo made)" "" "no Alpine: nothing made"
}

test_cable_out_moves_dns_to_wifi() {
  setup
  carrier 1
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  lease wlan0 192.168.1.51 192.168.1.1 "9.9.9.9"
  carrier 0
  wifi_up_run keep_wifi_dns_without_ethernet > /dev/null
  expect "$(cat $root/resolv.conf)" "nameserver 9.9.9.9" "cable out later: Wi-Fi DNS"
  expect "$(cat $root/alpine/etc/resolv.conf)" "$(cat $root/resolv.conf)" "cable out later: Alpine"
}

test_old_lease_without_dns_uses_router() {
  setup
  carrier 0
  mkdir -p $root/dhcp/wlan0
  echo 192.168.1.51/24 > $root/dhcp/wlan0/address
  echo 192.168.1.1 > $root/dhcp/wlan0/router
  : > $root/resolv.conf
  wifi_up_run keep_wifi_dns_without_ethernet > /dev/null
  expect "$(cat $root/resolv.conf)" "nameserver 192.168.1.1" "old script: router as DNS"
}

test_fetch_security_types() {
  setup
  expect "$(fetch_security WPA2-PSK AES secret99)" "wpa2 aes" "WPA2-PSK"
  expect "$(fetch_security WPA-PSK TKIP secret99)" "wpa tkip" "WPA-PSK"
  expect "$(fetch_security WPAPSKWPA2PSK TKIPAES secret99)" "wpa2 both" "mixed WPA and WPA2"
  expect "$(fetch_security NONE '' '')" "open " "open network"
  expect "$(fetch_security '' '' '')" "open " "no mode, no password"
  expect "$(fetch_security '' '' secret99)" "wpa2 " "no mode, with password"
  expect "$(fetch_security WEP '' 12345)" "wep " "WEP"
}

test_join_matches_security() {
  setup
  wifi_conf "ssid=Home\npsk=secret99\nsecurity=wpa\ncipher=tkip\n"
  wifi_up_run join > /dev/null
  expect "$(grep -E 'wsec|wpa_auth| join ' $root/wl.calls | tr '\n' ';')" \
    "-i wlan0 wsec 2;-i wlan0 wpa_auth 4;-i wlan0 join Home imode bss amode wpapsk;" "WPA join"
  setup
  wifi_conf "ssid=Cafe\npsk=\nsecurity=open\ncipher=\n"
  wifi_up_run join > /dev/null
  expect "$(grep -c set_pmk $root/wl.calls)" 0 "open join: no password set"
  expect "$(grep ' join ' $root/wl.calls)" "-i wlan0 join Cafe imode bss amode open" "open join"
  setup
  wifi_conf "ssid=Home\npsk=secret99\n"
  wifi_up_run join > /dev/null
  expect "$(grep -E 'wsec|wpa_auth| join ' $root/wl.calls | tr '\n' ';')" \
    "-i wlan0 wsec 4;-i wlan0 wpa_auth 128;-i wlan0 join Home imode bss amode wpa2psk;" \
    "settings from the TV: WPA2"
  setup
  wifi_conf "ssid=Old\npsk=12345\nsecurity=wep\n"
  expect "$(wifi_up_run join)" "UNSUPPORTED Wi-Fi security wep" "WEP: not joined"
  expect "$(cat $root/wl.calls 2>/dev/null)" "" "WEP: radio untouched"
}

test_password_never_logged() {
  setup
  printf 'ssid=Home\npasswd=TopSecret123\nauthmode=WPA2-PSK\nencrypttype=AES\n' > $root/fetch.ini
  output=$(wifi_up_run import_fetch_settings; wifi_up_run join)
  expect "$(echo "$output" | grep -c TopSecret123)" 0 "password not in the log"
  expect "$(stat -c %a $root/data/wifi.conf)" 600 "settings readable by root only"
}

test_unreadable_settings_are_not_replaced() {
  setup
  printf 'ssid=Old\npasswd=secret99\nauthmode=WPA2-PSK\nencrypttype=AES\n' > $root/fetch.ini
  printf 'ssid=Home\npsk=secret99\nsecurity=wpa2\n' > $root/kept.conf
  printf '#!/bin/sh\necho "ls: $2: Input/output error" >&2\nexit 1\n' > $root/bin/ls
  chmod +x $root/bin/ls
  output=$(wifi_up_run import_fetch_settings)
  expect "$output $(cat $root/data/wifi.conf 2> /dev/null)" " " "unreadable settings: nothing imported"
  rm $root/bin/ls
  mv $root/kept.conf $root/data/wifi.conf
  wifi_up_run "import_fetch_settings; join" > /dev/null
  expect "$(grep -o 'join [A-Za-z]*' $root/wl.calls)" "join Home" "settings read again: own network"
}

test_no_fixed_address_changes_nothing() {
  setup
  carrier 1
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  expect "$(tr '\n' ';' < $root/ip.calls)" "addr add 192.168.1.41/24 dev eth0;route add\
 default via 192.168.1.1 dev eth0 metric 0;" "no fixed address: the same ip commands as before"
  expect "$(cat $root/dhcp/eth0/choice)" automatic "no fixed address: automatic"
}

test_fixed_address_replaces_the_lease() {
  setup
  carrier 1
  fixed eth0=192.168.1.60
  lease eth0 192.168.1.41 192.168.1.1 "9.9.9.9"
  expect_address eth0 192.168.1.60/24 "fixed address"
  expect "$(cat $root/lan-address)" 192.168.1.60/24 "fixed address: LAN address"
  expect "$(cat $root/resolv.conf)" "nameserver 9.9.9.9" "fixed address: DNS from the router"
  expect "$(cat $root/dhcp/eth0/router)" 192.168.1.1 "fixed address: router from the lease"
  expect "$(cat $root/dhcp/eth0/choice)" "fixed 192.168.1.60" "fixed address: noted"
  expect "$(grep -c 192.168.1.41 $root/ip.calls)" 0 "fixed address: lease address never used"
  : > $root/ip.calls
  lease eth0 192.168.1.41 192.168.1.1 "9.9.9.9" renew
  expect "$(grep -c addr $root/ip.calls)" 0 "fixed address: a renewal leaves the address alone"
}

test_fixed_address_outside_the_network() {
  setup
  carrier 1
  fixed eth0=192.168.1.60
  lease eth0 10.0.0.41 10.0.0.1 "10.0.0.1"
  expect_address eth0 10.0.0.41/24 "another network"
  expect "$(cat $root/dhcp/eth0/choice)" "outside 192.168.1.60" "another network: noted"
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  expect_address eth0 192.168.1.60/24 "back in the first network"
}

test_fixed_address_that_is_reserved() {
  local wanted
  for wanted in 192.168.1.0 192.168.1.255 192.168.1.1; do
    setup
    carrier 1
    fixed eth0=$wanted
    lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
    expect_address eth0 192.168.1.41/24 "reserved $wanted"
  done
}

test_fixed_address_follows_the_network_size() {
  expect_size 22 10.0.4.41 10.0.7.200 10.0.7.200
  expect_size 22 10.0.4.41 10.0.8.1 10.0.4.41
  expect_size 22 10.0.4.41 10.0.5.0 10.0.5.0
  expect_size 22 10.0.4.41 10.0.7.255 10.0.4.41
  expect_size 25 192.168.1.41 192.168.1.126 192.168.1.126
  expect_size 25 192.168.1.41 192.168.1.130 192.168.1.41
  expect_size 8 10.0.0.41 10.200.3.4 10.200.3.4
  expect_size 31 10.0.0.41 10.0.0.40 10.0.0.41
}

expect_size() {
  setup
  carrier 1
  fixed eth0=$3
  size=$1
  lease eth0 $2 ${2%.*}.1 "9.9.9.9"
  size=24
  expect_address eth0 $4/$1 "size $1, $3 wanted"
}

test_fixed_address_taken_by_another_device() {
  setup
  carrier 1
  fixed eth0=192.168.1.60
  mkdir -p $root/taken
  echo 192.168.1.60 > $root/taken/eth0
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  expect_address eth0 192.168.1.41/24 "taken"
  expect "$(cat $root/dhcp/eth0/choice)" "taken 192.168.1.60" "taken: noted"
  fixed eth0=192.168.1.61
  reapply eth0
  expect_address eth0 192.168.1.61/24 "another address after a taken one"
}

test_fixed_address_taken_by_the_other_link() {
  setup
  carrier 1
  lease wlan0 192.168.1.60 192.168.1.1 "192.168.1.1"
  fixed eth0=192.168.1.60
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  expect_address eth0 192.168.1.41/24 "address of the Wi-Fi link"
}

test_links_have_their_own_fixed_address() {
  setup
  carrier 1
  fixed "eth0=192.168.1.60\nwlan0=192.168.1.61"
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  lease wlan0 192.168.1.51 192.168.1.1 "192.168.1.1"
  expect_address eth0 192.168.1.60/24 "Ethernet"
  expect_address wlan0 192.168.1.61/24 "Wi-Fi"
  expect "$(cat $root/lan-address)" 192.168.1.60/24 "both fixed: Ethernet is the LAN address"
}

test_trial_wins_and_ends() {
  setup
  carrier 1
  fixed eth0=192.168.1.60
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  mkdir -p $root/trial
  echo 192.168.1.70 > $root/trial/eth0
  reapply eth0
  expect_address eth0 192.168.1.70/24 "trial"
  rm $root/trial/eth0
  reapply eth0
  expect_address eth0 192.168.1.60/24 "after the trial"
  rm $root/fixed.conf
  reapply eth0
  expect_address eth0 192.168.1.41/24 "back to automatic"
}

test_damaged_settings_fall_back() {
  local text
  for text in "eth0=" "eth0=192.168.1" "eth0=192.168.1.600" "eth0=192.168.1.060" 'eth0=$(reboot)' \
    "eth0=1.2.3.4.5" "eth0=*" "garbage" "eth0=192.168..60" "eth0=192.168.1.60 x"; do
    setup
    carrier 1
    fixed "$text"
    lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
    expect_address eth0 192.168.1.41/24 "damaged setting $text"
    expect "$(cat $root/dhcp/eth0/choice)" automatic "damaged setting $text: automatic"
  done
}

test_address_that_cannot_be_added_falls_back() {
  setup
  carrier 1
  printf '#!/bin/sh\necho "$*" >> %s/ip.calls\ncase "$*" in *"addr add 192.168.1.60"*) exit 2 ;; esac\n' \
    $root > $root/bin/ip
  fixed eth0=192.168.1.60
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  expect_address eth0 192.168.1.41/24 "address refused by ip"
  expect "$(cat $root/dhcp/eth0/choice)" "failed 192.168.1.60" "address refused by ip: noted"
}

test_reapply_after_an_older_script() {
  setup
  carrier 1
  mkdir -p $root/dhcp/eth0
  echo 192.168.1.41/24 > $root/dhcp/eth0/address
  echo 192.168.1.1 > $root/dhcp/eth0/router
  printf 'nameserver 9.9.9.9\nnameserver 8.8.8.8\nsearch lan\n' > $root/dhcp/eth0/resolv.conf
  cp $root/dhcp/eth0/resolv.conf $root/before
  fixed eth0=192.168.1.60
  reapply eth0
  expect_address eth0 192.168.1.60/24 "state of the older script"
  expect "$(cat $root/resolv.conf)" "$(cat $root/before)" "state of the older script: DNS kept"
  setup
  reapply eth0
  expect "$(cat $root/ip.calls 2>/dev/null)" "" "reapply with no lease does nothing"
}

test_self_check() {
  setup
  expect "$(sh $dhcp_script self-check)" "udhcpc.script ok" "self-check"
  expect "$(ls $root/dhcp)" "" "self-check: nothing made"
}

test_cable_out_and_in_with_a_fixed_address() {
  setup
  carrier 1
  fixed eth0=192.168.1.60
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  carrier 0
  wifi_up_run release_ethernet
  expect "$(grep -c 'addr del 192.168.1.60/24 dev eth0' $root/ip.calls)" 1 "cable out: address gone"
  carrier 1
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1" renew
  expect_address eth0 192.168.1.60/24 "cable in"
}

test_requested_address() {
  local starter part text
  setup
  sed -n '/^requested_address() {/,/^}/p' $wifi_up > $root/wanted.part
  for starter in $repo/boot-hook/boot.sh $repo/freetvboxd/start-freetvboxd.sh $wifi_up; do
    part=$root/$(basename $starter).part
    sed -n '/^requested_address() {/,/^}/p' $starter > $part
    cmp -s $part $root/wanted.part
    expect $? 0 "$(basename $starter): the same requested_address"
    expect "$(grep -c 'requested_address [ew]' $starter)" "$(grep -c 'udhcpc -i' $starter)" \
      "$(basename $starter): udhcpc asks for it"
  done
  fixed "eth0=192.168.1.60\nwlan0=192.168.1.61"
  expect "$(. $root/wanted.part; requested_address eth0)" "-r 192.168.1.60" "Ethernet asks"
  expect "$(. $root/wanted.part; requested_address wlan0)" "-r 192.168.1.61" "Wi-Fi asks"
  for text in "eth0=" "eth0=1.2.3.4.5" "eth0=1.2.3" "eth0=999.1.1.1" "eth0=1.2.3.4 -q" "eth0=1..2.3"; do
    fixed "$text"
    expect "$(. $root/wanted.part; requested_address eth0)" "" "damaged setting $text: not asked for"
  done
  rm $root/fixed.conf
  expect "$(. $root/wanted.part; requested_address eth0)" "" "no setting: not asked for"
}

test_join_waits_for_the_driver_load() {
  driver_setup 00:90:4c:d4:00:00
  : > $root/data/wifi.attempt
  at 106 "mv $root/data/wifi.attempt $root/data/wifi.enabled"
  watch_until 112
  expect "$(sort -u $root/wl.loads)" finished "load running: Wi-Fi left alone"
  expect "$(joins)" 1 "load finished: joins"
}

test_join_with_a_finished_load_does_not_wait() {
  driver_setup 00:90:4c:12:34:56
  : > $root/data/wifi.enabled
  watch_until 101
  expect "$(joins)" 1 "real address with the start of the placeholder: joins at once"
}

test_join_after_a_load_that_never_finishes() {
  driver_setup 00:90:4c:d4:00:00
  : > $root/data/wifi.attempt
  watch_until 119
  expect "$(joins)" 0 "load never finishes: no join for 20 s"
  watch_until 125
  expect "$(joins)" 1 "load never finishes: joins after the wait"
}

test_cable_is_watched_without_wlan0() {
  driver_setup 00:90:4c:d4:00:00
  rm -r $root/wlan0
  : > $root/data/wifi.enabled
  carrier 1
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  at 400 "echo 0 > $root/carrier"
  at 410 "echo 1 > $root/carrier"
  watch_until 420 5
  expect "$(grep -c 'NO wlan0 after 120 s' $root/out)" 1 "no wlan0: noted once"
  expect "$(grep -c 'ETHERNET disconnected' $root/out)" 1 "no wlan0: cable out is seen"
  expect "$(grep -c 'ETHERNET connected' $root/out)" 2 "no wlan0: cable in is seen"
  expect "$(joins)" 0 "no wlan0: no join"
}

test_wlan0_that_comes_late_joins() {
  driver_setup bc:14:ef:00:00:01
  mv $root/wlan0 $root/later
  : > $root/data/wifi.enabled
  at 400 "mv $root/later $root/wlan0"
  watch_until 410 5
  expect "$(joins)" 1 "wlan0 after 300 s: joins"
}

test_cable_is_watched_without_wifi_settings() {
  driver_setup bc:14:ef:00:00:01
  rm $root/data/wifi.conf
  : > $root/data/wifi.enabled
  carrier 1
  watch_until 130 5
  expect "$(grep -c 'NO Wi-Fi settings yet' $root/out)" 1 "no settings: noted once"
  expect "$(grep -c 'ETHERNET connected' $root/out)" 1 "no settings: cable seen"
  wifi_conf "ssid=Home\npsk=secret99\nsecurity=wpa2\ncipher=\n"
  watch_until 135
  expect "$(joins)" 1 "settings saved: joins"
}

test_port_without_an_address_restarts_with_growing_gaps() {
  driver_setup bc:14:ef:00:00:01
  carrier 1
  watch_until 219
  expect "$(port_restarts)" 0 "no address for 119 s: left alone"
  watch_until 500 5
  expect "$(port_restarts)" 2 "no address: down and up after 120 s and 240 s more"
  expect "$(grep -A1 'eth0 down' $root/ip.calls | sed -n 2p)" "link set eth0 up" "port comes up again"
  expect "$(grep -c 'ETHERNET connected' $root/out)" 3 "DHCP asks again after each"
  watch_until 9400 20
  expect "$(port_restarts)" 8 "no address: at most every 30 minutes later on"
}

test_port_with_an_address_is_left_alone() {
  driver_setup bc:14:ef:00:00:01
  carrier 1
  lease eth0 192.168.1.41 192.168.1.1 "192.168.1.1"
  watch_until 2000 10
  expect "$(port_restarts)" 0 "with an address: left alone"
}

test_new_address_starts_the_gaps_again() {
  driver_setup bc:14:ef:00:00:01
  carrier 1
  at 300 "mkdir -p $root/dhcp/eth0; echo 192.168.1.41/24 > $root/dhcp/eth0/address"
  at 320 "rm $root/dhcp/eth0/address"
  watch_until 445 5
  expect "$(port_restarts)" 2 "address lost later: 120 s again, not 240 s"
}

test_port_is_left_alone_while_a_computer_uses_the_fallback_address() {
  driver_setup bc:14:ef:00:00:01
  carrier 1
  echo '   1: A252FEA9:0017 0100FEA9:C001 01 00000000:00000000' > $root/tcp
  watch_until 400 5
  expect "$(port_restarts)" 0 "telnet on the fallback address: left alone"
  echo '   1: 0000000000000000FFFF0000A252FEA9:0016 0000000000000000FFFF00000100FEA9:C001 01 0' > $root/tcp
  watch_until 400 5
  expect "$(port_restarts)" 0 "SSH on the fallback address: left alone"
  echo '   1: A252FEA9:0017 00000000:0000 0A 00000000:00000000' > $root/tcp
  watch_until 400 5
  expect "$(port_restarts)" 1 "only a listener on the fallback address: restarts the port"
}

test_port_with_no_cable_is_left_alone_on_wifi() {
  driver_setup bc:14:ef:00:00:01
  carrier 0
  lease wlan0 192.168.1.51 192.168.1.1 "192.168.1.1"
  watch_until 2000 10
  expect "$(port_restarts)" 0 "Wi-Fi only: Ethernet port left alone"
}

test_port_with_no_cable_and_no_wifi_is_left_alone() {
  driver_setup bc:14:ef:00:00:01
  carrier 0
  watch_until 9400 20
  expect "$(port_restarts)" 0 "no cable and no Wi-Fi: Ethernet port left alone"
  expect "$(ethernet_clients)" 0 "no cable and no Wi-Fi: no DHCP client started"
}

test_cable_that_comes_back_gets_an_address() {
  driver_setup bc:14:ef:00:00:01
  carrier 0
  sh -c "trap 'echo told > $root/told; exit' USR1; while :; do /bin/sleep 0.1; done" &
  echo $! > $root/ethernet.pid
  at 5000 "echo 1 > $root/carrier"
  watch_until 5100 5
  expect "$(grep -c 'ETHERNET connected' $root/out)" 1 "cable back: seen"
  /bin/sleep 0.3
  expect "$(cat $root/told 2>/dev/null)" told "cable back: the DHCP client asks again"
  kill $! 2>/dev/null
  expect "$(port_restarts)" 0 "cable back: the port gets 120 s first"
  carrier 0
  watch_until 5125 5
  expect "$(port_restarts)" 1 "cable back with no address: down and up after 120 s"
  expect "$(ethernet_clients)" 1 "cable back with no address: a dead DHCP client starts again"
}

test_port_that_is_down_comes_up() {
  driver_setup bc:14:ef:00:00:01
  rm -f $root/carrier
  watch_until 240 5
  expect "$(grep -c '^link set eth0 up' $root/ip.calls)" 1 "a port that is down: comes up"
}

test_first_cable_on_a_wifi_box_gets_the_full_wait() {
  driver_setup bc:14:ef:00:00:01
  carrier 0
  at 110 "mkdir -p $root/dhcp/wlan0; echo 192.168.1.51/24 > $root/dhcp/wlan0/address"
  at 5000 "echo 1 > $root/carrier"
  watch_until 5110 5
  expect "$(port_restarts)" 0 "first cable on a Wi-Fi box: left alone for 120 s"
  rm $root/dhcp/wlan0/address
  carrier 0
  watch_until 5135 5
  expect "$(port_restarts)" 1 "first cable with no address: down and up after 120 s"
}

test_port_waits_after_a_computer_stops_using_the_fallback_address() {
  driver_setup bc:14:ef:00:00:01
  carrier 1
  at 1000 ": > $root/tcp"
  fallback_connection
  watch_until 1110 5
  expect "$(port_restarts)" 0 "SSH closed: left alone for 120 s"
  fallback_connection
  watch_until 1135 5
  expect "$(port_restarts)" 1 "SSH closed: down and up after 120 s"
}

test_port_restart_starts_a_dead_dhcp_client() {
  driver_setup bc:14:ef:00:00:01
  carrier 1
  watch_until 240 5
  expect "$(ethernet_clients)" 1 "no DHCP client: started with the port"
  echo 4242 > $root/ethernet.pid
  mkdir -p $root/proc/4242
  echo sleep > $root/proc/4242/cmdline
  : > $root/clients
  watch_until 240 5
  expect "$(ethernet_clients)" 1 "pid now of another program: a client is started"
}

test_port_restart_keeps_a_running_dhcp_client() {
  driver_setup bc:14:ef:00:00:01
  carrier 1
  echo 4242 > $root/ethernet.pid
  mkdir -p $root/proc/4242
  echo udhcpc > $root/proc/4242/cmdline
  watch_until 240 5
  expect "$(port_restarts)" 1 "running DHCP client: the port still goes down and up"
  expect "$(ethernet_clients)" 0 "running DHCP client: no second one"
}

fallback_connection() {
  echo '   1: A252FEA9:0016 0100FEA9:C001 01 00000000:00000000' > $root/tcp
}

ethernet_clients() {
  /bin/sleep 0.3
  grep -c -- '-i eth0' $root/clients
}

driver_setup() {
  setup
  mkdir $root/wlan0 $root/at
  echo $1 > $root/wlan0/address
  : > $root/tcp
  : > $root/ip.calls
  : > $root/clients
  printf '#!/bin/sh\necho "$*" >> %s/clients\n' $root > $root/bin/udhcpc
  chmod +x $root/bin/udhcpc
  export FREETVBOX_ETHERNET_PID=$root/ethernet.pid FREETVBOX_PROC=$root/proc
  export FREETVBOX_WLAN0=$root/wlan0 FREETVBOX_UPTIME=$root/uptime FREETVBOX_TCP=$root/tcp
  wifi_conf "ssid=Home\npsk=secret99\nsecurity=wpa2\ncipher=\n"
  printf '#!/bin/sh\nexit 0\n' > $root/bin/sleep
  printf '[ -f %s/data/wifi.attempt ] && load=running || load=finished\necho $load >> %s/wl.loads\n' \
    $root $root >> $root/bin/wl
  printf 'case "$*" in *bssid) echo 11:22:33:44:55:66 ;; esac\n' >> $root/bin/wl
  chmod +x $root/bin/sleep
}

at() { echo "$2" > $root/at/$1; }

watch_until() {
  echo "100.00 50.00" > $root/uptime
  : > $root/ip.calls
  : > $root/wl.calls
  wifi_up_run "start_dhcp() { :; }; answer_arp_per_interface() { :; }; pass=100
    pause_between_checks() {
      pass=\$((pass + ${2:-1}))
      [ \$pass -lt $1 ] || exit 0
      echo \$pass.00 1 > $root/uptime
      [ ! -f $root/at/\$pass ] || . $root/at/\$pass
    }
    main" > $root/out 2>&1
}

joins() { grep -c ' join ' $root/wl.calls; }
port_restarts() { grep -c '^link set eth0 down' $root/ip.calls; }

setup() {
  setup
  mkdir $root/wlan0
  echo $1 > $root/wlan0/address
  export FREETVBOX_WLAN0=$root/wlan0
  wifi_conf "ssid=Home\npsk=secret99\nsecurity=wpa2\ncipher=\n"
  printf '#!/bin/sh\necho "$1" >> %s/sleeps\n' $root > $root/bin/sleep
  printf '[ -f %s/data/wifi.attempt ] && load=running || load=finished\necho $load >> %s/wl.loads\n' \
    $root $root >> $root/bin/wl
  chmod +x $root/bin/sleep
}

load_finishes_after() {
  printf '[ $(wc -l < %s/sleeps) -lt %s ] || rm -f %s/data/wifi.attempt\n' $root $1 $root \
    >> $root/bin/sleep
}

join_at_start() {
  wifi_up_run "start_dhcp() { :; }; watch_links() { :; }; answer_arp_per_interface() { :; }; main"
}

joins() { cat $root/wl.calls 2>/dev/null | grep -c ' join ' || :; }

setup() {
  root=$(mktemp -d)
  mkdir -p $root/bin $root/data/alpine/etc $root/dhcp
  ln -s $root/data/alpine $root/alpine
  printf '#!/bin/sh\necho "$*" >> %s/ip.calls\n' $root > $root/bin/ip
  printf '#!/bin/sh\necho "$*" >> %s/wl.calls\n' $root > $root/bin/wl
  chmod +x $root/bin/ip $root/bin/wl
  export PATH=$root/bin:$PATH
  export FREETVBOX_DHCP_ROOT=$root/dhcp FREETVBOX_RESOLV=$root/resolv.conf
  export FREETVBOX_ALPINE_RESOLV=$root/data/alpine/etc/resolv.conf
  export FREETVBOX_LAN_ADDRESS=$root/lan-address FREETVBOX_ETH0_CARRIER=$root/carrier
  export FREETVBOX_DHCP_LOG=$root/dhcp.log FREETVBOX_DATA=$root/data
  export FREETVBOX_FIXED_CONF=$root/fixed.conf FREETVBOX_FIXED_TRIAL=$root/trial
  export FREETVBOX_FIXED_TAKEN=$root/taken
  export FREETVBOX_FETCH_WIFI=$root/fetch.ini FREETVBOX_WL=$root/bin/wl
}

carrier() { echo $1 > $root/carrier; }

lease() {
  interface=$1 ip=$2 router=$3 dns=$4 domain= mask=${size:-24} sh $dhcp_script ${5:-bound}
}

reapply() { interface=$1 sh $dhcp_script reapply; }

fixed() { printf "$1\n" > $root/fixed.conf; }

expect_address() { expect "$(cat $root/dhcp/$1/address)" $2 "$3"; }

wifi_conf() { printf "$1" > $root/data/wifi.conf; }

wifi_up_run() {
  WIFI_UP_FUNCTIONS_ONLY=1 sh -c ". $wifi_up; log() { echo \"\$*\"; }; $1"
}

fetch_security() {
  WIFI_UP_FUNCTIONS_ONLY=1 sh -c ". $wifi_up; echo \"\$(security_of '$1' '$3') \$(cipher_of '$2')\""
}

expect() {
  [ "$1" = "$2" ] && return 0
  failures=$((failures + 1))
  echo "FAIL $3: got \"$1\", wanted \"$2\""
}

main "$@"
