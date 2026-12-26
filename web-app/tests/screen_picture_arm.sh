#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
bmp=${1:?give a 1280x720 BMP of the screen, with 32 bits and the first row on top}
out=build/screen-picture
mkdir -p $out
cp "$bmp" $out/screen.bmp
docker run --rm -v "$PWD":/v -w /v freetvbox-re sh -c '
set -eu
lib=build/arm/ffmpeg/lib
arm-linux-gnueabihf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -static -marm -march=armv7-a \
  -mfpu=vfpv3-d16 -mfloat-abi=hard -Iweb-app -Ibuild/arm/ffmpeg/include -o /tmp/screen \
  web-app/tests/screen_picture_arm.c web-app/scan/screen_picture.c web-app/scan/picture_maker.c \
  web-app/scan/recording_source.c web-app/scan/small_picture.c freetvboxd/recording_pictures_file.c \
  freetvboxd/large_file.c $lib/libavformat.a $lib/libavcodec.a $lib/libavutil.a -lm -lpthread
/tmp/screen build/screen-picture/screen.bmp build/screen-picture/screen.jpg'
