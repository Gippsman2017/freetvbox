#!/bin/sh
root=/tmp/sda1/freetvbox/alpine
[ -x $root/usr/bin/tvheadend ] || { echo "STOP: Alpine missing"; exit 1; }
mounted() { grep -q " $1 " /proc/mounts; }
mounted $root/proc || mount -t proc proc $root/proc
mounted $root/sys || mount -t sysfs sys $root/sys
mounted $root/dev || mount -o bind /dev $root/dev
mounted $root/dev/pts || mount -o bind /dev/pts $root/dev/pts
mkdir -p $root/host
mounted $root/host || mount -o rbind / $root/host
printf '#!/bin/sh\nexec chroot /host /bin/busybox env -i PATH=/sbin:/usr/sbin:/bin:/usr/bin:/home/hybroad/bin LD_LIBRARY_PATH=/lib:/usr/lib:/home/hybroad/lib HOME=/ TERM=${TERM:-vt100} /bin/sh -l "$@"\n' > $root/usr/bin/host-shell
chmod 755 $root/usr/bin/host-shell
cp /etc/resolv.conf $root/etc/resolv.conf 2>/dev/null
hostname > $root/etc/hostname 2>/dev/null
in_alpine() { chroot $root /usr/bin/env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root TZ="$(cat $root/etc/timezone 2>/dev/null || echo UTC)" "$@"; }
in_alpine pgrep -f /usr/sbin/dropbear >/dev/null || in_alpine /usr/sbin/dropbear -R -s -g -p 22
install_loopback_entry() {
  cat > $root/usr/sbin/tvheadend-loopback-entry <<'LOOPBACK'
#!/bin/sh
folder=${1:-/var/lib/tvheadend}/accesscontrol
mkdir -p $folder
for file in $folder/*; do
  [ -f "$file" ] || continue
  grep -q '"username": *"\*"' "$file" && grep -q '"prefix": *"127\.0\.0\.0/8"' "$file" &&
    grep -q '"admin": *true' "$file" && grep -q '"enabled": *true' "$file" && exit 0
done
name=$(head -c 16 /dev/urandom | od -An -tx1 | tr -d ' \n')
cat > $folder/.$name.new <<'JSON'
{
	"enabled": true,
	"username": "*",
	"prefix": "127.0.0.0/8",
	"change": ["change_rights"],
	"streaming": ["basic", "advanced", "htsp"],
	"dvr": ["basic", "htsp", "all", "all_rw", "failed"],
	"webui": true,
	"admin": true,
	"comment": "Loopback only (box startup scripts)"
}
JSON
mv $folder/.$name.new $folder/$name
echo "TVHEADEND_LOOPBACK_ENTRY_WRITTEN $name"
LOOPBACK
  chmod 755 $root/usr/sbin/tvheadend-loopback-entry
}
install_tvheadend_program() {
  cat > $root/usr/sbin/tvheadend-program <<'PROGRAM'
#!/bin/sh
own=${FREETVBOX_RECORDER:-/host/tmp/sda1/freetvbox/freetvbox-recorder}
run=${FREETVBOX_WATCHDOG_RUN:-/host/tmp/freetvbox-watchdog}
named=${FREETVBOX_RECORDER_LINK:-/usr/libexec/freetvbox/tvheadend}
stock=${FREETVBOX_STOCK_RECORDER:-/usr/bin/tvheadend}
uptime_file=${FREETVBOX_UPTIME:-/proc/uptime}
choices=/var/lib/tvheadend/program.log
quick_exit_seconds=120
crash_limit=3
version_seconds=20

number_in() {
  value=$(cat $1 2> /dev/null)
  case "$value" in '' | *[!0-9]*) echo 0 ;; *) echo $value ;; esac
}
count_quick_crashes() {
  up=$(cut -d. -f1 $uptime_file)
  crashes=$(number_in $run/recorder.crashes)
  if [ -f $run/tvheadend.exit ]; then
    ran=$((up - $(number_in $run/recorder.started)))
    if [ "$(number_in $run/tvheadend.exit)" = 0 ] || [ $ran -ge $quick_exit_seconds ]; then crashes=0
    else crashes=$((crashes + 1))
    fi
    rm -f $run/tvheadend.exit
  fi
  echo $crashes > $run/recorder.crashes
  echo $up > $run/recorder.started
}
use() {
  mkdir -p ${choices%/*}
  [ "$(tail -n 1 $choices 2> /dev/null | cut -d' ' -f3-)" = "$2" ] ||
    echo "$(date '+%F %T') $2" >> $choices
  echo "$1"
  exit 0
}

mkdir -p $run
[ -f $own ] || use $stock "Alpine's program: no $own"
[ -f $run/recorder.off ] && use $stock "Alpine's program: $crash_limit quick crashes"
count_quick_crashes
if [ $crashes -ge $crash_limit ]; then
  : > $run/recorder.off
  use $stock "Alpine's program: $crash_limit quick crashes"
fi
mkdir -p ${named%/*} && ln -sfn $own $named
timeout $version_seconds $named --version > /dev/null 2>&1 ||
  use $stock "Alpine's program: $own does not start"
use $named "$own"
PROGRAM
  chmod 755 $root/usr/sbin/tvheadend-program
}
install_supervisor() {
  cat > $root/usr/sbin/tvheadend-supervise <<'SUPERVISOR'
#!/bin/sh
log=/var/lib/tvheadend/exits.log
debug_marker=/host/tmp/sda1/freetvbox/tvheadend-debug.enabled
last_exit=/host/tmp/freetvbox-watchdog/tvheadend.exit
while true; do
  /usr/sbin/tvheadend-loopback-entry /var/lib/tvheadend >> $log 2>&1
  debug_flags="--debug -all"
  [ -f $debug_marker ] && debug_flags=
  $(/usr/sbin/tvheadend-program) -u root -g root -c /var/lib/tvheadend \
    -l /var/lib/tvheadend/tvheadend.log $debug_flags --http_port 9981 --htsp_port 9982 > /dev/null 2>&1
  code=$?
  echo $code > $last_exit
  echo "$(date '+%F %T') tvheadend exited with $code" >> $log
  sleep 3
done
SUPERVISOR
  chmod 755 $root/usr/sbin/tvheadend-supervise
}
install_tvheadend_runner() {
  cat > $root/usr/sbin/tvheadend-run <<'RUNNER'
#!/bin/sh
debug_marker=/host/tmp/sda1/freetvbox/tvheadend-debug.enabled
debug_flags="--debug -all"
[ -f $debug_marker ] && debug_flags=
/usr/sbin/tvheadend-loopback-entry /var/lib/tvheadend
exec $(/usr/sbin/tvheadend-program) -u root -g root -c /var/lib/tvheadend -l /var/lib/tvheadend/tvheadend.log \
  $debug_flags --http_port 9981 --htsp_port 9982
RUNNER
  chmod 755 $root/usr/sbin/tvheadend-run
}
watched() { [ -f $data/watchdog.sh ] && [ ! -f $data/watchdog.disabled ]; }
alpine_zone() { cat $root/etc/timezone 2>/dev/null || echo UTC; }
start_tvheadend() {
  in_alpine pgrep -f tvheadend-supervise > /dev/null && return 0
  install_loopback_entry
  install_tvheadend_program
  if watched; then
    install_tvheadend_runner
    echo "TVHEADEND PID=$(sh $data/watchdog.sh start tvheadend /dev/null chroot $root \
      /usr/bin/env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root TZ="$(alpine_zone)" \
      /bin/sh /usr/sbin/tvheadend-run) WATCHDOG"
    return 0
  fi
  install_supervisor
  in_alpine setsid /usr/sbin/tvheadend-supervise < /dev/null > /dev/null 2>&1 &
}
restart_tvheadend() {
  mkdir -p /tmp/freetvbox-watchdog
  cut -d. -f1 /proc/uptime > /tmp/freetvbox-watchdog/tvheadend.clock-restart
  in_alpine pkill -x tvheadend
  sleep 5
}
configure_dlna() {
  [ -x $root/usr/sbin/minidlnad ] || return 1
  mkdir -p $root/var/lib/minidlna $root/var/log
  cat > $root/etc/minidlna.base.conf <<'DLNA'
media_dir=V,/var/lib/freetvbox-shared
wide_links=yes
model_name=Freetvbox
db_dir=/var/lib/minidlna
log_dir=/var/log
port=8200
inotify=yes
notify_interval=300
root_container=B
strict_dlna=no
DLNA
  cat > $root/usr/sbin/dlna-supervise <<'SUPERVISOR'
#!/bin/sh
off_marker=/host/tmp/sda1/freetvbox/dlna-disabled
paused_marker=/host/tmp/sda1/freetvbox/dlna-parental
name_file=/host/tmp/sda1/freetvbox/dlna-name
hidden_file=/host/tmp/sda1/freetvbox/dlna-hidden
shared=/var/lib/freetvbox-shared
lists=/run/freetvbox-shared
sync_every=60
seconds_since_sync=0
without_hidden() {
  if [ -s $lists/hidden ]; then grep -Fxv -f $lists/hidden; else cat; fi
}
recordings_shown() {
  find /recordings -type f "$@" | without_hidden | sort
}
link_of() {
  case "$1" in
    $shared/*) printf '%s' "$1" ;;
    /recordings/Imported/*) printf '%s' "$shared${1#/recordings}" ;;
    *) printf '%s' "$shared/Recordings${1#/recordings}" ;;
  esac
}
recordings_linked() {
  find $shared -type l | sed -e "s|^$shared/Recordings/|/recordings/|" \
    -e "s|^$shared/Imported/|/recordings/Imported/|" | sort
}
sync_shared() {
  mkdir -p $shared $lists
  cat $hidden_file > $lists/hidden 2> /dev/null || : > $lists/hidden
  recordings_linked > $lists/linked
  recordings_shown > $lists/present
  recordings_shown -mmin +1 > $lists/settled
  comm -23 $lists/linked $lists/present | while IFS= read -r path; do
    link=$(link_of "$path")
    rm -f "$link"
    folder=$(dirname "$link")
    [ "$folder" = $shared ] || rmdir "$folder" 2> /dev/null
  done
  comm -13 $lists/linked $lists/settled | while IFS= read -r path; do
    link=$(link_of "$path")
    mkdir -p "$(dirname "$link")"
    ln -s "$path" "$link"
  done
  seconds_since_sync=0
}
sync_shared_when_due() {
  seconds_since_sync=$((seconds_since_sync + 1))
  [ $seconds_since_sync -ge $sync_every ] || ! cmp -s $hidden_file $lists/hidden || return 0
  [ $seconds_since_sync -lt $sync_every ] && [ ! -f $hidden_file ] && return 0
  sync_shared
}
shared_videos() {
  find $shared -type l -name '*.ts' | sort
}
listed_videos() {
  wget -q -T 5 -O - http://127.0.0.1:8200/ 2> /dev/null |
    sed -n 's|.*<td>Video files</td><td>\([0-9]*\)</td>.*|\1|p'
}
video_missed() {
  [ $seconds_since_sync = 0 ] || return 1
  shared_now=$(shared_videos)
  settled=$([ "$shared_now" = "$shared_last" ] && echo yes)
  shared_last=$shared_now
  [ -n "$settled" ] && [ "$shared_now" != "$rescanned_for" ] || return 1
  listed=$(listed_videos)
  [ -n "$listed" ] && [ "$listed" -lt "$(printf '%s' "$shared_now" | grep -c .)" ] || return 1
  ! streaming
}
wanted_name() {
  name=
  [ -f $name_file ] && IFS= read -r name < $name_file
  printf '%s' "${name:-Freetvbox}"
}
write_config() {
  { cat /etc/minidlna.base.conf; printf 'friendly_name=%s\n' "$1"; } > /etc/minidlna.conf.new
  mv /etc/minidlna.conf.new /etc/minidlna.conf
}
sharing_off() {
  [ -f $off_marker ] || [ -f $paused_marker ]
}
streaming() {
  awk '$2 ~ /:2008$/ && $4 == "01" { found = 1 } END { exit !found }' /proc/net/tcp /proc/net/tcp6 \
    2> /dev/null
}
shared_last=
rescanned_for=
rescan=
while true; do
  if sharing_off; then
    sleep 2
    continue
  fi
  running_name=$(wanted_name)
  write_config "$running_name"
  sync_shared
  /usr/sbin/minidlnad -S $rescan -f /etc/minidlna.conf -P /run/minidlna.pid > /dev/null 2>&1 &
  child=$!
  renamed=
  rescan=
  while kill -0 $child 2> /dev/null; do
    sharing_off && kill $child
    sync_shared_when_due
    if video_missed; then
      rescanned_for=$shared_now
      rescan=-r
      kill $child
    fi
    if [ "$(wanted_name)" != "$running_name" ] && ! streaming; then
      renamed=1
      kill $child
    fi
    sleep 1
  done
  wait $child
  status=$?
  sharing_off || [ -n "$renamed$rescan" ] ||
    echo "$(date '+%F %T') minidlnad exited with $status" >> /var/lib/minidlna/exits.log
  [ -n "$renamed$rescan" ] || sleep 2
done
SUPERVISOR
  chmod 755 $root/usr/sbin/dlna-supervise
}
start_dlna() {
  [ -f /tmp/sda1/freetvbox/dlna-disabled ] && echo "DLNA switched off in Settings"
  in_alpine pgrep -f dlna-supervise > /dev/null && return 0
  configure_dlna || { echo "DLNA not installed"; return 0; }
  mkdir -p $root/run
  in_alpine setsid /usr/sbin/dlna-supervise < /dev/null > /dev/null 2>&1 &
  echo "DLNA_STARTED"
}
data=/tmp/sda1/freetvbox
saved_clock=$data/clock.saved
synced_marker=/tmp/freetvbox-clock-synced
restored_marker=/tmp/freetvbox-clock-restored
clock_floor=1577836800
step_seconds=5
restart_jump_seconds=120
ntp_seconds=4
route_wait_seconds=3
broadcast_stream_seconds=20
watch_seconds=2
network_retry_seconds=10
clock_is_set() { [ "$(date +%s)" -ge $clock_floor ]; }
clock_synced() { [ -f $synced_marker ]; }
clock_offset() { echo $(($(date +%s) - $(cut -d. -f1 /proc/uptime))); }
absolute() { echo "${1#-}"; }
uptime_text() { cut -d' ' -f1 /proc/uptime; }
has_default_route() { ip route 2>/dev/null | grep -q '^default'; }
ethernet_linked() { [ "$(cat /sys/class/net/eth0/carrier 2>/dev/null)" = 1 ]; }
note_clock_state() {
  clock_is_set && [ ! -f $restored_marker ] && : > $synced_marker
  return 0
}
save_clock() {
  date +%s > $saved_clock.new && sync && mv $saved_clock.new $saved_clock
}
mark_synced() {
  : > $synced_marker
  save_clock
}
restore_saved_clock() {
  clock_is_set && return 0
  local saved=$(cat $saved_clock 2>/dev/null)
  case "$saved" in ''|*[!0-9]*) echo "CLOCK no saved time"; return 0 ;; esac
  [ "$saved" -ge $clock_floor ] || { echo "CLOCK saved time $saved too old"; return 0; }
  in_alpine date -u -s "@$saved" > /dev/null || { echo "CLOCK restore failed"; return 0; }
  : > $restored_marker
  echo "CLOCK restored $(date -u '+%F %T') UTC from saved time"
}
wait_for_route() {
  local tries=$route_wait_seconds
  while [ $tries -gt 0 ]; do
    has_default_route && return 0
    tries=$((tries - 1))
    sleep 1
  done
  has_default_route
}
network_time_once() {
  cp /etc/resolv.conf $root/etc/resolv.conf 2>/dev/null
  in_alpine busybox timeout $ntp_seconds busybox ntpd -n -q -p pool.ntp.org > /dev/null 2>&1 &&
    clock_is_set
}
sync_clock_from_network() {
  ethernet_linked && wait_for_route || has_default_route || return 1
  local before=$(clock_offset)
  network_time_once || { echo "CLOCK network time not available"; return 1; }
  echo "CLOCK source=network jump=$(($(clock_offset) - before))s restart=no uptime=$(uptime_text)"
  mark_synced
}
wait_for_tvheadend() {
  in_alpine sh -c '
    for i in $(seq 1 60); do curl -s -o /dev/null http://127.0.0.1:9981/api/serverinfo && exit 0; sleep 1; done
    exit 1
  '
}
stream_first_mux() {
  in_alpine sh -c '
    mux=$(curl -s "http://127.0.0.1:9981/api/mpegts/mux/grid?limit=1" | grep -o "\"uuid\":\"[0-9a-f]*\"" | head -1 | cut -d\" -f4)
    [ -n "$mux" ] && curl -s -o /dev/null --max-time '$broadcast_stream_seconds' "http://127.0.0.1:9981/stream/mux/$mux"
  ' &
}
settle_clock_jump() {
  local was_set=$1 jump=$2 source=$3
  if [ $was_set = 1 ] && [ "$(absolute $jump)" -le $restart_jump_seconds ]; then
    echo "CLOCK source=$source jump=${jump}s restart=no uptime=$(uptime_text)"
  else
    echo "CLOCK source=$source jump=${jump}s restart=yes uptime=$(uptime_text)"
    restart_tvheadend && echo "TVHEADEND_RESTARTED_AFTER_CLOCK_SYNC uptime=$(uptime_text)"
  fi
  mark_synced
}
watch_clock_until_synced() {
  local was_set=$1 before=$2 since_network=0
  wait_for_tvheadend && stream_first_mux
  while :; do
    local jump=$(($(clock_offset) - before))
    [ "$(absolute $jump)" -gt $step_seconds ] && { settle_clock_jump $was_set $jump broadcast; return; }
    sleep $watch_seconds
    since_network=$((since_network + watch_seconds))
    [ $since_network -ge $network_retry_seconds ] && has_default_route || continue
    since_network=0
    network_time_once || continue
    settle_clock_jump $was_set $(($(clock_offset) - before)) network
    return
  done
}
start_clock_watch() {
  echo "CLOCK not synced yet, watching for broadcast or network time"
  watch_clock_until_synced $1 $2 < /dev/null &
}
note_clock_state
restore_saved_clock
clock_synced || sync_clock_from_network
clock_was_set=0
clock_is_set && clock_was_set=1
clock_offset_at_start=$(clock_offset)
start_tvheadend
start_dlna
echo "ALPINE_STARTED"
clock_synced || start_clock_watch $clock_was_set $clock_offset_at_start
