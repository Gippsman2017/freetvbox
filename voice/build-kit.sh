#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
sherpa=${SHERPA_ONNX_SHARED:?set SHERPA_ONNX_SHARED to the unpacked sherpa-onnx-v2.0.4-linux-arm-gnueabihf-shared folder}
model=${MOONSHINE_MODEL:?set MOONSHINE_MODEL to the unpacked sherpa-onnx-moonshine-tiny-en-quantized-2026-02-27 folder}
tag=voice-kit-1
kit=build/voice-kit/$tag
./voice/build.sh
rm -rf "$kit"
mkdir -p "$kit"
docker run --rm -v "$PWD/$kit":/k freetvbox-re sh -c '
cd /usr/arm-linux-gnueabihf/lib
cp -L ld-linux-armhf.so.3 libc.so.6 libm.so.6 libstdc++.so.6 libgcc_s.so.1 /k/
'
cp voice/freetvbox-voice voice/NOTICES.txt "$kit/"
cp "$sherpa/lib/libonnxruntime.so" "$sherpa/lib/libsherpa-onnx-c-api.so" "$kit/"
cp "$model/encoder_model.ort" "$model/decoder_model_merged.ort" "$model/tokens.txt" "$kit/"
chmod 755 "$kit"/*
du -sh "$kit"
echo "Sign: FREETVBOX_SIGNING_KEY=<key> node tools/release.mjs voice-kit $kit $tag"
