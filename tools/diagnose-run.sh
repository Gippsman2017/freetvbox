#!/bin/sh
set -u
ssh_host=${FREETVBOX_SSH:-freetvbox}
seconds=${1:-1200}
cd "$(dirname "$0")/.."
. tools/box-config.sh
host=$(box_setting FREETVBOX_HOST "${FREETVBOX_HOST:-}" 192.168.1.50) || exit 1
until curl -s -m2 http://$host:9990/status | grep -q product; do sleep 3; done
until curl -s -m2 -o /dev/null -w "%{http_code}" http://$host:9981/ | grep -q 302; do sleep 3; done
sleep ${SETTLE:-90}
ssh $ssh_host 'host-shell -c "grep -E \"^(FREETVBOXD|CORE|BRIDGE) (PLATFORM_INIT|BOARD_INIT)\" /tmp/sda1/freetvbox/freetvboxd.log"' 2>&1 | grep -v stty
echo "SOAK_START $(date +%T)"
python3 tools/soak.py "$seconds" &
soak=$!
sleep 120
ssh $ssh_host 'host-shell -c "for p in /proc/[0-9]*; do readlink \$p/exe 2>/dev/null | grep -q -e freetvboxd -e freetvbox-core -e tuner-bridge || continue; echo PROCESS \${p#/proc/} PARENT \$(cut -d\" \" -f4 \$p/stat); for t in \$p/task/*; do echo THREAD \$(cat \$t/comm) POLICY_PRIO \$(cut -d\" \" -f18,41 \$t/stat) CPU \$(cut -d\" \" -f14,15 \$t/stat); done; done"' 2>&1 | grep -v stty
wait $soak
echo "SOAK_END $(date +%T)"
ssh $ssh_host 'host-shell -c "grep -E \"^(FREETVBOXD|CORE|BRIDGE) (CALLBACK|STALL|PARSER_BAND|PARSER_ERROR)\" /tmp/sda1/freetvbox/freetvboxd.log | tail -60"' 2>&1 | grep -v stty
