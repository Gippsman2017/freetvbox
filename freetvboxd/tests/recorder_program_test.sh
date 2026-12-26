#!/bin/sh
set -u
repo=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf $work' EXIT
chosen=$work/tvheadend-program
failures=0
export FREETVBOX_RECORDER=$work/data/freetvbox-recorder FREETVBOX_WATCHDOG_RUN=$work/run
export FREETVBOX_RECORDER_LINK=$work/libexec/tvheadend FREETVBOX_STOCK_RECORDER=$work/stock/tvheadend
export FREETVBOX_UPTIME=$work/uptime

main() {
  sed -n '/^  cat > \$root\/usr\/sbin\/tvheadend-program/,/^PROGRAM/p' $repo/alpine/start-alpine.sh |
    sed '1d;$d' | sed "s#^choices=.*#choices=$work/program.log#" > $chosen
  test_own_program_keeps_the_process_name
  test_no_own_program
  test_program_that_does_not_start
  test_program_that_hangs
  test_quick_crashes_use_the_stock_program
  test_planned_stops_do_not_count
  test_slow_crashes_do_not_count
  test_watchdog_writes_the_exit_code
  [ $failures = 0 ] || { echo "recorder_program_test: $failures failures"; exit 1; }
  echo "recorder_program_test: all passed"
}

test_own_program_keeps_the_process_name() {
  setup
  own_program 'exit 0'
  expect "$(choose)" $work/libexec/tvheadend "own program: started by the name tvheadend"
  expect "$(readlink $work/libexec/tvheadend)" $work/data/freetvbox-recorder "own program: the link"
}

test_no_own_program() {
  setup
  expect "$(choose)" $work/stock/tvheadend "no own program: Alpine's"
}

test_program_that_does_not_start() {
  setup
  own_program 'exit 127'
  expect "$(choose)" $work/stock/tvheadend "own program does not start: Alpine's"
  own_program 'exit 0'
  expect "$(choose)" $work/libexec/tvheadend "own program works again: own"
}

test_program_that_hangs() {
  setup
  own_program 'sleep 60'
  sed -i 's/^version_seconds=.*/version_seconds=1/' $chosen
  expect "$(choose)" $work/stock/tvheadend "own program hangs: Alpine's"
}

test_quick_crashes_use_the_stock_program() {
  setup
  own_program 'exit 0'
  choose > /dev/null
  exits 139 10
  expect "$(choose)" $work/libexec/tvheadend "one quick crash: own"
  exits 139 10
  expect "$(choose)" $work/libexec/tvheadend "two quick crashes: own"
  exits 139 10
  expect "$(choose)" $work/stock/tvheadend "three quick crashes: Alpine's"
  exits 0 10
  expect "$(choose)" $work/stock/tvheadend "after three quick crashes: Alpine's until the next boot"
  rm -rf $work/run
  expect "$(choose)" $work/libexec/tvheadend "after the next boot: own"
  expect "$(cut -d' ' -f3- $work/program.log | tail -n 2 | head -n 1)" \
    "Alpine's program: 3 quick crashes" "the log says why"
}

test_planned_stops_do_not_count() {
  setup
  own_program 'exit 0'
  choose > /dev/null
  for stop in 1 2 3 4 5; do
    exits 0 5
    expect "$(choose)" $work/libexec/tvheadend "planned stop $stop: own"
  done
}

test_slow_crashes_do_not_count() {
  setup
  own_program 'exit 0'
  choose > /dev/null
  exits 139 10
  choose > /dev/null
  exits 139 10
  choose > /dev/null
  exits 139 500
  expect "$(choose)" $work/libexec/tvheadend "a crash after a long run: own"
  exits 139 10
  expect "$(choose)" $work/libexec/tvheadend "the count starts again"
}

test_watchdog_writes_the_exit_code() {
  setup
  export FREETVBOX_DATA=$work/data FREETVBOX_HOME=$work/home FREETVBOX_PROC=$work/none
  mkdir -p $work/home
  cp $repo/freetvboxd/watchdog.sh $work/data/watchdog.sh
  sh $work/data/watchdog.sh run tvheadend /dev/null sh -c 'exit 139' > /dev/null 2>&1 &
  local waited=0
  while [ ! -s $work/run/tvheadend.exit ] && [ $waited -lt 10 ]; do sleep 1; waited=$((waited + 1)); done
  : > $work/run/stop
  wait
  expect "$(cat $work/run/tvheadend.exit 2> /dev/null)" 139 "the watchdog writes the exit code"
}

setup() {
  rm -rf $work/data $work/run $work/libexec $work/program.log
  mkdir -p $work/data $work/run
  seconds=100
  echo "$seconds.00 0.00" > $work/uptime
}

own_program() {
  printf '#!/bin/sh\n%s\n' "$1" > $work/data/freetvbox-recorder
  chmod 755 $work/data/freetvbox-recorder
}

exits() {
  echo $1 > $work/run/tvheadend.exit
  seconds=$((seconds + $2))
  echo "$seconds.00 0.00" > $work/uptime
}

choose() { sh $chosen; }

expect() {
  [ "$1" = "$2" ] && return 0
  failures=$((failures + 1))
  echo "FAIL $3: got '$1', want '$2'"
}

main
