#!/usr/bin/env bash
# Usage: test-decoder.sh /disk/work-dir [host|arm|both]
set -euo pipefail
root=$(realpath "$1")
mode=${2:-both}
here=$(cd "$(dirname "$0")" && pwd)
export TMPDIR="$root/scratch"
mkdir -p "$TMPDIR" "$root/fixtures"
cd "$root/fixtures"
# The test generator runs on the host. No encoder is linked into Opaline.
ff=${FFMPEG:-ffmpeg}
"$ff" -nostdin -loglevel error -y -filter_threads 1 \
    -f lavfi -i testsrc2=size=480x270:rate=24 -f lavfi -i sine=frequency=440:sample_rate=44100 \
    -t 4 -c:v libx264 -preset ultrafast -threads 1 -g 24 -bf 2 -pix_fmt yuv420p \
    -c:a aac -b:a 96k -movflags +faststart av.mp4
"$ff" -nostdin -loglevel error -y -i av.mp4 -map 0:v -c copy v.mp4 -map 0:a -c copy a.m4a
"$ff" -nostdin -loglevel error -y -filter_threads 1 \
    -f lavfi -i testsrc2=size=1280x720:rate=24 -t 2 \
    -c:v libx264 -preset ultrafast -crf 17 -threads 1 -g 24 -bf 2 \
    -pix_fmt yuv420p -movflags +faststart hd.mp4
frag=+frag_keyframe+empty_moov+default_base_moof+global_sidx
"$ff" -nostdin -loglevel error -y -i av.mp4 \
    -map 0:v -c copy -movflags "$frag" video-fragments.mp4 \
    -map 0:a -c copy -movflags "$frag" -frag_duration 1000000 audio-fragments.mp4
for arch in host arm;do
  [[ $mode = "$arch" || $mode = both ]] || continue
  "$here/ffmpeg/cc" "$arch" "$root" -DOPALINE_TEST -Wall -Wextra -Werror -s \
    "$here/decoder.c" "$here/test-decoder.c" -o "$root/test-$arch"
  run=("$root/test-$arch")
  if [[ $arch = arm ]];then
    export QEMU_CPU=cortex-a9
    run=("$ARM_RUN" "$root/test-arm")
  fi
  timeout 20 "${run[@]}" source
  timeout 40 "${run[@]}"
  python3 "$here/test-decoder-http.py" "${run[@]}"
done
