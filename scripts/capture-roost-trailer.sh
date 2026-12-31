#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out=build/bloodrush-trailer
# Separate race livery for the engine showcase. Leave playable assets alone.
mkdir -p "$out/linux"
cp build/roost-linux/{roost,*.so,roost.wgsl} "$out/linux/"
cp examples/roost/linux/atlas.py "$out/linux/"
sed -e "s/'ROOST',paper,255/'BLOODRUSH','#ff263c',255/" \
    -e "s/'ROOST',paper,230,62,242,65/'BLOODRUSH','#ff263c',211,62,295,54/" \
    -e "s/'RC',ink/'07',ink/;s/'RC',paper/'07',paper/;s/VOLT   RC/VOLT/" \
    -e "s/'ROOST',ink/'4WD',ink/;s/R O O S T/A W D/" \
    examples/roost/graphics.mjs > "$out/graphics.mjs"
python3 "$out/linux/atlas.py" "$out/linux/atlas.png"
# Name, track, tick, frames, camera, playback rate, shutter, horizontal crop
shot() {
  local name=$1
  echo "$name"
  "$out/linux/roost" --film --track "$2" --ticks "$3" --frames "$4" --view "$5" \
    --speed "$6" --shutter "$7" --samples 8 --pcm "$out/$name.f32" --capture - |
    ffmpeg -y -v error -f rawvideo -pixel_format bgra -video_size 1600x900 -framerate 30 -i - \
      -vf "crop=900:900:$8:0,scale=1080:1080:flags=lanczos:in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p" \
      -threads 5 -c:v libx264 -preset veryfast -crf 12 -an "$out/$name.mp4"
}
shot jump 0 106 88 4 .25 .14 350
shot pack 0 150 56 0 .75 .09 350
shot pass 0 234 76 3 .5 .14 350
shot wheel 0 310 66 1 .5 .24 488
shot dirt 0 376 54 0 1 .1 350
shot launch 1 4 58 3 .85 .15 350
shot salt 1 103 64 0 1 .08 350
shot alpine 2 72 66 0 1 .09 350
shot flight 2 243 92 4 .3 .12 350
shot sprint 2 298 74 0 1 .09 350
