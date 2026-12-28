#!/bin/sh
base=${FREETVBOX_DATA:-/tmp/sda1/freetvbox}
home=${FREETVBOX_HOME:-/root/freetvbox}
curl=${FREETVBOX_CURL:-chroot $base/alpine /usr/bin/curl}
seen=${FREETVBOX_TEST_SEEN:-/tmp/network-box-test.seen}
ethernet_pid=${FREETVBOX_ETHERNET_PID:-/tmp/freetvbox-udhcpc.pid}
ethernet_state=${FREETVBOX_DHCP_ROOT:-/tmp/freetvbox-dhcp}/eth0
uptime_file=${FREETVBOX_UPTIME:-/proc/uptime}
guard_seconds=${FREETVBOX_GUARD_SECONDS:-900}
guard_limit=3
recording_check_seconds=60
recording_margin_seconds=1800
settings_url=http://127.0.0.1:9990/settings
standby_url="http://127.0.0.1:9990/power/standby?tv=0"
upcoming_url="http://127.0.0.1:9981/api/dvr/entry/grid_upcoming?limit=1000"
script=$base/network-box-test.sh
state=$base/network-box-test
kept=$state/wifi-up.sh
auto_update=$state/auto-update
restarts=$state/restarts
no_ethernet=$state/no-ethernet
ethernet_away=0
standby_asked=0

main() {
  case "$1" in
    install) install ;;
    remove) remove ;;
    seen) : > $seen; rm -f $restarts ;;
    next-start-without-wifi) skip_wifi ;;
    next-start-without-late-wifi) skip_wifi && : > $base/wifi.retried && rm -f $base/network.last-restart ;;
    next-start-without-ethernet) : > $no_ethernet ;;
    lose-ethernet) lose_ethernet ;;
    guard) guard ;;
    *) echo "Use: install | remove | seen | lose-ethernet | next-start-without-wifi |" \
      "next-start-without-late-wifi | next-start-without-ethernet" >&2; exit 2 ;;
  esac
  local result=$?
  sync
  return $result
}

install() {
  [ -f $kept ] && { echo "already installed"; return 0; }
  [ -f $home/update/trial ] && { echo "NOT INSTALLED: an update trial is running"; return 1; }
  mkdir -p $state
  hold_automatic_updates || { rmdir $state; echo "NOT INSTALLED: freetvboxd did not change auto_update"; return 1; }
  add_guard && echo "INSTALLED"
}

add_guard() {
  { echo '#!/bin/sh'; guard_line; sed 1d $base/wifi-up.sh; } > $base/wifi-up.sh.new &&
    chmod 755 $base/wifi-up.sh.new && sh -n $base/wifi-up.sh.new &&
    cp -p $base/wifi-up.sh $kept && mv $base/wifi-up.sh.new $base/wifi-up.sh
}

guard_line() { echo "setsid sh $script guard < /dev/null > /dev/null 2>&1 &"; }

remove() {
  : > $seen
  remove_guard
  allow_wifi
  rm -f $restarts $no_ethernet $base/network.last-restart
  restore_automatic_updates ||
    { echo "NOT REMOVED: freetvboxd did not change auto_update; run remove again"; return 1; }
  rmdir $state
  rm -f $script
  echo "REMOVED"
}

remove_guard() {
  [ -f $kept ] || return 0
  if grep -qxF "$(guard_line)" $base/wifi-up.sh; then mv $kept $base/wifi-up.sh
  else rm -f $kept
  fi
}

hold_automatic_updates() {
  [ -f $auto_update ] && return 0
  local value=$(automatic_updates_in "$($curl -s -m 10 $settings_url)")
  [ -n "$value" ] || return 1
  echo $value > $auto_update
  set_automatic_updates false || { rm -f $auto_update; return 1; }
}

restore_automatic_updates() {
  [ -f $auto_update ] || return 0
  set_automatic_updates "$(cat $auto_update)" && rm -f $auto_update
}

set_automatic_updates() {
  local reply=$($curl -s -m 10 -X PATCH -d "{\"auto_update\":$1}" $settings_url)
  [ "$(automatic_updates_in "$reply")" = "$1" ]
}

automatic_updates_in() {
  echo "$1" | tr -d ' \t\n' | grep -oE '"auto_update":(true|false)' | cut -d: -f2
}

skip_wifi() { [ ! -f $base/wifi.enabled ] || mv $base/wifi.enabled $base/wifi.attempt; }

allow_wifi() {
  [ ! -f $base/wifi.attempt ] || mv $base/wifi.attempt $base/wifi.enabled
  rm -f $base/wifi.retried
}

lose_ethernet() {
  [ -f $ethernet_pid ] && kill "$(cat $ethernet_pid)" 2>/dev/null
  [ -f $ethernet_state/address ] && ip addr del "$(cat $ethernet_state/address)" dev eth0
  rm -f $ethernet_pid $ethernet_state/address $ethernet_state/router
}

guard() {
  [ -f $no_ethernet ] && { rm -f $no_ethernet; sync; ethernet_away=1; }
  local started=$(seconds_up)
  while [ $(($(seconds_up) - started)) -lt $guard_seconds ]; do
    [ -f $seen ] && return 0
    [ $ethernet_away = 0 ] || keep_ethernet_away
    sleep 1
  done
  restart_unseen_box
}

seconds_up() { cut -d. -f1 $uptime_file; }

keep_ethernet_away() {
  lose_ethernet
  [ $standby_asked = 1 ] && return 0
  wget -q -T 2 -O /dev/null "$standby_url" 2>/dev/null && standby_asked=1
}

restart_unseen_box() {
  local count=$(($(cat $restarts 2>/dev/null || echo 0) + 1))
  [ $count -le $guard_limit ] || return 0
  until recorder_free; do
    sleep $recording_check_seconds
    [ -f $seen ] && return 0
  done
  echo $count > $restarts
  allow_wifi
  sync
  sh $home/update.sh clean-reboot network-box-test now
}

recorder_free() {
  local upcoming
  upcoming=$(wget -q -T 10 -O - "$upcoming_url" 2>/dev/null) || {
    ! pidof tvheadend > /dev/null
    return
  }
  echo "$upcoming" | grep -oE '"(sched_status|start_real|stop_real)": *("[^"]*"|[0-9]+)' |
    tr -d '" ' | awk -F: -v now="$(date +%s)" -v margin=$recording_margin_seconds '
      $1 == "sched_status" && $2 ~ /^recording/ { busy = 1 }
      $1 == "start_real" { start = $2; starts++ }
      $1 == "stop_real" { stop = $2; stops++ }
      starts == stops && starts > judged {
        judged = starts
        if (stop > now && start < now + margin) busy = 1
      }
      END { exit busy }'
}

main "$1"
