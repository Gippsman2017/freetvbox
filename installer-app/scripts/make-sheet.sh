#!/bin/bash
set -euo pipefail
shots="$1"
out="$2"
font="$(cd "$(dirname "$0")/../.." && pwd)/ui/fonts/Figtree-Bold.ttf"
labels=(
  "1 - Before you start"
  "2 - Find the box"
  "3 - Confirm"
  "4 - Progress, with a failed step"
  "5 - Done"
  "6 - Repair or uninstall"
  "7 - First open (download page and README)"
)
files=(1-before-you-start 2-find-the-box 3-confirm 4-progress 5-done 6-installed 7-first-open)
inputs=()
filters=""
for index in "${!files[@]}"; do
  inputs+=(-i "$shots/${files[$index]}.png")
  filters+="[$index:v]scale=2000:1640:flags=lanczos,pad=2080:1832:40:152:color=0x05080b,"
  filters+="drawtext=fontfile=$font:text='${labels[$index]}':x=40:y=44:fontsize=68:fontcolor=0xf2f5f7[p$index];"
done
filters+="color=c=0x05080b:s=2080x1832:d=1[blank];"
filters+="[p0][p1]hstack[r0];[p2][p3]hstack[r1];[p4][p5]hstack[r2];[p6][blank]hstack[r3];"
filters+="[r0][r1][r2][r3]vstack=inputs=4,pad=iw+80:ih+80:40:40:color=0x05080b"
ffmpeg -y -loglevel error "${inputs[@]}" -filter_complex "$filters" -frames:v 1 "$out"
