#!/bin/zsh
set -euo pipefail
export FFMPEG=$(command -v ffmpeg)
./edit square | ffmpeg -y -v error -f rawvideo -video_size 1080x1080 -pixel_format bgra -framerate 60 -i - \
  -vf "scale=out_color_matrix=bt709:out_range=tv:flags=accurate_rnd+full_chroma_int,format=yuv420p,setsar=1" \
  -colorspace bt709 -color_trc bt709 -color_primaries bt709 -color_range tv -c:v libx264 -preset fast -crf 15 -profile:v high -g 120 -maxrate 24M -bufsize 30M -an "square-video.mp4"
ffprobe -v error -show_entries stream=codec_name,width,height,nb_frames,duration -of csv=p=0 "square-video.mp4"
