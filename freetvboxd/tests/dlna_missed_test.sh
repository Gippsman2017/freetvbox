#!/bin/sh
set -u
repo=$(cd "$(dirname "$0")/../.." && pwd)
data=/host/tmp/sda1/freetvbox
failures=0

main() {
  apk add -q minidlna ffmpeg
  install_supervisor
  make_recording one
  make_recording two
  /usr/sbin/dlna-supervise > /dev/null 2>&1 &
  wait_for_listed 2 "both recordings are listed at the start"
  add_link_that_the_scan_misses three
  expect "$(listed)" 2 "the third recording is missed"
  wait_for_listed 3 "a missed recording is listed after the check"
  test_unreadable_video_is_tried_once
  [ $failures = 0 ] || { echo "dlna_missed_test: $failures failures"; exit 1; }
  echo "dlna_missed_test: all passed"
}

install_supervisor() {
  mkdir -p $data /recordings /var/lib/minidlna /run
  sed -n '/^  cat > \$root\/etc\/minidlna.base.conf/,/^DLNA/p' $repo/alpine/start-alpine.sh |
    sed '1d;$d' | sed 's/^inotify=yes/inotify=no/' > /etc/minidlna.base.conf
  sed -n '/^  cat > \$root\/usr\/sbin\/dlna-supervise/,/^SUPERVISOR/p' $repo/alpine/start-alpine.sh |
    sed '1d;$d' | sed 's/^sync_every=60/sync_every=4/' > /usr/sbin/dlna-supervise
  chmod 755 /usr/sbin/dlna-supervise
  mv /usr/sbin/minidlnad /usr/sbin/minidlnad.real
  printf '#!/bin/sh\necho start >> /tmp/starts\nexec /usr/sbin/minidlnad.real "$@"\n' > /usr/sbin/minidlnad
  chmod 755 /usr/sbin/minidlnad
}

make_recording() {
  ffmpeg -v error -f lavfi -i testsrc=duration=2:size=320x240 -c:v mpeg2video "/recordings/$1.ts"
  touch -d "@$(($(date +%s) - 600))" "/recordings/$1.ts"
}

add_link_that_the_scan_misses() {
  make_recording "$1"
}

test_unreadable_video_is_tried_once() {
  echo nothing > /recordings/broken.ts
  touch -d "@$(($(date +%s) - 600))" /recordings/broken.ts
  sleep 14
  local starts=$(wc -l < /tmp/starts)
  sleep 12
  expect "$(wc -l < /tmp/starts)" "$starts" "a video that cannot be read does not restart the list again"
  expect "$(listed)" 3 "the other recordings stay listed"
}

listed() {
  wget -q -T 5 -O - http://127.0.0.1:8200/ 2> /dev/null |
    sed -n 's|.*<td>Video files</td><td>\([0-9]*\)</td>.*|\1|p'
}

wait_for_listed() {
  for _ in $(seq 1 25); do
    [ "$(listed)" = "$1" ] && return 0
    sleep 1
  done
  expect "$(listed)" "$1" "$2"
}

expect() {
  [ "$1" = "$2" ] && return 0
  echo "FAIL $3: got '$1', wanted '$2'"
  failures=$((failures + 1))
}

main
