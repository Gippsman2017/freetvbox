#!/bin/sh
set -u
repo=$(cd "$(dirname "$0")/../.." && pwd)
failures=0
now=1798500000

main() {
  test_install_and_remove_leave_nothing
  test_install_keeps_updates_that_were_off
  test_install_needs_freetvboxd
  test_install_waits_for_an_update_trial
  test_remove_without_freetvboxd_says_so
  test_remove_keeps_a_newer_wifi_script
  test_remove_keeps_wifi_off
  test_seen_box_is_left_alone
  test_unseen_box_restarts
  test_unseen_box_restarts_without_freetvboxd
  test_recording_is_never_cut
  test_due_recording_is_never_cut
  test_later_and_finished_recordings_do_not_hold_the_restart
  test_silent_recorder
  test_guard_stops_after_three_restarts
  test_ethernet_stays_away_for_one_start
  [ $failures = 0 ] || { echo "network_guard_test: $failures failures"; exit 1; }
  echo "network_guard_test: all passed"
}

test_install_and_remove_leave_nothing() {
  setup
  : > $root/data/wifi.enabled
  before=$(files)
  expect "$(box_test install)" INSTALLED "install"
  expect "$(cat $root/auto)" false "install: automatic updates off"
  expect "$(sed -n 2p $root/data/wifi-up.sh | grep -c 'network-box-test.sh guard')" 1 "install: guard added"
  expect "$(box_test install)" "already installed" "install twice"
  box_test next-start-without-wifi
  box_test next-start-without-late-wifi
  box_test next-start-without-ethernet
  : > $root/data/network.last-restart
  expect "$(box_test remove)" REMOVED "remove"
  expect "$(cat $root/auto)" true "remove: automatic updates on again"
  expect "$(cat $root/data/wifi-up.sh)" "$(printf '#!/bin/sh\necho original')" "remove: script put back"
  expect "$(files)" "$(echo "$before" | grep -v network-box-test.sh)" "remove: nothing left"
}

test_install_keeps_updates_that_were_off() {
  setup
  echo false > $root/auto
  box_test install > /dev/null
  box_test remove > /dev/null
  expect "$(cat $root/auto)" false "updates that were off stay off"
}

test_install_needs_freetvboxd() {
  setup
  : > $root/silent
  before=$(files)
  box_test install > /dev/null
  expect $? 1 "install without freetvboxd: refused"
  expect "$(files)" "$before" "install without freetvboxd: nothing changed"
}

test_install_waits_for_an_update_trial() {
  setup
  mkdir -p $root/home/update
  : > $root/home/update/trial
  box_test install > /dev/null
  expect $? 1 "install during an update trial: refused"
}

test_remove_without_freetvboxd_says_so() {
  setup
  box_test install > /dev/null
  : > $root/silent
  box_test remove > $root/answer
  expect $? 1 "remove without freetvboxd: fails"
  expect "$(cut -d: -f1 $root/answer)" "NOT REMOVED" "remove without freetvboxd: says so"
  rm $root/silent
  expect "$(box_test remove)" REMOVED "remove again"
  expect "$(cat $root/auto)" true "remove again: automatic updates on"
}

test_remove_keeps_a_newer_wifi_script() {
  setup
  box_test install > /dev/null
  echo newer > $root/data/wifi-up.sh
  box_test remove > /dev/null
  expect "$(cat $root/data/wifi-up.sh)" newer "remove after an update: the new script stays"
}

test_remove_keeps_wifi_off() {
  setup
  box_test install > /dev/null
  box_test remove > /dev/null
  expect "$(ls $root/data | grep -c wifi.enabled)" 0 "Wi-Fi that was off stays off"
}

test_seen_box_is_left_alone() {
  setup
  box_test seen
  box_test guard
  expect "$(restarts)" 0 "seen: no restart"
}

test_unseen_box_restarts() {
  setup
  mkdir $root/data/network-box-test
  : > $root/data/wifi.attempt
  : > $root/data/wifi.retried
  box_test guard
  expect "$(cat $root/updates)" "clean-reboot network-box-test now" "unseen: one clean restart"
  expect "$(ls $root/data | grep '^wifi\.')" wifi.enabled "unseen: Wi-Fi loads at the next start"
  expect $(($(cut -d. -f1 $root/uptime) >= 1000)) 1 "unseen: after 15 minutes"
}

test_unseen_box_restarts_without_freetvboxd() {
  setup
  mkdir $root/data/network-box-test
  : > $root/silent
  box_test guard
  expect "$(restarts)" 1 "freetvboxd silent: the guard still restarts the box"
}

test_recording_is_never_cut() {
  setup
  mkdir $root/data/network-box-test
  upcoming recording $((now - 7200)) $((now + 7200))
  at 5000 "echo '{\"entries\":[]}' > $root/upcoming"
  box_test guard
  expect "$(restarts)" 1 "recording: the restart comes later"
  expect $(($(cut -d. -f1 $root/uptime) >= 5000)) 1 "recording: not before it ends"
}

test_due_recording_is_never_cut() {
  setup
  mkdir $root/data/network-box-test
  upcoming scheduled $((now + 1700)) $((now + 5000))
  at 3000 ": > $root/seen"
  box_test guard
  expect "$(restarts)" 0 "recording due in 30 minutes: no restart"
}

test_later_and_finished_recordings_do_not_hold_the_restart() {
  setup
  mkdir $root/data/network-box-test
  printf '{"entries":[{"start_real":%s,"title":{"eng":"a"},"stop_real":%s,"sched_status":"scheduled"},{"start_real":%s,"stop_real":%s,"sched_status":"scheduled"}]}' \
    $((now - 9000)) $((now - 5000)) $((now + 1900)) $((now + 5000)) > $root/upcoming
  box_test guard
  expect "$(restarts)" 1 "later recording: restarts now"
}

test_silent_recorder() {
  setup
  mkdir $root/data/network-box-test
  rm $root/upcoming
  : > $root/recorder-runs
  at 4000 "rm $root/recorder-runs"
  box_test guard
  expect "$(restarts)" 1 "recorder gone: restarts"
  expect $(($(cut -d. -f1 $root/uptime) >= 4000)) 1 "recorder runs but is silent: waits"
}

test_guard_stops_after_three_restarts() {
  setup
  mkdir $root/data/network-box-test
  for _ in 1 2 3 4 5; do box_test guard; done
  expect "$(restarts)" 3 "three restarts at most"
  box_test seen
  rm $root/seen
  box_test guard
  expect "$(restarts)" 4 "seen: counts from the start again"
}

test_ethernet_stays_away_for_one_start() {
  setup
  mkdir -p $root/data/network-box-test $root/dhcp/eth0
  box_test next-start-without-ethernet
  at 300 "echo 1.2.3.4/24 > $root/dhcp/eth0/address"
  at 600 ": > $root/seen"
  box_test guard
  expect "$(ls $root/dhcp/eth0)" "" "Ethernet away: a later address goes too"
  expect "$(cat $root/ip.calls)" "addr del 1.2.3.4/24 dev eth0" "Ethernet away: address removed once"
  expect "$(cat $root/standby.asked)" 1 "Ethernet away: standby asked once"
  rm $root/seen
  echo 1.2.3.4/24 > $root/dhcp/eth0/address
  at 900 ": > $root/seen"
  box_test guard
  expect "$(cat $root/dhcp/eth0/address)" 1.2.3.4/24 "the start after: Ethernet left alone"
}

setup() {
  root=$(mktemp -d)
  mkdir -p $root/data $root/home $root/bin $root/dhcp $root/at
  cp $repo/tools/network-box-test.sh $root/data/network-box-test.sh
  printf '#!/bin/sh\necho original\n' > $root/data/wifi-up.sh
  echo true > $root/auto
  echo '{"entries":[]}' > $root/upcoming
  : > $root/updates
  : > $root/ip.calls
  echo "echo \"\$*\" >> $root/updates" > $root/home/update.sh
  stub ip "echo \"\$*\" >> $root/ip.calls"
  stub pidof "[ -f $root/recorder-runs ]"
  stub date "echo $now"
  stub sync ":"
  stub sleep "passed=\$((\$(cut -d. -f1 $root/uptime) + \$1)); echo \$passed.00 > $root/uptime
for hook in \$(ls $root/at); do [ \$hook -gt \$passed ] || { . $root/at/\$hook; rm $root/at/\$hook; }; done"
  stub wget "case \"\$*\" in
  *9981*) cat $root/upcoming 2> /dev/null ;;
  *standby*) [ ! -f $root/silent ] && echo 1 >> $root/standby.asked ;;
esac"
  stub curl "[ ! -f $root/silent ] || exit 7
case \"\$*\" in *PATCH*true*) echo true > $root/auto ;; *PATCH*false*) echo false > $root/auto ;; esac
printf '{\"clock\":24,\"auto_update\": %s}\n' \"\$(cat $root/auto)\""
}

stub() {
  printf '#!/bin/sh\n%s\n' "$2" > $root/bin/$1
  chmod +x $root/bin/$1
}

at() { echo "$2" > $root/at/$1; }

upcoming() {
  printf '{"entries":[{"sched_status":"%s","start_real":%s,"stop_real":%s}]}' $1 $2 $3 > $root/upcoming
}

box_test() {
  [ "$1" != guard ] || echo 100.00 > $root/uptime
  PATH=$root/bin:$PATH FREETVBOX_DATA=$root/data FREETVBOX_HOME=$root/home \
    FREETVBOX_CURL=$root/bin/curl FREETVBOX_TEST_SEEN=$root/seen \
    FREETVBOX_ETHERNET_PID=$root/ethernet.pid FREETVBOX_DHCP_ROOT=$root/dhcp \
    FREETVBOX_UPTIME=$root/uptime sh $root/data/network-box-test.sh "$1"
}

files() { (cd $root/data && find . -type f | sort); }
restarts() { grep -c clean-reboot $root/updates; }

expect() {
  [ "$1" = "$2" ] && return 0
  failures=$((failures + 1))
  echo "FAIL $3: got \"$1\", wanted \"$2\""
}

main
