"""Render a square, sound-off friendly cut from capture.cjs frames and audio."""
from array import array
from pathlib import Path
import subprocess
import os
import sys
import json
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[3] / "build"
capture = root / "roost-capture"
output = root / "roost" / "ROOST-X.mp4"
# Source frames, hold, crop, shot and overlap in frames. Cut on movement
# from the front shock to the same corner on the wheel camera.
cuts = [
    (126, 204, 0, (850,720,230,0), "jump", 0),
    (223, 245, 23, (784,488,362,72), "load", 5),
    (245, 275, 0, (784,488,362,72), "load", 0),
    (471, 506, 0, (480,480,544,166), "spring", 6),
    (279, 333, 0, (720,720,400,0), "wheel", 5),
    (537, 570, 0, (720,720,136,0), "motor", 5),
    (74, 126, 0, (720,720,280,0), "launch", 5),
    (333, 395, 0, (720,720,226,0), "corner", 4),
    # These two cameras meet on the same simulation tick.
    (647, 723, 0, (720,720,280,0), "chase", 0),
    (723, 724, 49, (720,720,280,0), "card", 0),
]
hires = "--hires" in sys.argv or "--render" in sys.argv
if hires:
    capture = root / "roost-4k"
frames = sorted({i for start, stop, *_ in cuts for i in range(start, stop)})
if "--render" in sys.argv:
    subprocess.run(["node", str(Path(__file__).with_name("capture.cjs")), "--social",
                    *(["--resume"] if "--resume" in sys.argv else [])],
                   env={**os.environ, "ROOST_FRAMES": json.dumps(frames)}, check=True)
if not all((capture / f"{i:04}.jpg").exists() for i in frames):
    raise SystemExit("Run the matching capture.cjs first")

# Assemble the picture and matching 48 kHz audio in one pass. Fade across
# hard cuts and into silence on freeze frames without stretching motor pitch.
work = TemporaryDirectory(dir=root)
stage = Path(work.name)
pcm = array("f", (capture / "race.f32").read_bytes())
audio = array("f")
starts = {}
source = total = 0
segments = []
for first, stop, hold, crop, shot, overlap in cuts:
    total -= overlap
    starts.setdefault(shot, total)
    count = stop-first+hold
    segments.append((source, count, crop, shot, overlap, total))
    for i in range(first, stop + hold):
        (stage / f"{source:04}.jpg").symlink_to(capture / f"{min(i,stop-1):04}.jpg")
        source += 1
    total += count
    clip = pcm[first*1600:stop*1600]
    clip.extend([0.] * (1600*hold))
    # Crossfade the matching audio samples, keeping continuous race audio
    # untouched at the synchronized trackside-to-chase camera cut.
    n = overlap*1600
    if n:
        for i in range(n):
            audio[i-n] += (clip[i]-audio[i-n]) * (i/n)
    if first == 223 or shot == "chase":
        edge = (stop-first)*1600
        for i in range(960):
            clip[edge-1-i] *= i/960
    if first == 245:
        for i in range(960):
            clip[i] *= i/960
    audio.extend(clip[n:])
assert len(audio) == total*1600
card = starts["card"]
(stage / "cut.f32").write_bytes(audio.tobytes())

# Full bleed for square crops. On wider shots, extend the shaded edge
# so the caption can sit outside the car's silhouette without a hard seam.
graph = f"[0:v]split={len(segments)}" + "".join(f"[s{i}]" for i in range(len(segments))) + ";"
for i, (start, count, (w,h,x,y), place, overlap, at) in enumerate(segments):
    height = round(640*h/w)*2
    offset = 1280-height
    if hires:
        w,h,x,y = (3*v for v in (w,h,x,y))
    chain = [f"trim=start_frame={start}:end_frame={start+count}", "setpts=PTS-STARTPTS",
             f"crop={w}:{h}:{x}:{y}", f"scale=1280:{height}:flags=spline+accurate_rnd:in_range=full:out_range=tv:out_color_matrix=bt709",
             "format=yuv420p", "setsar=1", f"pad=1280:1280:0:{offset}:0x0b0d12"]
    for row in range(0, 408 if offset else 0, 6):
        pos = 1280-height+row
        alpha = (1-row/408)**1.6 if height < 1280 else (1-(row/408)**2)**1.6
        chain.append(f"drawbox=x=0:y={pos}:w=iw:h=6:color=0x0b0d12@{alpha:.4f}:t=fill")
    graph += f"[s{i}]" + ",".join(chain) + f",settb=1/30,setpts=N[v{i}];"
# Short motion blurs bridge changes of scale. Keep the impact freeze and
# synchronized camera switch frame-exact.
for i, (_, _, _, _, overlap, at) in enumerate(segments[1:], 1):
    op = (f"xfade=transition=hblur:duration={overlap/30:.6f}:offset={at/30:.6f}"
          if overlap else "concat=n=2:v=1:a=0")
    graph += f"[v0][v{i}]{op},settb=1/30,setpts=N[v0];"
graph += "[v0]format=yuv420p,"
filters = []
orange = "0xff6829"

def label(text, x, y, size, color="white", style="Bold", when=""):
    font = subprocess.check_output(["fc-match", "-f", "%{file}", "Noto Sans:style="+style], text=True)
    filters.append(f"drawtext=fontfile='{font}':text='{text}':fontsize={size}:"
                   f"shadowcolor=black@0.7:shadowy=3:fontcolor={color}:x={x}:y={y}:y_align=baseline{when}")

intro = f":enable='lt(n,{starts['load']})'"
label("ROOST RC   /", 64, 86, 42, "white", "Black Italic", intro)
label("480 Hz", 54, 236, 164, orange, "Black Italic", intro)
label("physics", 658, 228, 82, when=intro)
key = f":enable='between(n,{starts['load']+5},{starts['spring']-1})'"
for x, name, colour in [(68, "LOAD", "0xffcf39"), (364, "DRIVE / BRAKE", "0x6ff58c"),
                        (875, "SIDEWAYS", "0x45ddf6")]:
    label(name, x, 330, 56, colour, "Black", key)
end = f":enable='gte(n,{card})'"
filters.append("drawbox=color=0x08090c@0.84:t=fill"+end)
label("BUILT WITH", "(w-tw)/2", 345, 56, "white", "Black", end)
label("Open source", "(w-tw)/2", 966, 72, when=end)
# Composite the README artwork directly. Isolate the cream lettering by
# colour within its bounds, preserving the original silhouettes and edging.
banner = root.parent / "docs/images/bloodrush.webp"
mask = "between(X,388,1722)*between(Y,254,490)*clip((g(X,Y)-90)/130,0,1)"
graph += ",".join(filters) + "[base];"
graph += (f"[2:v]format=gbrap,geq=r='r(X,Y)':g='g(X,Y)*(1-0.84*{mask})':"
          f"b='b(X,Y)*(1-0.74*{mask})':a='255',split[art][logo];"
          "[art]scale=1280:426,format=yuva420p[wide];"
          "[logo]crop=1344:240:384:254,geq=r='255':g='38':b='60':"
          "a='255*clip((r(X,Y)-120)/115,0,1)',scale=350:62,format=yuva420p[mark];"
          f"[base][mark]overlay=350:34:enable='lt(n,{starts['load']})'[intro];"
          f"[intro][wide]overlay=0:426:enable='gte(n,{card})',fade=out:s={total-10}:n=9[video]")

subprocess.run(["ffmpeg","-v","error","-y","-framerate","30","-i",str(stage/"%04d.jpg"),
    "-f","f32le","-ar","48000","-ac","1","-i",str(stage/"cut.f32"),
    "-i",str(banner),"-filter_complex",graph,"-map","[video]","-map","1:a","-c:v","libx264","-threads","6","-crf","18",
    "-maxrate","9500k","-bufsize","19000k","-colorspace","bt709","-color_trc","bt709",
    "-color_primaries","bt709","-af","volume=3.25,alimiter=limit=0.93:level=false",
    "-ac","2","-c:a","aac","-b:a","160k","-movflags","+faststart",str(stage / "cut.mp4")],check=True)
(stage / "cut.mp4").replace(output)
work.cleanup()
