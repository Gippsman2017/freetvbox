#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
. tools/build-cache.sh
out=build/host
flags="-O2 -DLV_CONF_INCLUDE_SIMPLE -Iui -Ithird-party/lvgl -Ithird-party"
mkdir -p $out/obj
./ui/patch-lvgl.sh
newest_input=$(ls -t ui/lv_conf.h ui/patches/*.patch | head -n 1)
[ -f $out/liblvgl.a ] && [ ! "$newest_input" -nt $out/liblvgl.a ] && exit 0
key=$({ cc --version; git -C third-party/lvgl rev-parse HEAD
  cat ui/lv_conf.h ui/patches/*.patch ui/host/build-lvgl.sh; } | cache_key)
cache_fetch lvgl-host $key $out && exit 0
rm -f $out/obj/*.o
find third-party/lvgl/src -name '*.c' | xargs -P "$(sysctl -n hw.ncpu)" -n 1 sh -c '
  object='$out'/obj/$(echo "$1" | tr / _)
  '"$host_cc $flags"' -w -c "$1" -o "${object%.c}.o"' sh
ar rcs $out/liblvgl.a $out/obj/*.o
cache_store lvgl-host $key $out liblvgl.a
