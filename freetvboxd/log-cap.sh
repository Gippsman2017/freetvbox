#!/bin/sh
data=${FREETVBOX_DATA:-/tmp/sda1/freetvbox}
home=${FREETVBOX_HOME:-/root/freetvbox}
interval=${FREETVBOX_LOG_CAP_INTERVAL:-600}
alpine=$data/alpine
loop_pid_file=${FREETVBOX_LOG_CAP_PID:-/tmp/freetvbox-log-cap.pid}

kilobyte=1024
tvheadend_limit=$((8 * 1024 * kilobyte))
daemon_limit=$((2 * 1024 * kilobyte))
small_limit=$((256 * kilobyte))

main() {
  case "$1" in
    run) cap_all ;;
    loop) loop ;;
    *) echo "Use: log-cap.sh run | loop" >&2; exit 2 ;;
  esac
}

cap_all() {
  cap "$alpine/var/lib/tvheadend/tvheadend.log" $tvheadend_limit
  cap "$alpine/var/lib/tvheadend/exits.log" $small_limit
  cap "$alpine/var/lib/minidlna/exits.log" $small_limit
  cap "$alpine/var/log/minidlna/minidlna.log" $small_limit
  cap "$data/freetvboxd.log" $daemon_limit
  cap "$data/freetvbox-web.log" $daemon_limit
  cap "$data/freetvbox-bt.log" $small_limit
  cap "$data/wifi.log" $small_limit
  cap "$home/dhcp.log" $small_limit
  cap "$home/update.log" $small_limit
}

loop() {
  already_looping && return 0
  echo $$ > "$loop_pid_file"
  while :; do
    cap_all
    sleep "$interval"
  done
}

already_looping() {
  local pid
  pid=$(cat "$loop_pid_file" 2>/dev/null)
  [ -n "$pid" ] && [ "$pid" != $$ ] && kill -0 "$pid" 2>/dev/null
}

cap() {
  local file=$1 limit=$2
  [ -f "$file" ] || return 0
  [ "$(wc -c < "$file")" -gt "$limit" ] || return 0
  cp "$file" "$file.1" || rm -f "$file.1"
  : > "$file"
}

main "$@"
