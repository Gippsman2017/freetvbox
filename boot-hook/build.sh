#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
docker run --rm -v "$PWD":/v freetvbox-re sh -c '
set -eu
l=/v/vendor-harvest/lib
arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -fPIC -shared -nostdlib \
  -fno-stack-protector -U_FORTIFY_SOURCE -marm -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard \
  -Wl,--build-id=none -Wl,--hash-style=both -Wl,-soname,hook.so \
  -o /v/boot-hook/hook.so /v/boot-hook/hook.c $l/libc.so.6 -lgcc
arm-linux-gnueabihf-readelf -d /v/boot-hook/hook.so | grep -E "NEEDED|INIT"
arm-linux-gnueabihf-nm -D --undefined-only /v/boot-hook/hook.so
'
