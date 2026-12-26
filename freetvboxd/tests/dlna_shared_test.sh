#!/bin/sh
set -u
repo=$(cd "$(dirname "$0")/../.." && pwd)
data=/host/tmp/sda1/freetvbox
shared=/var/lib/freetvbox-shared
failures=0

main() {
  install_supervisor
  add_recording "/recordings/Muriel's Wedding.ts"
  add_recording "/recordings/Hard Quiz/one.ts"
  add_recording "/recordings/Hard Quiz/two.ts"
  add_recording "/recordings/Imported/Old Show.ts"
  : > "/recordings/still recording.ts"
  mkdir -p "$shared/Hard Quiz"
  ln -s "/recordings/Hard Quiz/one.ts" "$shared/Hard Quiz/one.ts"
  /usr/sbin/dlna-supervise > /dev/null 2>&1 &
  test_every_recording_is_shared
  test_deleted_recording_is_hidden
  test_restored_recording_returns
  test_purged_recording_goes
  [ $failures = 0 ] || { echo "dlna_shared_test: $failures failures"; exit 1; }
  echo "dlna_shared_test: all passed"
}

install_supervisor() {
  mkdir -p $data /usr/sbin /var/lib/minidlna /run
  sed -n '/^  cat > \$root\/etc\/minidlna.base.conf/,/^DLNA/p' $repo/alpine/start-alpine.sh |
    sed '1d;$d' > /etc/minidlna.base.conf
  sed -n '/^  cat > \$root\/usr\/sbin\/dlna-supervise/,/^SUPERVISOR/p' $repo/alpine/start-alpine.sh |
    sed '1d;$d' > /usr/sbin/dlna-supervise
  printf '#!/bin/sh\nexec sleep 1000\n' > /usr/sbin/minidlnad
  chmod 755 /usr/sbin/dlna-supervise /usr/sbin/minidlnad
}

add_recording() {
  mkdir -p "$(dirname "$1")"
  echo picture > "$1"
  touch -d "@$(($(date +%s) - 600))" "$1"
}

test_every_recording_is_shared() {
  wait_for_links "Imported/Old Show.ts,Recordings/Hard Quiz/one.ts,Recordings/Hard Quiz/two.ts,Recordings/Muriel's Wedding.ts" \
    "finished recordings are shared, one that still records is not"
  expect "$(cat "$shared/Recordings/Muriel's Wedding.ts")" picture "a link opens the recording"
  [ -e "$shared/Hard Quiz" ] && { echo "FAIL a link of the old layout stayed"; failures=$((failures + 1)); }
  grep -q "^media_dir=V,$shared$" /etc/minidlna.conf ||
    { echo "FAIL MiniDLNA does not share $shared"; failures=$((failures + 1)); }
}

test_deleted_recording_is_hidden() {
  printf '%s\n' "/recordings/Muriel's Wedding.ts" "/recordings/Hard Quiz/one.ts" > $data/dlna-hidden
  wait_for_links "Imported/Old Show.ts,Recordings/Hard Quiz/two.ts" "recordings in Deleted leave the share"
  expect "$(cat "/recordings/Muriel's Wedding.ts")" picture "the file itself stays"
}

test_restored_recording_returns() {
  : > $data/dlna-hidden
  wait_for_links "Imported/Old Show.ts,Recordings/Hard Quiz/one.ts,Recordings/Hard Quiz/two.ts,Recordings/Muriel's Wedding.ts" \
    "a restored recording returns"
}

test_purged_recording_goes() {
  rm "/recordings/Muriel's Wedding.ts" "/recordings/Hard Quiz/one.ts" "/recordings/Hard Quiz/two.ts" "/recordings/Imported/Old Show.ts"
  echo /recordings/gone.ts > $data/dlna-hidden
  wait_for_links "" "links to purged recordings go"
  [ -d $shared ] || { echo "FAIL the shared folder went"; failures=$((failures + 1)); }
  [ -d "$shared/Recordings/Hard Quiz" ] && { echo "FAIL an empty folder stayed"; failures=$((failures + 1)); }
}

links() {
  (cd $shared 2> /dev/null && find . -type l | sed 's|^\./||' | sort | tr '\n' ',' | sed 's/,$//')
}

wait_for_links() {
  for _ in $(seq 1 10); do
    [ "$(links)" = "$1" ] && return 0
    sleep 1
  done
  expect "$(links)" "$1" "$2"
}

expect() {
  [ "$1" = "$2" ] && return 0
  echo "FAIL $3: got '$1', wanted '$2'"
  failures=$((failures + 1))
}

main
