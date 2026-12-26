#!/bin/sh
set -u
repo=$(cd "$(dirname "$0")/../.." && pwd)
failures=0

main() {
  test_late_disk_after_screen_reboots_cleanly
  test_late_disk_at_the_limit_starts_in_the_same_boot
  test_disk_too_late_at_the_limit_stays_on_screen
  test_screen_shows_at_once_below_the_limit
  test_late_disk_without_screen_continues
  test_missing_disk_reboots_up_to_the_limit
  test_missing_disk_stays_on_screen_at_the_limit
  test_mounted_disk_clears_the_count
  [ $failures = 0 ] || { echo "disk_retry_test: $failures failures"; exit 1; }
  echo "disk_retry_test: all passed"
}

test_late_disk_after_screen_reboots_cleanly() {
  setup
  screen works
  mount_after 2
  echo 1 > $home/disk-reboots
  boot
  expect "$(cat $root/reboots 2>/dev/null)" \
    "disk mounted after the disk screen opened NEXUS; disk reboot 2 of 3" \
    "late disk with screen: counted clean reboot"
  expect "$(cat $home/disk-reboots)" 2 "late disk with screen: count kept"
}

test_late_disk_at_the_limit_starts_in_the_same_boot() {
  setup
  screen works
  mount_after 4
  echo 3 > $home/disk-reboots
  boot
  expect "$(cat $root/result 2>/dev/null)" "returned 0" "late disk at the limit: boot continues"
  expect "$(cat $root/reboots 2>/dev/null)" "" "late disk at the limit: no reboot"
  expect "$(cat $root/screens)" 0 "late disk at the limit: no screen"
  expect "$(test -f $home/disk-reboots && echo kept)" "" "late disk at the limit: count cleared"
}

test_disk_too_late_at_the_limit_stays_on_screen() {
  setup
  screen works
  mount_after 5
  echo 3 > $home/disk-reboots
  boot
  expect "$(cat $root/screens)" 1 "disk too late at the limit: one screen"
  expect "$(cat $root/reboots 2>/dev/null)" "" "disk too late at the limit: no reboot"
  expect "$(cat $root/result 2>/dev/null)" "" "disk too late at the limit: no start after the screen"
  expect "$(grep -c 'disk screen stays' $root/out)" 1 "disk too late at the limit: screen stays"
}

test_screen_shows_at_once_below_the_limit() {
  for count in 0 1 2 damaged; do
    setup
    screen works
    mount_after 1
    echo $count > $home/disk-reboots
    boot
    expect "$(cat $root/screens)" 1 "count $count: one screen"
    expect "$(cat $root/tries-at-screen)" 0 "count $count: screen before the first try"
  done
}

test_late_disk_without_screen_continues() {
  setup
  screen missing
  mount_after 3
  echo 2 > $home/disk-reboots
  boot
  expect "$(cat $root/reboots 2>/dev/null)" "" "late disk without screen: no reboot"
  expect "$(cat $root/result)" "returned 0" "late disk without screen: boot continues"
  expect "$(test -f $home/disk-reboots && echo kept)" "" "late disk without screen: count cleared"
}

test_missing_disk_reboots_up_to_the_limit() {
  setup
  screen works
  mount_after never
  echo 1 > $home/disk-reboots
  boot
  expect "$(cat $root/tries)" 20 "missing disk: 20 tries in 10 minutes"
  expect "$(cat $root/reboots 2>/dev/null)" "mount failed; disk reboot 2 of 3" "missing disk: clean reboot"
  expect "$(cat $home/disk-reboots)" 2 "missing disk: count kept"
}

test_missing_disk_stays_on_screen_at_the_limit() {
  setup
  screen works
  mount_after never
  echo 3 > $home/disk-reboots
  boot
  expect "$(cat $root/reboots 2>/dev/null)" "" "limit: no reboot"
  expect "$(grep -c 'disk screen stays' $root/out)" 1 "limit: screen stays"
  expect "$(cat $root/screens)" 1 "limit: one screen"
  expect "$(cat $root/tries-at-screen)" 4 "limit: screen after 2 minutes"
  expect "$(cat $root/tries)" 24 "limit: 10 more minutes behind the screen"
}

test_mounted_disk_clears_the_count() {
  setup
  echo 2 > $home/disk-reboots
  (load; forget_disk_reboots)
  expect "$(test -f $home/disk-reboots && echo kept)" "" "good mount: count cleared"
}

setup() {
  root=$(mktemp -d)
  home=$root/home
  mkdir -p $home
  echo 0 > $root/tries
  echo 0 > $root/screens
}

load() {
  eval "$(sed -n '/^disk_reboots=/,/^disk_screen_shown=/p' $repo/boot-hook/boot.sh)"
  local name code
  for name in retry_disk mount_late_disk disk_came_back disk_reboots_done reboot_for_disk \
    forget_disk_reboots; do
    code=$(sed -n "/^$name() [{]/,/^[}]/p" $repo/boot-hook/boot.sh)
    eval "$code"
  done
  disk_reboots=$home/disk-reboots
  sleep() { :; }
  sync() { :; }
  uptime_seconds() { echo 100; }
  show_disk_screen() {
    [ "$(cat $root/screen)" = works ] || return 0
    disk_screen_shown=1
    echo $(($(cat $root/screens) + 1)) > $root/screens
    cat $root/tries > $root/tries-at-screen
  }
  sata_present() { return 0; }
  mount_data() {
    local tries=$(($(cat $root/tries) + 1))
    echo $tries > $root/tries
    [ "$(cat $root/mount-after)" = never ] && return 1
    [ $tries -ge "$(cat $root/mount-after)" ]
  }
  clean_reboot() { echo "$1" > $root/reboots; }
  stop() { echo "STOP: $1"; exit 3; }
}

boot() {
  (load; retry_disk "mount failed"; echo "returned $?" > $root/result) > $root/out 2>&1
}

screen() { echo $1 > $root/screen; }
mount_after() { echo $1 > $root/mount-after; }

expect() {
  [ "$1" = "$2" ] && return 0
  failures=$((failures + 1))
  echo "FAIL $3: got '$1', want '$2'"
}

main
