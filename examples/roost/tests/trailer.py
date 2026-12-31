"""Assemble scripts/capture-roost-trailer.sh and capture.cjs --social outputs."""
from pathlib import Path
from array import array
import math, random, subprocess

root = Path(__file__).resolve().parents[3]
stage = root/'build/bloodrush-trailer'
source = root/'build/roost-4k'
dest = root/'build/roost/Bloodrush-X-Platforms.mp4'
def ff(*args):
    subprocess.run(['ffmpeg','-y','-v','error',*args],cwd=stage,check=True)

order = 'jump pack pass shock wheel dirt motor launch salt alpine flight sprint'.split()
audio = array('f')
workshop = array('f',(source/'race.f32').read_bytes())
for name,start,count,crop in [('shock',471,35,'1440:1440:1632:498'),('motor',537,33,'2160:2160:408:0')]:
    ff('-framerate','30','-start_number',str(start),'-i',source/'%04d.jpg','-frames:v',str(count),
       '-vf',f'crop={crop},scale=1080:1080:flags=lanczos:in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p,setsar=1',
       '-colorspace','bt709','-color_trc','bt709','-color_primaries','bt709','-c:v','libx264','-preset','veryfast','-crf','12',name+'.mp4')
    (stage/(name+'.f32')).write_bytes(workshop[start*1600:(start+count)*1600].tobytes())

starts = {}
for name in order:
    starts[name] = len(audio)//1600
    clip = array('f',(stage/(name+'.f32')).read_bytes())
    for i in range(720):
        clip[i] *= i/720
        clip[-1-i] *= i/720
    audio.extend(clip)
    if name == 'shock':
        audio.extend([0.] * (36*1600))
card = len(audio)//1600
total = card+78
assert total <= 900
audio.extend([0.] * (78*1600))
# Short air sweeps across lens changes and a damped impact for the end mark.
rng = random.Random(12)
for cut in [starts[k] for k in ('shock','wheel','motor','launch','alpine','flight')] + [card]:
    low = high = 0.
    for i in range(-8200,16000):
        x = rng.uniform(-1,1)
        low += .015*(x-low)
        high += .14*(x-high)
        audio[cut*1600+i] += (.58*low+.055*high)*math.exp(-abs(i)/2700)
for i in range(72000):
    t=i/48000
    audio[card*1600+i] += .29*math.sin(math.tau*(46*t+3.1*(1-math.exp(-34*t))))*math.exp(-5*t)
(stage/'mix.f32').write_bytes(audio.tobytes())
(stage/'shots.txt').write_text(''.join(f"file '{name}.mp4'\n" for name in order))

font = subprocess.check_output(['fc-match','-f','%{file}','Noto Sans:style=Black Italic'],text=True)
def flight(first, distance, duration=12):
    # Ease out from beyond the frame, with a small overshoot before settling.
    left = f"clip(1-(n-{first})/{duration},0,1)"
    return f"({distance})*pow({left},2)*(1.42*{left}-.42)"

def title(text,x,y,size,color,first,last,direction=-1):
    offset = flight(first, direction*1100)
    return (f"drawtext=fontfile='{font}':text='{text}':fontsize={size}:fontcolor={color}:"
            f"x='{x}+{offset}':y={y}:borderw=2:bordercolor=black@0.64:shadowcolor=black@0.82:shadowy=4:enable='between(n,{first},{last})':"
            f"alpha='min(1,({last}+1-n)/5)'")
# Hold the physical part alongside the call that generates its geometry.
coil = (root/'examples/roost/wheels.blood').read_text().split('fn coil(')[1].split('fn shock(')[0]
call = next(line.strip() for line in coil.splitlines() if 'm.helix(' in line)
rows = call.replace('10.64,','10.64, ').replace('8.6,','8.6, ').replace('1.17,n,','1.17, n,').replace('73.0,','73.0, ').replace('0.0098,','0.0098, ').replace(' n,if',' n,|    if').replace('},lacquer','},|    lacquer').split('|')
mono = subprocess.check_output(['fc-match','-f','%{file}','DejaVu Sans Mono:style=Bold'],text=True)
intro = [f"drawbox=x=0:y={680+10*i}:w=iw:h=10:c=0x06080e@{min(.89,(i/26)**1.4*.89):.3f}:t=fill:enable='lt(n,88)'" for i in range(40)]
labels = intro + [
    title('2D + 3D GAME ENGINE','(w-tw)/2',936,50,'white',5,87,1),
    title('PURE BLOOD CORE',54,72,65,'white',89,166),
    "drawbox=x=36:y=798:w=1008:h=212:c=0x070b12@0.91:t=fill:enable='between(n,220,290)'",
    title('COMPILED TO NATIVE CODE',54,72,56,'white',220,290,1),
    title('YOUR CODING AGENT',54,872,52,'white',357,443),
    title('CAN EDIT AND TEST IT',54,939,55,'white',360,443),
    title('RUN ON',54,72,56,'white',502,592,1),
    title('WEB + MOBILE + DESKTOP',54,146,58,'white',505,592,1),
    title('REWIND AND REPLAY','w-tw-58',76,61,'white',694,790,1),
    title('OPEN SOURCE','(w-tw)/2',259,50,'white',card+1,total-6),
    title('WRITTEN IN BLOOD','(w-tw)/2',773,55,'white',card+7,total-6,1)]
for i,line in enumerate(rows):
    labels.append(title(line,66,828+55*i,34,'0xffce44' if i==2 else 'white',220+i*3,290).replace(font,mono))
mask = 'between(X,388,1722)*between(Y,254,490)*clip((g(X,Y)-90)/130,0,1)'
graph = (f"[0:v]settb=1/30,setpts=N+36*gte(N\\,255),fps=30,fade=out:s={card-6}:n=6,"
         f"tpad=stop=78:stop_mode=add:color=0x090a0d,"+','.join(labels)+"[base];"
         f"[2:v]format=gbrap,split[wide][mark];"
         "[mark]crop=1344:240:384:254,geq=r='255':g='38':b='60':a='255*clip((g(X,Y)-90)/130,0,1)',scale=808:144,format=yuva420p[logo];"
         f"[base][logo]overlay=x='136+{flight(0,-975)}':y=773:enable='lt(t,2.93333)'[opening];"
         f"[wide]geq=r='r(X,Y)':g='g(X,Y)*(1-.84*{mask})':"
         f"b='b(X,Y)*(1-.74*{mask})':a='255',scale=1080:360:flags=lanczos,format=yuva420p[art];"
         f"[opening][art]overlay=x='{flight(card,1100)}':y=360:enable='gte(t,{card/30})',fade=out:s={total-10}:n=9,format=yuv420p[v]")
ff('-reinit_filter','0','-f','concat','-safe','0','-i','shots.txt','-f','f32le','-ar','48000','-ac','1','-i','mix.f32',
   '-i',root/'docs/images/bloodrush.webp','-filter_complex',graph,'-map','[v]','-map','1:a',
   '-c:v','libx264','-threads','6','-crf','16','-maxrate','9500k','-bufsize','19000k',
   '-colorspace','bt709','-color_trc','bt709','-color_primaries','bt709','-af',
   'volume=3.1,alimiter=limit=0.88:level=false:latency=true','-ac','2','-c:a','aac','-b:a','160k',
   '-movflags','+faststart','trailer.mp4')
frames = subprocess.check_output(['ffprobe','-v','error','-select_streams','v','-show_entries','stream=nb_frames','-of','csv=p=0',stage/'trailer.mp4'])
assert int(frames)==total, frames
(stage/'trailer.mp4').replace(dest)
ff('-ss','0.93','-i',dest,'-frames:v','1','-q:v','1',dest.with_name('Bloodrush-Cover.jpg'))
print(dest,starts,card,total)
