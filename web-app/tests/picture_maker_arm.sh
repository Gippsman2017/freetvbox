#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
samples=${PICTURE_SAMPLES:?set PICTURE_SAMPLES to a folder with hd80.ts and mpeg2sd.ts}
if [ -z "${IN_PICTURE_CONTAINER:-}" ]; then
  mkdir -p build/pictures
  docker run --rm -m 1g -e IN_PICTURE_CONTAINER=1 -e PICTURE_SAMPLES=/samples -v "$PWD":/v \
    -v "$samples":/samples:ro freetvbox-re sh /v/web-app/tests/picture_maker_arm.sh
  exit $?
fi
work=/tmp/pictures
failures=0

main() {
  mkdir -p $work
  build_programs
  time_sample hd80 159
  time_sample mpeg2sd 100
  check_resume
  check_stops
  check_hostile hd80 159
  check_hostile mpeg2sd 100
  check_not_a_recording
  [ $failures = 0 ] || { echo "picture_maker_arm: $failures failed"; exit 1; }
  echo "picture_maker_arm: ok"
}

build_programs() {
  local cc="arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -static -marm
    -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -Ifreetvboxd -Iweb-app
    -Ibuild/arm/ffmpeg/include"
  local lib=build/arm/ffmpeg/lib
  $cc -o $work/make web-app/tests/picture_maker_main.c web-app/scan/picture_maker.c \
    web-app/scan/recording_source.c web-app/scan/small_picture.c \
    freetvboxd/recording_pictures_file.c freetvboxd/large_file.c \
    $lib/libavformat.a $lib/libavcodec.a $lib/libavutil.a -lm
  $cc -o $work/check web-app/tests/pictures_file_check.c freetvboxd/recording_pictures_file.c
}

time_sample() {
  local started=$(date +%s%N)
  expect 0 "$1 is made" $work/make $samples/$1.ts $work/$1.pictures $2 0
  echo "$1 WALL_MS=$((($(date +%s%N) - started) / 1000000))"
  rm -f build/pictures/$1-*
  expect 0 "$1 reads back" $work/check $work/$1.pictures build/pictures/$1
  local want=$(($2 / 10))
  local ready=$($work/check $work/$1.pictures | sed 's/READY=\([0-9]*\).*/\1/')
  [ "$ready" -ge $want ] || fail "$1 has $ready pictures, fewer than $want"
}

check_resume() {
  rm -f $work/resume.pictures
  $work/make $samples/hd80.ts $work/resume.pictures 159 80 > /dev/null &
  local maker=$!
  until [ -s $work/resume.pictures ] && [ "$(stat -c %s $work/resume.pictures)" -gt 30000 ]; do
    kill -0 $maker 2> /dev/null || break
    sleep 0.05
  done
  kill -9 $maker 2> /dev/null || true
  wait $maker 2> /dev/null || true
  local before=$($work/check $work/resume.pictures)
  echo "killed: $before"
  expect 0 "a stopped maker goes on" $work/make $samples/hd80.ts $work/resume.pictures 159 0
  expect 0 "and its file reads back" $work/check $work/resume.pictures
}

check_stops() {
  local wait
  rm -f $work/stops.pictures
  for wait in 0.02 0.05 0.1 0.15 0.2 0.3 0.4 0.5 0.25 0.35; do
    $work/make $samples/hd80.ts $work/stops.pictures 159 0 > /dev/null &
    local maker=$!
    sleep $wait
    kill $maker 2> /dev/null || true
    wait $maker 2> /dev/null || true
  done
  echo "stopped 10 times: $($work/check $work/stops.pictures)"
  expect 0 "a maker that was stopped often finishes" $work/make $samples/hd80.ts \
    $work/stops.pictures 159 0
  [ "$($work/check $work/stops.pictures | sed 's/READY=\([0-9]*\).*/\1/')" = 16 ] ||
    fail "a stop never costs a picture"
}

check_hostile() {
  local size=$(stat -c %s $samples/$1.ts)
  head -c $((size / 3)) $samples/$1.ts > $work/cut.ts
  hostile "$1 cut to a third" $work/cut.ts $2
  tail -c $((size / 3 + 77)) $samples/$1.ts > $work/late.ts
  hostile "$1 without its start" $work/late.ts $(($2 / 3))
  local seed
  for seed in 1 2 3 4; do
    damage $samples/$1.ts $work/noisy.ts $seed $((seed * seed * 60))
    hostile "$1 with bit errors $seed" $work/noisy.ts $2
  done
  hostile "$1 with a wrong length" $samples/$1.ts 1200
}

check_not_a_recording() {
  : > $work/empty.ts
  hostile "an empty file" $work/empty.ts 60
  head -c 9000000 /dev/zero > $work/zero.ts
  hostile "zeros" $work/zero.ts 60
  head -c 9000000 /dev/urandom > $work/random.ts
  hostile "random bytes" $work/random.ts 60
  if $work/make $work/missing.ts $work/missing.pictures 60 0 2> /dev/null; then
    fail "a missing recording gives an error"
  fi
}

damage() {
  perl - "$@" <<'PERL'
my ($source, $target, $seed, $every) = @ARGV;
open(my $in, '<:raw', $source) or die;
my $data = do { local $/; <$in> };
srand($seed);
for (1 .. length($data) / 188 / $every) {
  my $at = int(rand(length($data)));
  substr($data, $at, 1) = chr(ord(substr($data, $at, 1)) ^ (1 << int(rand(8))));
}
for (1 .. 20) {
  my $at = int(rand(length($data) - 4000));
  substr($data, $at, 4000) = join('', map { chr(int(rand(256))) } 1 .. 4000);
}
open(my $out, '>:raw', $target) or die;
print $out $data;
PERL
}

hostile() {
  local name=$1 status=0
  rm -f $work/hostile.pictures
  timeout 300 $work/make "$2" $work/hostile.pictures "$3" 0 > $work/out 2>&1 || status=$?
  echo "$name: status=$status $(cat $work/out) $($work/check $work/hostile.pictures || true)"
  [ $status = 0 ] || fail "$name ends with $status"
  [ "$(stat -c %s $work/hostile.pictures)" -le 268435456 ] || fail "$name wrote too much"
}

expect() {
  local wanted=$1 name=$2 status=0
  shift 2
  "$@" || status=$?
  [ $status = "$wanted" ] || fail "$name: status $status"
}

fail() {
  echo "FAIL $1"
  failures=$((failures + 1))
}

main
