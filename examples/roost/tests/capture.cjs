// Capture the real WebGL renderer at 30 fps even on a software GPU.
// Camera motion samples the game's recorded 480 Hz player poses.
// --proof writes three frames per shot for checking composition.
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {chromium} = require('playwright');
const {open, glOK, errors} = require('./browser-host.cjs');
const build = path.resolve(__dirname, '../../../build');
const proof = process.argv.includes('--proof');
// social.py supplies only the source frames used by the final edit.
const hires = process.argv.includes('--social');
const needed = hires ? new Set(JSON.parse(process.env.ROOST_FRAMES)) : null;
const temp = path.join(build, hires ? 'roost-4k' : proof ? 'roost-proof' : 'roost-capture');
const fps = 30, width = 1280, height = 720;
const shots = [
  // Title, length in output frames, first and last 60 Hz simulation tick.
  ['garage', 48, 0, 0],
  ['launch', 78, 111, 265],
  ['flight', 78, 265, 290],
  ['landing', 75, -9, 9.5],
  ['wheel', 54, 307, 373],
  ['corner', 62, 373, 457],
  ['suspension', 60, 19, 86],
  ['cutaway', 72, 86, 145],
  ['motor', 48, 0, 77],
  ['dyno', 72, 77, 204],
  ['race', 80, 457, 617],
];
const length = shots.reduce((n, shot)=>n+shot[1],0);

async function prepare(page) {
  await page.evaluate(async ({length,fps})=>{
    const {s,tick,start,bench,landings,game}=test;
    const {MotorSound}=await import('./audio.mjs');
    const sound=test.sound=new MotorSound();
    sound.connect(new OfflineAudioContext(1,Math.ceil(length*48000/fps),48000));
    const input={drive:1,brake:0,steer:0};
    start(4);
    for(let i=0;i<148;i++)tick({...input, steer:.83*Math.sin(i/15)});
    test.rams=s.tape;
    bench(3);
    for(let i=0;i<206;i++)tick({...input, drive:i<177?1:0, brake:i<177?0:1});
    test.pull=s.tape;
    start(1);
    for(let i=0;i<622;i++)tick(input);
    test.race=s.tape;
    test.hit=landings(game,s.tape,0)[0];
    if(!test.hit)throw Error('No airborne section');
    start(0);
  }, {length,fps});
}

async function shot(page, name, frames, first, last, offset) {
  await page.evaluate(name=>{
    const {s,start,bench,action,camera,refresh}=test;
    if(name==='garage') return;
    if(['suspension','cutaway','motor','dyno'].includes(name)){
      start(4);
      const dyno=name==='motor'||name==='dyno';
      if(dyno)bench(3);
      test.source=dyno?test.pull:test.rams;
      if(name==='cutaway'){
        s.tuning=false;
        action('wheel-1');
        action('cutaway');
        action('forces');
      }
      if(name==='dyno')action('forces');
    }else{
      start(1);
      test.source=test.race;
      if(name==='landing'){
        s.tape=test.source;
        action('replay');
        action('landing');
        s.shell=false;s.forces=true;s.az=2.21;s.el=.252;s.zoom=1.48;
      }
    }
    refresh();
  },name);
  for(const frame of proof ? [0,Math.floor(frames/2),frames-1] : Array.from({length:frames},(_,i)=>i)){
    const file=path.join(temp,String(offset+frame).padStart(4,'0')+'.jpg');
    if(hires && !needed.has(offset+frame))continue;
    if(hires && process.argv.includes('--resume') && fs.existsSync(file))continue;
    const encoded = await page.evaluate(({name,frame,frames,first,last,offset,fps,hires})=>{
      const {s,game,renderer,source,draw,sound}=test;
      const t=frame/(frames-1);
      const ease=t*t*(3-2*t);
      const speed=(last-first)/(frames-1)*fps/60;
      const time=first+(last-first)*t+(name==='landing'?test.hit:0);
      if(name!=='garage'){
        s.tape=name==='landing'?source:source.slice(0,Math.floor(time)+1);
        s.frame=game.exposure(source,time);
        if(s.replay)s.seek=time;
        sound.update(s.frame,0,speed,(offset+frame)/fps);
      }
      if(name==='garage'){s.az=1.23-.37*ease;s.el=.33-.058*ease;s.orbitTime=performance.now();}
      if(name==='cutaway'){s.el=.266+.122*ease;s.az=-.08-.42*ease;}
      if(name==='dyno'){s.az=-1.24+.32*t;}
      const opts={
        flight:{view:4,az:2.66-1.42*ease,el:.32-.159*ease,zoom:1.55-.33*ease},
        wheel:{view:1,shell:false},
        corner:{view:3,zoom:1.4-.18*ease},
        suspension:{view:4,az:-2.38+1.48*ease,el:.31+.24*ease,zoom:1.08,shell:false},
        motor:{view:7,az:-1.6+.64*ease,el:1.31-.38*ease,zoom:.77+.14*ease,shell:false},
      }[name];
      if(hires) {
        renderer.resolution=3;
        renderer.limits.shadowSizes[1]=2048;
      }
      if(!opts) {
        draw(speed/fps,performance.now());
        if(!hires)return null;
      } else {
        renderer.render(s.frame,{index:0,dt:speed/fps,tape:s.tape,tick:s.tape.length-1,
        shell:true,zoom:1,paint:0,...opts});
      }
      if(hires && name==='landing'){
        const layer=test.layer??=document.createElement('canvas');
        layer.width=renderer.w;layer.height=renderer.h;
        const ctx=layer.getContext('2d');
        ctx.drawImage(renderer.canvas,0,0);
        ctx.drawImage(document.querySelector('#forces'),0,0,layer.width,layer.height);
        return layer.toDataURL('image/jpeg',.99).split(',')[1];
      }
      return renderer.canvas.toDataURL('image/jpeg',hires ? .99 : .965).split(',')[1];
    },{name,frame,frames,first,last,offset,fps,hires});
    const bytes=encoded ? Buffer.from(encoded,'base64') : await page.screenshot({type:'jpeg',quality:96});
    fs.writeFileSync(file,bytes);
  }
  await glOK(page);
  console.log(new Date().toISOString(), name, offset+frames, '/', length);
}
async function capture() {
  fs.mkdirSync(temp,{recursive:true});
  const browser=await chromium.launch({executablePath:process.env.CHROMIUM || undefined,
    args:hires && process.platform==='linux'
      ? ['--enable-gpu','--use-angle=vulkan','--disable-dev-shm-usage']
      : ['--enable-unsafe-swiftshader','--disable-dev-shm-usage']});
  try {
    const p=await open(browser,{viewport:{width,height}},'?quality=high');
    if(hires) console.log(await p.evaluate(()=>{
      const gl=test.renderer.gl;
      const debug=gl.getExtension('WEBGL_debug_renderer_info');
      return debug?gl.getParameter(debug.UNMASKED_RENDERER_WEBGL):gl.getParameter(gl.RENDERER);
    }));
    await prepare(p);
    let offset=0;
    for(const args of shots) {
      await shot(p,...args,offset);
      offset+=args[1];
    }
    if(proof)return;
    const pcm=await p.evaluate(async()=>{
      const ctx=test.sound.ctx;
      test.sound.output.gain.setTargetAtTime(0,ctx.length/48000-.16,.035);
      const samples=(await ctx.startRendering()).getChannelData(0);
      const data=new Uint8Array(samples.buffer);
      let binary='';
      for(let i=0;i<data.length;i+=16384)binary+=String.fromCharCode(...data.subarray(i,i+16384));
      return btoa(binary);
    });
    fs.writeFileSync(path.join(temp,'race.f32'),Buffer.from(pcm,'base64'));
  } finally {await browser.close();}
  if(!hires)encode();
}
function encode() {
  execFileSync('ffmpeg',['-hide_banner','-loglevel','error','-y','-framerate',String(fps),'-i',path.join(temp,'%04d.jpg'),
    '-f','f32le','-ar','48000','-ac','1','-i',path.join(temp,'race.f32'),'-frames:v',String(length),
    '-vf',`scale=in_range=full:out_range=tv,format=yuv420p,fade=out:s=${length-12}:n=11`,
    '-c:v','libx264','-preset','medium','-crf','20','-maxrate','6500k','-bufsize','11000k',
    '-af','volume=3.25,alimiter=limit=0.93:level=false','-c:a','aac','-b:a','128k','-movflags','+faststart',
    path.join(build,'roost','preview.mp4')],{stdio:'inherit'});
}
if(process.argv.includes('--encode'))encode();
else capture().catch(e=>{console.error(e,errors);process.exitCode=1;});
