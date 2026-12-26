#!/bin/sh
set -eu
limit=2097152
folder=${1:-$(dirname "$0")/..}
cd "$folder"

allowed_large='
'

allowed_transport_streams='
freetvboxd/tests/fixtures/abc-tables.ts|channel tables only, no picture or sound
freetvboxd/tests/fixtures/abc-teletext.ts|made-up captions only, no picture or sound
freetvboxd/tests/fixtures/nine-tables.ts|channel tables only, no picture or sound
freetvboxd/tests/fixtures/nine-teletext.ts|made-up captions only, no picture or sound
freetvboxd/tests/fixtures/seven-guide.ts|guide tables with made-up summaries, no picture or sound
freetvboxd/tests/fixtures/ten-teletext.ts|made-up captions only, no picture or sound
'

main() {
  findings=$(list_files | while IFS= read -r file; do
    [ -f "$file" ] || continue
    if is_video "$file"; then echo "video file: $file"; fi
    size=$(wc -c < "$file" | tr -d ' ')
    [ "$size" -le "$limit" ] || is_allowed "$allowed_large" "$file" ||
      echo "file over 2 MB ($size bytes): $file"
  done)
  [ -z "$findings" ] || { printf '%s\n' "$findings"; exit 1; }
  echo "File check: no video, and no file over 2 MB"
}

list_files() {
  if [ "$(git rev-parse --show-toplevel 2> /dev/null)" = "$(pwd -P)" ]; then
    git -c core.quotePath=false ls-files
  else
    find . -type f | sed 's|^\./||'
  fi
}

is_video() {
  case "$(printf '%s' "$1" | tr '[:upper:]' '[:lower:]')" in
    *.mp4 | *.m4v | *.mov | *.webm | *.mkv | *.avi | *.mpg | *.mpeg | *.m2ts | *.mts | *.flv | *.wmv | *.ogv) return 0 ;;
    *.ts) ! is_allowed "$allowed_transport_streams" "$1" && [ "$(bytes "$1" 0 1)" = 47 ] ;;
    *) has_video_header "$1" ;;
  esac
}

has_video_header() {
  [ "$(wc -c < "$1")" -gt 65536 ] || return 1
  [ "$(bytes "$1" 4 4)" != 66747970 ] && [ "$(bytes "$1" 0 4)" != 1a45dfa3 ] || return 0
  return 1
}

bytes() {
  od -An -tx1 -j "$2" -N "$3" "$1" | tr -d ' \n'
}

is_allowed() {
  printf '%s\n' "$1" | cut -d'|' -f1 | grep -qxF "$2"
}

main
