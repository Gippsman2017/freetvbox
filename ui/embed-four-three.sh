#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build/generated/four_three_picture.h
mkdir -p build/generated
{
  echo 'static const unsigned char four_three_picture[] = {'
  od -An -v -tx1 ui/art/four-three.png | sed -E 's/ *([0-9a-f]{2})/0x\1,/g'
  echo '};'
} > $out.$$
if cmp -s $out.$$ $out; then rm $out.$$; else mv $out.$$ $out; fi
