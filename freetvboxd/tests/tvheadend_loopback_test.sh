#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
trap 'rm -rf $work' EXIT
script=$work/tvheadend-loopback-entry
sed -n "/cat > \$root\/usr\/sbin\/tvheadend-loopback-entry <<'LOOPBACK'/,/^LOOPBACK\$/p" \
  alpine/start-alpine.sh | sed '1d;$d' > $script
failures=0
fail() { echo "FAIL tvheadend_loopback_test: $1"; failures=$((failures + 1)); }
entries() { ls $1/accesscontrol | wc -l | tr -d ' '; }

fresh=$work/fresh
sh $script $fresh > /dev/null
[ "$(entries $fresh)" = 1 ] || fail "a fresh box gets one entry"
file=$fresh/accesscontrol/$(ls $fresh/accesscontrol)
grep -q '"prefix": "127.0.0.0/8"' $file || fail "the entry is loopback only"
grep -q '"admin": true' $file || fail "the entry is an admin"
grep -q '0.0.0.0' $file && fail "the entry never opens the LAN"
[ "$(ls $fresh/accesscontrol | tr -d '0-9a-f\n' | wc -c | tr -d ' ')" = 0 ] || fail "hex file name"

sh $script $fresh > /dev/null
[ "$(entries $fresh)" = 1 ] || fail "a second start adds nothing"

lost=$work/lost
mkdir -p $lost/accesscontrol
printf '{\n\t"enabled": true,\n\t"username": "admin",\n\t"prefix": "192.168.1.0/24,127.0.0.0/8",\n\t"admin": true\n}\n' \
  > $lost/accesscontrol/aaaa
sh $script $lost > /dev/null
[ "$(entries $lost)" = 2 ] || fail "a box without the loopback entry gets it back"

disabled=$work/disabled
mkdir -p $disabled/accesscontrol
printf '{\n\t"enabled": false,\n\t"username": "*",\n\t"prefix": "127.0.0.0/8",\n\t"admin": true\n}\n' \
  > $disabled/accesscontrol/bbbb
sh $script $disabled > /dev/null
[ "$(entries $disabled)" = 2 ] || fail "a disabled loopback entry does not count"

[ $failures = 0 ] && echo "tvheadend_loopback_test: all passed"
exit $failures
