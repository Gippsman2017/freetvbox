#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
docker run --rm -v "$PWD":/v freetvbox-re sh -c '
set -eu
l=/v/vendor-harvest/lib
S=/usr/arm-linux-gnueabihf/lib
B=$(arm-linux-gnueabihf-gcc -print-file-name=crtbegin.o)
E=$(arm-linux-gnueabihf-gcc -print-file-name=crtend.o)
arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
  -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie \
  -marm -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -I/v/freetvboxd \
  -Wl,--dynamic-linker=/lib/ld-linux-armhf.so.3 -Wl,--build-id=none -Wl,--hash-style=both -Wl,-rpath-link,$l \
  -o /v/voice/voice-clip-test $S/crt1.o $S/crti.o $B /v/voice/clip-test.c \
  /v/freetvboxd/voice_clip.c /v/freetvboxd/voice_sbc.c /v/freetvboxd/voice_link.c \
  $l/librt.so.1 $l/libpthread.so.0 $l/libc.so.6 -lgcc $E $S/crtn.o
'
