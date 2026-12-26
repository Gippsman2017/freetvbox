#!/bin/sh
set -eu

usage() {
  cat <<'EOF'
Usage: tools/health/box-check.sh [-r <file>]

Reads the health of the running box over ssh. Read only: it starts,
stops and writes nothing on the box.

  -r <file>  check a saved raw dump instead of the box (for tests)

Prints PASS, WARN and FAIL lines, then a verdict. Exits 1 on any FAIL.
FREETVBOX_SSH sets the ssh host (default freetvbox).
EOF
  exit 2
}

ssh_host=${FREETVBOX_SSH:-freetvbox}
raw_file=
rss_growth_kb=4096
fds_growth=4
threads_growth=2
lv_mem_growth=262144
fps_floor=45
cover_fps_floor=12
fps_least_seconds=10
game_render_p95_us=10000
game_render_max_us=14000
game_floor_height=720
game_p95_least_frames=100
hot_box_celsius=$(sed -n 's/^#define HOT_BOX_CELSIUS \([0-9]*\)$/\1/p' "$(dirname "$0")/../../ui/ui_health.c")
hot_disk_celsius=$(sed -n 's/^#define HOT_DISK_CELSIUS \([0-9]*\)$/\1/p' "$(dirname "$0")/../../ui/ui_health.c")

while getopts "r:" option; do
  case $option in
    r) raw_file=$OPTARG ;;
    *) usage ;;
  esac
done

read_box() {
  ssh -o BatchMode=yes -o ConnectTimeout=10 "$ssh_host" sh -s <<'EOF'
data=/host/tmp/sda1/freetvbox
run=/host/tmp/freetvbox-watchdog
section() { echo "== $*"; }
process() {
  [ -n "$2" ] && [ -d /proc/$2 ] || return 0
  section process $1 $2
  grep -E '^(VmRSS|VmHWM|Threads):' /proc/$2/status
  echo "FDs: $(ls /proc/$2/fd | wc -l)"
}
section uptime
cut -d' ' -f1 /proc/uptime
section memory
grep -E '^(MemTotal|MemFree|MemAvailable):' /proc/meminfo
main=$(cat $run/freetvboxd.child 2>/dev/null)
process freetvboxd "$main"
for pid in $(pidof freetvboxd freetvbox-bt | tr ' ' '\n' | sort -u); do
  [ "$pid" = "$main" ] && continue
  name=$(cat /proc/$pid/comm)
  grep -q "^PPid:[[:space:]]*$main$" /proc/$pid/status && name=freetvboxd-helper
  process $name $pid
done
process freetvbox-web "$(cat $run/freetvbox-web.child 2>/dev/null)"
for pid in $(pidof tvheadend); do process tvheadend $pid; done
section version
wget -qO- http://127.0.0.1:9990/status 2>/dev/null | grep -o '"version":"[^"]*"'
section temperature
wget -qO- http://127.0.0.1:9990/status 2>/dev/null | grep -oE '"(box_)?celsius":[0-9]+'
section health
grep '^FREETVBOXD HEALTH ' $data/freetvboxd.log
section frames
grep '^FREETVBOXD UI FRAMES ' $data/freetvboxd.log
section frametimes
grep '^FREETVBOXD UI FRAME TIMES ' $data/freetvboxd.log
section crashes
for file in $run/*.crashes; do [ -f "$file" ] && echo "$(basename "$file" .crashes) $(cat "$file")"; done
section watchdog
grep 'exited with' $data/watchdog.log | grep -v 'while stopping'
section update
grep ' UPDATE ' /host/root/freetvbox/update.log | tail -n 200
section end
EOF
}

raw=$(mktemp)
trap 'rm -f "$raw"' EXIT
if [ -n "$raw_file" ]; then
  cat "$raw_file" > "$raw"
else
  read_box > "$raw"
fi
grep -q '^== end' "$raw" || { echo "FAIL could not read the box over ssh ($ssh_host)"; exit 1; }

awk -v rss_growth_kb=$rss_growth_kb -v fds_growth=$fds_growth -v threads_growth=$threads_growth \
  -v lv_mem_growth=$lv_mem_growth -v fps_floor=$fps_floor -v cover_fps_floor=$cover_fps_floor -v fps_least_seconds=$fps_least_seconds -v hot_box=$hot_box_celsius \
  -v game_render_p95_us=$game_render_p95_us -v game_render_max_us=$game_render_max_us \
  -v game_floor_height=$game_floor_height -v game_p95_least_frames=$game_p95_least_frames \
  -v hot_disk=$hot_disk_celsius '
function floor_of(scene) {
  return scene == "cover" ? cover_fps_floor : fps_floor
}
function judge_frame_times(scene,    n, text, slow) {
  n = timed_frames[scene]
  text = sprintf("%s frame times at %dp: render p95 %.1f ms (worst window), max %.1f ms, " \
    "mean render %.1f ms, copy %.1f ms, blit %.1f ms over %d frames", scene, timed_height[scene],
    render_p95_worst[scene] / 1000, render_max[scene] / 1000, render_us_sum[scene] / n / 1000,
    copy_us_sum[scene] / n / 1000, blit_us_sum[scene] / n / 1000, n)
  if (scene !~ /^game:/) { print "INFO " text; return }
  if (!judged_windows[scene] && render_max[scene] <= game_render_max_us) {
    say("WARN", sprintf("%s (no window of %d frames, too few to judge p95)", text,
      game_p95_least_frames))
    return
  }
  slow = render_p95_worst[scene] > game_render_p95_us || render_max[scene] > game_render_max_us
  if (!slow) { say("PASS", text); return }
  text = sprintf("%s (floor p95 %d ms, max %d ms)", text, game_render_p95_us / 1000,
    game_render_max_us / 1000)
  if (timed_height[scene] != game_floor_height) say("WARN", text " (the floor is set for 720p)")
  else say("FAIL", text)
}
function field(line, name,    rest) {
  rest = line
  if (!sub(".*" name "=", "", rest)) return ""
  sub(/ .*/, "", rest)
  return rest
}
function say(level, text) {
  print level " " text
  if (level == "FAIL") failed++
  if (level == "WARN") warned++
}
function grew(name, first, last, limit, unit) {
  if (last - first > limit) {
    say("FAIL", sprintf("freetvboxd %s grew %d%s, from %d to %d (limit %d)", name,
      last - first, unit, first, last, limit))
    return 1
  }
  return 0
}
/^== / { section = $2; if (section == "process") { name = $3; pid = $4; order[++processes] = name " " pid }; next }
section == "uptime" { uptime = int($1) }
section == "memory" { memory[$1] = $2 }
section == "process" && /^VmRSS:/ { rss[name " " pid] = $2 }
section == "process" && /^VmHWM:/ { hwm[name " " pid] = $2 }
section == "process" && /^Threads:/ { threads[name " " pid] = $2 }
section == "process" && /^FDs:/ { fds[name " " pid] = $2 }
section == "version" { gsub(/"/, ""); sub(/version:/, ""); version = $0 }
section == "temperature" && /box_celsius/ { sub(/.*:/, ""); box_celsius = $0 + 0; next }
section == "temperature" && /celsius/ { sub(/.*:/, ""); disk_celsius = $0 + 0 }
section == "health" {
  samples++
  if (samples == 1) first_health = $0
  last_health = $0
}
section == "frames" {
  scene = field($0, "SCENE"); fps = field($0, "FPS") + 0; gap = field($0, "LONGEST_GAP_MS") + 0
  render = field($0, "RENDER_MS_MEAN") + 0
  if (!windows[scene]) scenes++
  windows[scene]++
  fps_list[scene, windows[scene]] = fps
  render_total[scene] += render
  if (gap > longest_gap[scene]) longest_gap[scene] = gap
  if (fps < floor_of(scene)) { slow[scene]++; if (!(scene in slowest) || fps < slowest[scene]) slowest[scene] = fps }
}
section == "frametimes" {
  scene = field($0, "SCENE"); frames = field($0, "FRAMES") + 0
  if (!timed_frames[scene]) timed_order[++timed_scenes] = scene
  timed_frames[scene] += frames
  timed_height[scene] = field($0, "UI_HEIGHT") + 0
  render_us_sum[scene] += frames * field($0, "RENDER_US_MEAN")
  copy_us_sum[scene] += frames * field($0, "COPY_US_MEAN")
  blit_us_sum[scene] += frames * field($0, "BLIT_US_MEAN")
  p95 = field($0, "RENDER_US_P95") + 0; most = field($0, "RENDER_US_MAX") + 0
  if (frames >= game_p95_least_frames && p95 > render_p95_worst[scene]) render_p95_worst[scene] = p95
  if (frames >= game_p95_least_frames) judged_windows[scene]++
  if (most > render_max[scene]) render_max[scene] = most
}
section == "crashes" { crash_count[$1] = $2 }
section == "watchdog" { history++; last_exit = $0 }
section == "update" && / confirmed$/ { since_confirmed = ""; last_confirmed = $0; next }
section == "update" && /rolling back|short boots|not healthy|failed|clean reboot: watchdog/ {
  since_confirmed = since_confirmed "\n    " $0
  update_problems++
}
END {
  printf "Box %s, up %dh %02dm, free memory %d MB of %d MB\n", version, uptime / 3600,
    uptime % 3600 / 60, memory["MemAvailable:"] / 1024, memory["MemTotal:"] / 1024
  print ""
  printf "%-18s %7s %7s %5s %8s %4s\n", "Process", "PID", "RSS MB", "Peak", "Threads", "FDs"
  for (i = 1; i <= processes; i++) {
    key = order[i]; split(key, part, " ")
    printf "%-18s %7s %7.1f %5.1f %8d %4d\n", part[1], part[2], rss[key] / 1024, hwm[key] / 1024,
      threads[key], fds[key]
  }
  print ""
  found = 0
  for (i = 1; i <= processes; i++) if (order[i] ~ /^freetvboxd /) found = 1
  if (!found) say("FAIL", "freetvboxd is not running")
  if (samples == 0) {
    say("WARN", "no FREETVBOXD HEALTH lines (a freetvboxd without the health line, or up under 1 minute)")
  } else {
    say("PASS", sprintf("%d HEALTH samples; first: %s", samples, substr(first_health, 19)))
    if (samples > 1) print "     last:  " substr(last_health, 19)
    growth = grew("RSS", field(first_health, "RSS_KB"), field(last_health, "RSS_KB"), rss_growth_kb, " KB")
    growth += grew("file handles", field(first_health, "FDS"), field(last_health, "FDS"), fds_growth, "")
    growth += grew("threads", field(first_health, "THREADS"), field(last_health, "THREADS"), threads_growth, "")
    growth += grew("LVGL memory", field(first_health, "LV_MEM_USED"), field(last_health, "LV_MEM_USED"),
      lv_mem_growth, " bytes")
    if (samples > 1 && !growth) say("PASS", "no growth from the first to the last HEALTH sample")
    if (samples == 1) say("WARN", "one HEALTH sample; growth needs a second sample 10 minutes later")
  }
  for (scene in windows) {
    n = windows[scene]
    for (i = 1; i <= n; i++) sorted[i] = fps_list[scene, i]
    for (i = 2; i <= n; i++) { v = sorted[i]; j = i - 1; while (j > 0 && sorted[j] > v) { sorted[j + 1] = sorted[j]; j-- }; sorted[j + 1] = v }
    median = sorted[int((n + 1) / 2)]
    text = sprintf("%s: median %d fps over %d seconds, mean render %d ms, longest gap %d ms",
      scene, median, n, render_total[scene] / n, longest_gap[scene])
    if (n < fps_least_seconds) say("WARN", text " (too few seconds to judge)")
    else say(median < floor_of(scene) ? "FAIL" : "PASS", text)
    if (slow[scene]) say("WARN", sprintf("%s: %d seconds below %d fps (lowest %d)", scene,
      slow[scene], floor_of(scene), slowest[scene]))
  }
  if (!scenes) say("WARN", "no FREETVBOXD UI FRAMES lines (no intro or screensaver since start)")
  for (i = 1; i <= timed_scenes; i++) judge_frame_times(timed_order[i])
  crashed = 0
  for (name in crash_count) if (crash_count[name] > 0) {
    say("FAIL", sprintf("%s crashed %d times since boot (watchdog restarts)", name, crash_count[name]))
    crashed = 1
  }
  if (!crashed) say("PASS", "no watchdog restarts since boot")
  if (since_confirmed != "") say("FAIL", "update problems since the last confirmed update:" since_confirmed)
  else say("PASS", "no update rollbacks or watchdog reboots since: " substr(last_confirmed, 1, 19))
  if (history) print "INFO " history " program exits in watchdog.log history; last: " last_exit
  if (box_celsius >= hot_box || disk_celsius >= hot_disk) {
    say("FAIL", sprintf("hot: box %d°C (limit %d), disk %d°C (limit %d)", box_celsius, hot_box,
      disk_celsius, hot_disk))
  } else {
    say("PASS", sprintf("temperature: box %d°C (limit %d), disk %d°C (limit %d)", box_celsius,
      hot_box, disk_celsius, hot_disk))
  }
  print ""
  if (failed) { print "BOX CHECK FAILED: " failed " fail, " warned + 0 " warn"; exit 1 }
  print "BOX CHECK PASSED: " warned + 0 " warn"
}' "$raw"
