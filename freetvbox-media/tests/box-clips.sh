#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
out=build/boxclips
rm -rf $out
mkdir -p $out/src
tools=$(printf 'FROM alpine:3.23\nRUN apk add --no-cache ffmpeg\n' | docker build -q -)
box=$(printf 'FROM alpine:3.23\n' | docker build -q --platform linux/arm/v7 -)
docker run --rm -v "$PWD/$out/src":/src -w /src "$tools" sh -ec '
f="ffmpeg -hide_banner -loglevel error -y"
picture="-f lavfi -i testsrc2=size=1280x720:rate=25:duration=45"
small="-f lavfi -i testsrc2=size=720x576:rate=25:duration=45"
tone="-f lavfi -i sine=frequency=440:sample_rate=48000:duration=45,volume=4,aformat=channel_layouts=stereo"
h264="-c:v libx264 -preset veryfast -pix_fmt yuv420p -b:v 3M -g 50"
hevc="-c:v libx265 -preset ultrafast -x265-params log-level=error -b:v 3M"
$f $picture $tone $h264 -c:a aac h264-aac.mp4
$f $picture $tone $h264 -c:a ac3 h264-ac3.mkv
$f $picture $tone $h264 -c:a eac3 h264-eac3.mkv
$f $picture $tone $h264 -c:a flac h264-flac.mkv
$f $picture $tone $h264 -c:a dca -strict -2 h264-dts.mkv
$f $picture $tone $h264 -af "pan=5.1|c0=c0|c1=c1|c2=c0|c3=c0|c4=c0|c5=c1" -c:a flac h264-six.mkv
$f $picture $tone $hevc -pix_fmt yuv420p -c:a aac hevc8-aac.mp4
$f $picture $tone $hevc -pix_fmt yuv420p10le -c:a eac3 hevc10-eac3.mkv
$f $small $tone -c:v mpeg4 -vtag XVID -bf 2 -b:v 2M -c:a libmp3lame mpeg4-mp3.avi
$f $small $tone -c:v mpeg2video -b:v 4M -c:a mp2 mpeg2-mp2.mpg
$f $small $tone -c:v mpeg1video -b:v 2M -c:a mp2 mpeg1-mp2.mpg
$f $tone -c:a libmp3lame tone-mp3.mp3
$f $tone -c:a aac tone-aac.m4a
for name in flac opus ac3 eac3 wav wma; do $f $tone tone-$name.$name; done
$f $tone -c:a alac tone-alac.m4a
$f $tone -c:a libvorbis tone-vorbis.ogg
'
docker run --rm --platform linux/arm/v7 -v "$PWD":/v "$box" sh -ec '
mkdir -p /tmp/empty
cd /v/build/boxclips/src
for clip in *; do
  /v/freetvbox-media/freetvbox-media play --root /tmp/empty < $clip 3> /dev/null | cat > ../${clip%.*}.ts
  [ -s ../${clip%.*}.ts ] || { echo "$clip gave no stream"; exit 1; }
done'
rm -r $out/src
ls -l $out
