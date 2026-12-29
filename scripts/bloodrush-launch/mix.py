"""Conform the game's stereo sound to the edit on an 800-sample frame grid."""
from pathlib import Path
import subprocess as sp
from sys import argv

sources = [Path(argv[1]), "steel.wav", "vault.wav", "frost.wav",
           "Narration.wav", "wheel.wav", "fox.wav"]
run = ["ffmpeg", "-hide_banner", "-y", "-loglevel", "error"]
for source in sources:
    run += ["-i", str(source)]
pieces = []


def add(source, start, end, at, level, speed=1., fade_in=.010, fade_out=.06, reverse=False, tail=""):
    chain = [f"atrim=start_sample={int(start*800)}:end_sample={int(end*800)}",
             "asetpts=PTS-STARTPTS", "aformat=sample_fmts=fltp:sample_rates=48000:channel_layouts=stereo"]
    if reverse:
        chain.append("areverse")
    if speed != 1.:
        chain += [f"asetrate={int(speed*48000)}", "aresample=48000"]
    duration = (end - start) / 60 / speed
    if fade_in:
        chain.append(f"afade=t=in:st=0:d={fade_in}")
    if fade_out:
        chain.append(f"afade=t=out:st={duration-fade_out:.7f}:d={fade_out}")
    if tail:
        chain.append(tail)
    chain += [f"volume={level}dB", f"adelay={int(at*800)}S:all=1"]
    pieces.append(f"[{source}:a]" + ",".join(chain) + f"[a{len(pieces)}]")


# Keep the original twenty-second score intact. Let the deflect ring
# across the orbit. Move the landing and the crystalline break onto beats.
add(0, 0, 1200, 0, 0, fade_in=0, fade_out=.035)
add(1, 114, 147, 0, -4.7, speed=.73, tail="aecho=0.9:0.93:106|221|470:0.34|0.19|0.13")
add(1, 19, 77, 120, -3.2, speed=.78, fade_in=.004, fade_out=.13)
add(1, 52, 94, 166, -8, speed=.50, fade_out=.17)
add(3, 25, 115, 266, -4.5, speed=.81)
add(2, 79, 156, 389, -4, speed=.71)
add(2, 109, 133, 426, -6.5, speed=.57)
add(5, 19, 63, 525, -3.1)
add(5, 39, 67, 546, -8, speed=.58)
# First throw, rewind, camera selection, then the same hit at half speed.
add(5, 60, 137, 600, -3.5)
add(5, 78, 123, 677, -5, speed=1.31, reverse=True, fade_in=.06)
add(1, 115, 124, 731, -11.5, speed=1.45, fade_in=.003, fade_out=.035)
add(5, 76, 118, 758, -4.5, speed=.5)
add(5, 115, 151, 836, -1.9, speed=.5, fade_out=.155)
add(5, 116, 144, 839, -5, fade_in=.006, fade_out=.115)
# The last two slashes pass left to right with the Fox's change of sides.
add(6, 50, 95, 930, -3.7)
add(6, 84, 101, 963, -6.5, speed=.55)
add(6, 97, 134, 991, -2.6)
add(6, 112, 149, 1004, -7.5, speed=.63, fade_out=.18)
add(1, 114, 147, 1078, -6.1, tail="aecho=0.85:0.92:101|221|359:0.19|0.13|0.06")
bus = "".join(f"[a{i}]" for i in range(len(pieces)))
pieces.append(bus + f"amix=inputs={len(pieces)}:normalize=0:duration=first:dropout_transition=0,"
              "highpass=f=28,volume=1.7dB,alimiter=limit=0.78:attack=4:release=65:latency=1:level=0,"
              "apad=whole_len=960000,atrim=end_sample=960000[bed]")
pieces += [
    "[4:a]highpass=f=80,volume=15.2dB,acompressor=threshold=0.093:ratio=3.0:attack=6:release=83:makeup=1.87,"
    "equalizer=f=2900:t=q:w=1.25:g=1.6,alimiter=limit=0.76:level=0:latency=1,asplit=2[voice][side]",
    "[bed]asplit=2[fx][clean]",
    "[fx][side]sidechaincompress=threshold=.024:ratio=3:attack=12:release=275:level_sc=1:mix=.85[under]",
    "[under][voice]amix=inputs=2:normalize=0:duration=first,alimiter=limit=.79:attack=4:release=62:latency=1:level=0,"
    "apad=whole_len=960000,atrim=end_sample=960000[out]",
]
sp.run(run+["-filter_complex", ";".join(pieces), "-map", "[out]", "-c:a", "pcm_s16le", "-ar", "48000", "mix.wav",
            "-map", "[clean]", "-c:a", "pcm_s16le", "-ar", "48000", "no-voice.wav"], check=True)
