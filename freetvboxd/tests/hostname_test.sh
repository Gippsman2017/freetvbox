#!/bin/sh
set -u
repo=$(cd "$(dirname "$0")/../.." && pwd)
failures=0

main() {
  eval "$(sed -n '/^box_hostname() {/,/^}/p' $repo/boot-hook/boot.sh)"
  expect "$(box_hostname 00:11:22:33:1a:2b)" "freetvbox-1a2b" "the last 4 hex digits of the MAC"
  expect "$(box_hostname 00:11:22:33:1A:2B)" "freetvbox-1a2b" "upper case becomes lower case"
  expect "$(box_hostname 00:00:00:00:00:01)" "freetvbox-0001" "leading zeros are kept"
  expect "$(box_hostname nonsense)" "freetvbox" "a MAC with no hex ending gives freetvbox"
  expect "$(box_hostname a2)" "freetvbox" "a short MAC gives freetvbox"
  check_dhcp_uses_hostname
  check_same_name_in_start_script
  check_old_name_is_replaced
  check_right_name_is_kept
  [ $failures = 0 ] || { echo "hostname_test: $failures failures"; exit 1; }
  echo "hostname_test: all passed"
}

check_dhcp_uses_hostname() {
  grep -q 'hostname "$(box_hostname)"' $repo/boot-hook/boot.sh ||
    fail "the boot hook sets the hostname from the MAC"
  grep -q -- '-x "hostname:$(hostname)"' $repo/boot-hook/boot.sh ||
    fail "Ethernet DHCP sends the box hostname"
  grep -q -- '-x "hostname:$(hostname)"' $repo/freetvboxd/wifi-up.sh ||
    fail "Wi-Fi DHCP sends the box hostname"
  grep -q 'hostname > $root/etc/hostname' $repo/alpine/start-alpine.sh ||
    fail "Alpine gets the box hostname at each boot"
  ! grep -q 'hostname:freetvbox' $repo/boot-hook/boot.sh $repo/freetvboxd/wifi-up.sh ||
    fail "no DHCP client sends the fixed name freetvbox"
}

check_same_name_in_start_script() {
  local boot=$(sed -n '/^box_hostname() {/,/^}/p' $repo/boot-hook/boot.sh)
  local start=$(sed -n '/^box_hostname() {/,/^}/p' $repo/freetvboxd/start-freetvboxd.sh)
  [ -n "$start" ] && [ "$boot" = "$start" ] ||
    fail "start-freetvboxd.sh works out the name the same way as the boot hook"
}

load_start_script_functions() {
  eval "$(sed -n '/^box_hostname() {/,/^use_box_hostname$/p' \
    $repo/freetvboxd/start-freetvboxd.sh | sed '$d')"
  ethernet_dhcp_pid=$work/udhcpc.pid
  ethernet_dhcp_log=$work/dhcp.log
}

stub_box() {
  work=$(mktemp -d)
  kernel_name=$1
  : > $work/udhcpc.calls
  hostname() {
    [ $# = 0 ] && { echo "$kernel_name"; return 0; }
    kernel_name=$1
  }
  cat() {
    [ "$1" = /sys/class/net/eth0/address ] && { echo 00:11:22:33:1a:2b; return 0; }
    command cat "$@"
  }
  udhcpc() { echo "$*" >> $work/udhcpc.calls; }
  sleep 30 &
  old_dhcp=$!
  echo $old_dhcp > $work/udhcpc.pid
}

check_old_name_is_replaced() {
  stub_box freetvbox
  load_start_script_functions
  use_box_hostname > /dev/null
  wait 2> /dev/null
  expect "$kernel_name" "freetvbox-1a2b" "OTA: an old kernel name becomes freetvbox-<mac4>"
  kill -0 $old_dhcp 2> /dev/null && fail "OTA: the old Ethernet DHCP client stops"
  grep -q -- '-x hostname:freetvbox-1a2b' $work/udhcpc.calls ||
    fail "OTA: Ethernet DHCP starts again with the new name"
  unset -f hostname cat udhcpc
}

check_right_name_is_kept() {
  stub_box freetvbox-1a2b
  load_start_script_functions
  use_box_hostname > /dev/null
  kill -0 $old_dhcp 2> /dev/null || fail "right name: the Ethernet DHCP client keeps running"
  [ -s $work/udhcpc.calls ] && fail "right name: no second DHCP client starts"
  kill $old_dhcp 2> /dev/null
  unset -f hostname cat udhcpc
}

expect() {
  [ "$1" = "$2" ] && return 0
  fail "$3: got '$1', wanted '$2'"
}

fail() {
  echo "FAIL $1"
  failures=$((failures + 1))
}

main
