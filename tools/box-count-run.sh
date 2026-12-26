#!/bin/sh
set -u
ssh_host=${FREETVBOX_SSH:-freetvbox}
seconds=${1:-1800}
cd "$(dirname "$0")/.."
. tools/box-config.sh
host=$(box_setting FREETVBOX_HOST "${FREETVBOX_HOST:-}" 192.168.1.50) || exit 1
until curl -s -m2 http://$host:9990/status | grep -q product; do sleep 3; done
ssh $ssh_host 'host-shell -c "grep -E \"^(FREETVBOXD|CORE|BRIDGE) (PLATFORM_INIT|BOARD_INIT)\" /tmp/sda1/freetvbox/freetvboxd.log; cat /proc/uptime"' 2>&1 | grep -v stty
echo "STREAMS_START $(date +%T)"
deadline=$(( $(date +%s) + seconds ))
stream_until_deadline() {
  while [ "$(date +%s)" -lt "$deadline" ]; do
    ssh $ssh_host "curl -s -m $(( deadline - $(date +%s) + 1 )) -o /dev/null http://127.0.0.1:9990/mux/$1" || sleep 2
  done
}
for frequency in 177500000 184500000 191625000 226500000; do
  stream_until_deadline $frequency &
done
wait
echo "STREAMS_END $(date +%T)"
ssh $ssh_host 'host-shell -c "grep -E \"^(FREETVBOXD|CORE|BRIDGE) (PARSER_ERROR|CALLBACK|STALL)\" /tmp/sda1/freetvbox/freetvboxd.log"' 2>&1 | grep -v stty
