#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=build/generated/fonts.c
mkdir -p build/generated
{
  echo '#include "fonts.h"'
  for weight in Medium SemiBold Bold ExtraBold; do
    name=figtree_$(echo $weight | tr '[:upper:]' '[:lower:]')
    echo "const unsigned char ${name}[] = {"
    od -An -v -tx1 ui/fonts/Figtree-$weight.ttf | sed -E 's/ ([0-9a-f]{2})/0x\1,/g'
    echo '};'
    echo "const size_t ${name}_size = sizeof ${name};"
  done
} > $out.$$
mv $out.$$ $out
./ui/embed-four-three.sh
echo "$out"
