#!/bin/sh
set -eu
cd "$(dirname "$0")"
usage="Use: ui/art/build-tennis-art.sh <final/tennis> <raw/tennis-kit-1.png> <raw/r7-tennis-net-2.png> <raw/r8-tennis-shots-1.png>"
source=${1:?"$usage"}
kit=${2:?"$usage"}
net=${3:?"$usage"}
shots=${4:?"$usage"}
for court in 1 2 3 4 5 6; do
  cp $source/1080/fields/tennis-court-$court.jpg fields/tennis-court-$court.jpg
  cp $source/1080/fields/tennis-stand-$court.jpg fields/tennis-stand-$court.jpg
done
work=$(mktemp -d)
key="colorkey=0xFF00FF:0.30:0.12,format=rgba"
despill="geq=r='r(X,Y)-max(0,min(r(X,Y),b(X,Y))-g(X,Y))':g='g(X,Y)':b='b(X,Y)-max(0,min(r(X,Y),b(X,Y))-g(X,Y))':a='alpha(X,Y)'"
cut() {
  ffmpeg -v error -y -i $work/keyed.png \
    -vf "crop=$2:$3:$4:$5,scale=$6:$7:flags=lanczos,format=rgba" $work/$1.png
}
ffmpeg -v error -y -i $net -vf "format=rgba,$key,$despill" $work/keyed.png
cut net 174 2579 678 71 55 810
ffmpeg -v error -y -i $kit -vf "format=rgba,$key,$despill" $work/keyed.png
cut paddle-player 106 342 928 74 74 238
cut paddle-computer 106 342 1686 74 74 238
cut ball 180 181 906 520 59 59
cut dust 220 224 1493 1217 108 110
ffmpeg -v error -y -i $shots -vf "format=rgba,$key,$despill" $work/keyed.png
cut ball-slice 384 384 816 111 64 64
cut point-flash 146 854 934 606 28 164
cut point-burst 608 723 1390 683 102 121
ffmpeg -v error -y -i $shots -vf "crop=428:428:1490:89,format=rgba,geq=r='r(X,Y)':g='g(X,Y)':b='b(X,Y)':a='255*clip((204-hypot(X-213,Y-213))/16,0,1)',scale=72:72:flags=lanczos,format=rgba" $work/ball-smash.png
node build-game-sprites.mjs tennis-kit $work
rm -rf $work
