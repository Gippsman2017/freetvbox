start_ms() { sed -n 's/^start //p' $out/lines | head -1; }
key_byte() { sed -n 's/^byte //p' $out/lines | head -1; }
start_second() { start_ms | awk '{ print int($1 / 1000 + 0.2) }'; }

starts_at_key() {
  local clip=$1 place=$2
  play $clip --from-ms $place
  local began=$(start_ms)
  expect "$clip at $place starts at the key picture before it, not at ${began:-nothing}" yes \
    "$(awk -v began="${began:-none}" -v place=$place '
      $1 <= place { previous = before; before = $1 }
      $1 - began < 3 && began - $1 < 3 { on_key = 1 }
      END {
        good = began != "none" && on_key && began <= place && (began >= previous || began >= before - 1300)
        print good ? "yes" : "no"
      }' $clips/keys-$clip)"
  expect "$clip at $place has its first picture there" 1 \
    "$(ffprobe -v error -select_streams v -show_entries packet=flags -of csv=p=0 $out/play.ts | head -1 | grep -c K)"
  has "$clip at $place plays to the end" "end 3" "$(tail -1 $out/lines)"
  case $clip in *ts) starts_again $clip $began ;; esac
}

starts_again() {
  local clip=$1 began=$2
  local byte=$(key_byte)
  cp $out/play.ts $out/first.ts
  play $clip --from-ms $((began + 1)) --at-byte ${byte:-none}
  expect "$clip starts at $began again" $began "$(start_ms)"
  expect "$clip is the same film again" same "$(cmp $out/first.ts $out/play.ts && echo same)"
  case $clip in gap-250.*) ;; *) return ;; esac
  play $clip --from-ms $((began + 1)) --at-byte $((byte + 1000))
  expect "$clip finds $began also with a wrong byte" $began "$(start_ms)"
}

for kind in ts mpg; do
  for place in 300 1002 17302 35002 35700; do
    starts_at_key gap-15.$kind $place
    starts_at_key gap-50.$kind $place
    starts_at_key gap-250.$kind $place
  done
  starts_at_key gap-250.$kind 9500
  starts_at_key gap-250.$kind 29900
done
for place in 8000 8370 8740 9110 9480 9850 10220 10590 10960 11330; do
  starts_at_key gap-15.mpg $place
  starts_at_key gap-50.mpg $place
  starts_at_key gap-50.ts $place
done
for place in 5002 25002 35002; do
  starts_at_key gap-250.m2ts $place
  starts_at_key gap-250.mkv $place
done
play one-key.ts --from-ms 33002
expect "a film with one key picture starts there" 0 "$(start_second)"
play gap-250.ts --from-ms 33000 --after-ms 25000
expect "a skip starts at the key picture before its place" 30 "$(start_second)"
play gap-250.ts --from-ms 27000 --after-ms 21000
expect "a skip in a TS file does not go back" 30 "$(start_second)"
for clip in gap-250.ts gap-250.m2ts gap-250.mpg gap-250.mp4 gap-250.mkv gap-no-cues.mkv; do
  for place in 31000 35000; do
    play $clip --from-ms $place --after-ms 30500
    expect "$clip: a skip to $place in the last gap starts at the last key picture" 30 "$(start_second)"
    expect "$clip: the last gap plays to its end after a skip to $place, not $(frames) pictures" 1 \
      "$([ "$(frames)" -ge 145 ] && echo 1)"
  done
  play $clip --from-ms 15000 --after-ms 11000
  expect "$clip: a skip with a later key picture goes on to it" 20 "$(start_second)"
done

play cut-cues.mkv --from-ms 131000 --after-ms 101000
expect "an index that ends early does not hold a skip back" 130 "$(start_second)"
play cut-cues.mkv --from-ms 171000
expect "an index that ends early still finds a later place" 170 "$(start_second)"
play sparse-cues.mkv --from-ms 35000 --after-ms 32500
expect "an index with few of the key pictures does not hold a skip back" 34 "$(start_second)"
play no-length.mkv --from-ms 131000 --after-ms 101000
expect "a film of unknown length looks past its index" 130 "$(start_second)"

starts_after_hole() {
  play "$@"
  local began=$(start_ms)
  expect "$* starts after the hole, not at ${began:-nothing}" 1 \
    "$([ "${began:-0}" -ge 213000 ] && [ "$began" -le $3 ] && echo 1)"
}

for kind in ts mpg; do
  for place in 214300 215100 215900 216700 218500; do
    starts_after_hole gap-hole.$kind --from-ms $place
    starts_after_hole gap-hole.$kind --from-ms $place --after-ms 30000
  done
done
