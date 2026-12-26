#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
. tools/build-cache.sh
./ui/patch-lvgl.sh
newest_input=$(ls -t ui/lv_conf.h ui/patches/*.patch | head -n 1)
[ -f build/arm/liblvgl.a ] && [ build/arm/liblvgl.a -nt "$newest_input" ] && exit 0
key=$({ image_id freetvbox-re; git -C third-party/lvgl rev-parse HEAD
  cat ui/lv_conf.h ui/patches/*.patch freetvboxd/build-lvgl.sh; } | cache_key)
if cache_fetch lvgl-arm $key build/arm; then
  ls -l build/arm/liblvgl.a
  exit 0
fi
mkdir -p build/arm/obj
docker run --rm -v "$PWD":/v $arm_ccache freetvbox-re sh -c '
set -eu
cd /v
cc=arm-linux-gnueabihf-gcc
command -v ccache > /dev/null && cc="ccache $cc"
rm -f build/arm/obj/*.o build/arm/liblvgl.a
find third-party/lvgl/src -name "*.c" | xargs -P "$(nproc)" -n 1 sh -c "
  object=build/arm/obj/\$(echo \"\$1\" | tr / _)
  $cc -std=gnu11 -O2 -w -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
    -fno-stack-protector -fno-pie -marm -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard \
    -DLV_CONF_INCLUDE_SIMPLE -Iui -Ithird-party/lvgl -Ithird-party -c \"\$1\" -o \"\${object%.c}.o\"" sh
arm-linux-gnueabihf-ar rcs build/arm/liblvgl.a build/arm/obj/*.o
'
cache_store lvgl-arm $key build/arm liblvgl.a
ls -l build/arm/liblvgl.a
