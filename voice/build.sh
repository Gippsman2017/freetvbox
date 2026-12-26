#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
sherpa=${SHERPA_ONNX_SHARED:?set SHERPA_ONNX_SHARED to the unpacked sherpa-onnx-v2.0.4-linux-arm-gnueabihf-shared folder}
docker run --rm -v "$PWD":/v -v "$sherpa":/sherpa:ro freetvbox-re sh -c '
set -eu
arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -marm -march=armv7-a -mfpu=vfpv3-d16 \
  -mfloat-abi=hard -I/v/voice -I/v/freetvboxd -Wl,--build-id=none \
  -o /v/voice/freetvbox-voice /v/voice/freetvbox-voice.c -L/sherpa/lib -lsherpa-onnx-c-api
arm-linux-gnueabihf-readelf -d /v/voice/freetvbox-voice | grep NEEDED | sed "s/.*library: //" | tr "\n" " "; echo
'
