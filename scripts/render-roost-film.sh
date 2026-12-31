#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/roost
tmp=$(mktemp -d build/roost-film.XXXXXX)
trap 'rm -rf "$tmp"' EXIT

render_shot() {
  local id=$1 start=$2 frames=$3 view=$4 speed=$5 shutter=$6
  echo "Rendering $id"
  build/roost-linux/roost --film --ticks "$start" --frames "$frames" --view "$view" \
    --speed "$speed" --shutter "$shutter" --samples 8 --pcm "$tmp/$id.pcm" --capture - |
    ffmpeg -v error -f rawvideo -pixel_format bgra -video_size 1600x900 -framerate 30 -i - \
      -vf 'scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p' \
      -threads 5 -c:v libx264 -crf 15 -preset fast -colorspace bt709 -color_trc bt709 \
      -color_primaries bt709 -an "$tmp/$id.mp4"
  echo "file '$id.mp4'" >>"$tmp/cuts"
  ffmpeg -v error -f f32le -ar 48000 -ac 1 -i "$tmp/$id.pcm" \
    -af "afade=in:ss=0:ns=720,afade=out:ss=$((frames*1600-720)):ns=720" \
    -f f32le - >>"$tmp/motor.pcm"
}
# name, start tick, frames, camera, playback rate, shutter fraction
render_shot chase 140 48 0 .8 .08
render_shot orbit 217 90 4 .5 .16
render_shot wheel 307 76 1 .5 .25
render_shot corner 383 60 3 .5 .19
render_shot exit 443 60 0 1 .08
ffmpeg -v error -f concat -safe 0 -i "$tmp/cuts" -f f32le -ar 48000 -ac 1 -i "$tmp/motor.pcm" \
  -map 0:v -map 1:a -c:v copy -af 'volume=2,alimiter=limit=0.93:level=false' \
  -ac 2 -c:a aac -b:a 160k -movflags +faststart "$tmp/film.mp4"
mv "$tmp/film.mp4" build/roost/ROOST-Film.mp4
