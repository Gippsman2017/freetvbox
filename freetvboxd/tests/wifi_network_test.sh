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
  export FREETVBOX_FETCH_WIFI=$root/fetch.ini FREETVBOX_WL=$root/bin/wl
}

carrier() { echo $1 > $root/carrier; }

lease() {
  interface=$1 ip=$2 router=$3 dns=$4 domain= mask=24 sh $dhcp_script bound
}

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
