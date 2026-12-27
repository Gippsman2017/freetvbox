#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=/tmp/maker-library
cc="arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -march=armv7-a -mfpu=vfpv3-d16
  -mfloat-abi=hard"
root=/usr/arm-linux-gnueabihf/lib

main() {
  try usual -DHDCP_AT=76
  try moved -DHDCP_AT=80
  try none -DHDCP_AT=76 -DWITHOUT_WITNESSES
  try other -DHDCP_AT=76 -DOTHER_SETTINGS
}

try() {
  local name=$1
  shift
  mkdir -p $out/$name
  $cc -mthumb -shared -fPIC -Wl,-soname,libfake.so "$@" -o $out/$name/libfake.so \
    freetvboxd/tests/maker_fake_library.c
  $cc -marm -fPIC -pie -Ifreetvboxd -o $out/$name/test \
    freetvboxd/tests/maker_library_test.c freetvboxd/maker_library.c freetvboxd/maker_places.c \
    freetvboxd/maker_code.c freetvboxd/struct_size.c $out/$name/libfake.so -ldl -lpthread
  $root/ld-linux-armhf.so.3 --library-path $out/$name:$root $out/$name/test $name
}

main "$@"
