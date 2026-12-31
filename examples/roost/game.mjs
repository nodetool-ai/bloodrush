import {loadBlood,record,GARAGE,RACE,TRIAL,SHOW,BENCH,PRACTICE} from './blood.mjs';
import {Renderer,PAINTS} from './renderer.mjs';
import {layout,instruments,lineMap,range,assists} from './ui.mjs';
import {settings,factory,solverSetup} from './setup.mjs';
import {clamp} from '../../platforms/web/matrix.mjs';
import {MotorSound} from '../../platforms/web/audio.mjs';
import {Input} from './input.mjs';
import {ForceDisplay} from './forces.mjs';
import {lapTape,encodeLap,decodeLap,ghostCar} from '../../platforms/web/ghost.mjs';
import {landings,trace} from '../../platforms/web/replay.mjs';

const ui=document.getElementById('ui');
const params=new URLSearchParams(location.search);
const read=(key,fallback)=>{
  try {return JSON.parse(localStorage.getItem('roost.'+key))??fallback;}catch{return fallback;}
};
const write=(key,value)=>{
  try {localStorage.setItem('roost.'+key,JSON.stringify(value));}catch{/* Storage is optional. */}
};
const choice=(value,options,fallback)=>options.includes(Number(value))?Number(value):fallback;
const initial=choice(params.get('track')??read('track',0),[0,1,2],0);
const speedNames=['Chase','Wheel cam','Driver stand','Trackside'];
const mobile=()=>innerWidth<=760&&innerWidth<innerHeight||innerWidth/innerHeight<=.9;
const onePanel=()=>mobile()||innerWidth<=900||innerHeight<600;
const cameraDefaults={
  4:[.985,.302],5:[.212,.296],6:[2.98,.275],7:[-1.3,1.08],8:[-.14,.78],
};

async function run(){
  const game=await loadBlood(initial);
  const renderer=new Renderer(document.getElementById('view'),game);
  const audio=new MotorSound();
  const vectors=new ForceDisplay();
  const saved=read('setup',factory);
  const s={
    mode:GARAGE,event:choice(read('event',RACE),[RACE,TRIAL,PRACTICE],RACE),
    track:initial,paint:choice(read('paint',0),[0,1,2,3,4,5],0),
    assist:choice(params.get('assist')??read('assist',2),[0,1,2],2),
    setup:settings.map(([, ,lo,hi,,value],i)=>Number.isFinite(saved?.[i])?clamp(saved[i],lo,hi):value),
    frame:null,tape:[],map:lineMap(game.course),
    touch:matchMedia('(pointer:coarse)').matches,
    sound:!!read('sound',true),paused:false,finished:false,help:false,
    showGhost:!!read('showGhost',true),ghost:null,
    shell:true,telemetry:false,shopData:true,tuning:!mobile(),view:4,
    loadPlot:false,
    plot:()=>trace(game,s.tape,s.subject,s.replay?s.seek:null,s.loadPlot,s.selected),
    slow:false,seek:0,subject:0,rig:1,rate:.25,replay:false,playing:false,forces:false,selected:-1,
    az:.985,el:.302,zoom:1,orbitTime:0,notice:'',noticeUntil:0,
  };
  let dirty=true, last=performance.now(), elapsed=0, slowFrames=0;
  const qualityLock=params.has('quality');
  if(qualityLock) renderer.quality=params.get('quality')==='low'?0:1;
  function refresh() {
    s.teams=[s.paint,...[1,2,3,4,5,0].filter(x=>x!==s.paint)].slice(0,5).map(i=>PAINTS[i]);
    layout(s);
    s.input.rebind();
    instruments(s);
    dirty=true;
  }
  function applySetup() { game.tune(solverSetup(s.setup)); }
  function camera(view) {
    s.view=view;
    s.cutaway=false;
    s.selected=view===5?0:view===6?2:-1;
    s.zoom=1;
    s.returnView=null;
    s.orbitTime=performance.now();
    if(view>=4){
      [s.az,s.el]=cameraDefaults[view];
      if(view===4&&s.replay){s.az=2.49;s.el=.35;s.zoom=1.38;}
      if(view===4&&s.mode===BENCH){s.az=-1.071;s.el=.509;}
    }
    renderer.smooth=null;
  }
  function remember(frame) {
    s.frame=frame;
    s.tape.push(frame);
    if(s.dropTape && s.dropTape.length<121)s.dropTape.push(frame);
    // Keep at most five minutes of full 60 Hz race data or the latest
    // few seconds on the tuning rig. A long practice session stays bounded.
    if(s.mode===BENCH && s.tape.length>480)s.tape.splice(0,240);
    if(s.tape.length>18000)s.tape.splice(0,600);
  }
  function bench(id) {
    game.rig(id);
    s.rig=id;
    s.tape=[];
    s.dropTape=id===2?[]:null;
    remember(game.snapshot());
    s.input.clear();
    refresh();
  }
  function start(mode) {
    s.input.clear();
    audio.mute();
    s.mode=mode;
    s.liveTape=s.dropTape=null;
    s.tape=[];s.subject=0;s.help=false;s.finished=false;s.paused=false;
    s.replay=false;s.seeking=false;s.playing=false;
    s.forces=false;s.selected=-1;
    s.slow=false;s.shell=mode!==BENCH;s.notice='';
    s.telemetry=false;s.newBest=false;
    if(mode===BENCH){
      s.tuning=!onePanel();
      s.shopData=true;
    }
    s.changedAssist=false;
    s.bestKey=['best',s.track,mode,s.assist].join('.');
    s.best=mode===SHOW?0:read(s.bestKey,0);
    s.ghost=mode===TRIAL?decodeLap(read('ghost.'+s.bestKey,null),s.best):null;
    if(!qualityLock&&mode===GARAGE){
      renderer.quality=1;
      renderer.resolution=1;
    }
    camera(mode===GARAGE||mode===BENCH?4:0);
    applySetup();
    remember(game.start(mode));
    if(mode===BENCH)bench(1);
    else if(mode!==GARAGE)renderer.prepareCourse();
    if(mode===GARAGE) {
      // Settle all four tyres on the studio floor before the initial shot.
      for(let i=0;i<8;i++)game.step();
      s.frame=game.snapshot();
    }
    elapsed=0;last=performance.now();slowFrames=0;
    refresh();
  }
  function toast(message) {
    s.notice=message;s.noticeUntil=performance.now()+1230;
  }
  function pause(value) {
    if(s.mode===GARAGE||s.mode===BENCH||s.finished)return;
    s.paused=value;
    s.input.clear();audio.mute();
    elapsed=0;last=performance.now();
    refresh();
  }
  function seek(tick) {
    if(!s.playing || tick<s.seek || tick>s.seek+9)renderer.smooth=null;
    s.seek=clamp(tick,0,s.tape.length-1);
    s.frame=game.exposure(s.tape,s.seek);
    dirty=true;
  }
  function replay() {
    if(s.mode===GARAGE)return;
    s.saved={view:s.view,zoom:s.zoom,az:s.az,el:s.el,shell:s.shell,telemetry:s.telemetry,selected:s.selected,forces:s.forces,cutaway:s.cutaway,loadPlot:s.loadPlot};
    s.liveTape=s.tape;
    // Keep the drop itself available even after a long look at the rig.
    if(s.dropTape)s.tape=s.dropTape;
    s.landings=landings(game,s.tape,0);
    s.focusEnd=null;
    s.replay=true;s.playing=s.tape.length>2;s.seeking=false;
    s.rate=s.dropTape?.125:.5;s.subject=0;s.slow=false;
    s.input.clear();audio.mute();
    camera(s.mode===BENCH?s.saved.view:4);
    if(s.mode===BENCH)Object.assign(s,s.saved);
    if(s.mode===BENCH)s.telemetry=s.shopData;
    seek(Math.max(0,s.tape.length-300));
    refresh();
  }
  function exitReplay(){
    s.replay=false;s.seeking=false;s.playing=false;
    s.tape=s.liveTape;
    s.liveTape=null;
    s.frame=s.tape.at(-1);s.subject=0;
    Object.assign(s,s.saved);
    s.input.clear();audio.mute();
    renderer.smooth=null;last=performance.now();elapsed=0;
    refresh();
  }
  function play(){
    s.focusEnd=null;
    if(s.seek>=s.tape.length-1)seek(0);
    s.playing=!s.playing;
  }
  function landing(){
    if(!s.landings.length)return;
    const at=s.landings.find(t=>t>s.seek+13)??s.landings[0];
    if(s.view<4)camera(4);
    s.telemetry=true;
    s.loadPlot=true;
    s.rate=.125;
    s.playing=true;
    seek(at-12);
    s.focusEnd=Math.min(at+17,s.tape.length-1);
  }
  function changeTrack(delta) {
    s.track=(s.track+3+delta)%3;
    game.setCourse(s.track);
    s.map=lineMap(game.course);
    write('track',s.track);
    start(GARAGE);
  }
  function unlock(){if(s.sound)audio.unlock();}
  function action(act) {
    const [cmd,value]=act.split('-'), index=Number(value);
    const home=s.mode===GARAGE, shop=s.mode===BENCH&&!s.replay;
    const drive=!home&&!shop&&!s.replay&&!s.paused&&!s.finished;
    if(s.help&&act!=='close-help'&&act!=='escape'&&act!=='help')return;
    if(act==='sound'){
      s.sound=!s.sound;write('sound',s.sound);
      if(s.sound)audio.unlock().then(()=>audio.beep(false));else audio.mute();
    } else if(act==='fullscreen'){
      if(document.fullscreenElement)document.exitFullscreen().catch(()=>{});
      else document.documentElement.requestFullscreen?.().catch(()=>{});
      return;
    } else if(act==='close-help'||s.help&&(act==='escape'||act==='help')){
      s.help=false;last=performance.now();
    } else if(act==='help'){
      s.help=true;s.input.clear();audio.mute();
    } else if(act==='escape'){
      if(s.replay)return exitReplay();
      if(shop||s.finished)return start(GARAGE);
      if(home)return;
      return pause(!s.paused);
    } else if(act==='shop'&&home)return start(BENCH);
    else if(act==='home')return start(GARAGE);
    else if(act==='watch'&&home)return start(SHOW);
    else if(act==='start'){
      if(s.replay) play();
      else if(s.paused)return pause(false);
      else if(home||s.mode===SHOW||shop||s.finished)return start(s.event);
      else return;
    } else if(act==='prev'&&home)return changeTrack(-1);
    else if(act==='next'&&home)return changeTrack(1);
    else if(cmd==='event'&&home){s.event=index;write('event',index);}
    else if(cmd==='paint'&&home){s.paint=index;write('paint',index);}
    else if(act==='ghost'){
      s.showGhost=!s.showGhost;
      write('showGhost',s.showGhost);
    }
    else if(act==='assist'&&!s.replay&&!s.finished&&!shop&&s.mode!==SHOW){
      s.assist=(s.assist+1)%3;write('assist',s.assist);
      if(drive)toast(assists[s.assist].toUpperCase()+' STEERING');
      if(!home){s.changedAssist=true;s.ghost=null;}
    } else if(act==='slow'&&(drive||shop)){s.slow=!s.slow;}
    else if(act==='recover'&&drive&&s.mode!==SHOW){s.input.recover=true;return;}
    else if(act==='pause'){
      if(s.replay)play();
      else return pause(!s.paused);
    } else if(act==='restart')return start(s.mode);
    else if(act==='resume')return pause(false);
    else if(act==='shell')s.shell=!s.shell;
    else if(act==='plot')s.loadPlot=!s.loadPlot;
    else if(act==='peak'&&s.replay){
      s.playing=false;
      s.focusEnd=null;
      seek(s.plot().at);
    }
    else if(act==='cutaway'&&(shop||s.replay)&&s.selected>=0)s.cutaway=!s.cutaway;
    else if(act==='forces'&&(shop||s.replay||drive)){
      s.forces=!s.forces;
      if(s.forces){
        if(shop){s.shopData=true;if(onePanel())s.tuning=false;}
        else s.telemetry=true;
      }
    } else if(cmd==='wheel'&&(shop||s.replay||drive)){
      const n=s.selected===index?-1:index;
      if(shop||s.replay){
        camera(n<0?4:n<2?5:6);
        if(n===1||n===3)s.az=-s.az;
        if(shop){s.shopData=true;if(onePanel())s.tuning=false;}
        else s.telemetry=true;
      }
      s.selected=n;
    } else if(act==='telemetry'){
      if(shop){
        s.shopData=!s.shopData;
        if(!s.shopData)s.forces=false;
        if(s.shopData&&onePanel())s.tuning=false;
      } else if(drive||s.replay){s.telemetry=!s.telemetry;if(!s.telemetry)s.forces=false;}
    } else if(act==='tuning'&&shop){
      s.tuning=!s.tuning;
      if(s.tuning&&onePanel()){s.shopData=false;s.forces=false;}
    } else if(cmd==='rig'&&shop)return bench(index);
    else if(act==='factory'&&shop){
      s.setup=[...factory];write('setup',s.setup);applySetup();
    } else if(act==='camera'||cmd==='cam'){
      if(home)return;
      if(s.mode===BENCH)camera(s.view===8?4:s.view+1);
      else if(drive||s.replay){
        camera(cmd==='cam'?index:(s.view+1)%(s.replay?9:4));
        if(drive)toast(speedNames[s.view].toUpperCase());
      }
    } else if(cmd==='focus'&&(s.replay||shop)){
      const min=s.mode===BENCH?4:0;
      camera(min+(s.view-min+(value==='next'?1:-1)+9-min)%(9-min));
    } else if(act==='replay'&&!s.replay)return replay();
    else if(act==='exit-replay'||act==='replay'&&s.replay)return exitReplay();
    else if(act==='subject'&&s.replay){
      s.subject=(s.subject+1)%s.frame[4];
      s.landings=landings(game,s.tape,s.subject);
      s.focusEnd=null;
      renderer.smooth=null;
    } else if(act==='play'&&s.replay){
      play();
    } else if(act==='landing'&&s.replay){
      landing();
    } else if((act==='step'||act==='rewind')&&s.replay){
      s.playing=false;seek(Math.floor(s.seek*8)/8+(act==='step'?.125:-.125));
    } else if(act==='rate'&&s.replay){
      s.rate=s.rate===1?.125:s.rate*2;
    } else return;
    refresh();
  }
  s.input=new Input(s,action,unlock,()=>{dirty=true;},(x,y)=>{
    const wheel=renderer.wheelUnder(x,y);
    if(wheel>=0)action('wheel-'+wheel);
  });
  ui.addEventListener('input',e=>{
    const n=e.target;
    if(n.dataset.tune!==undefined){
      s.setup[Number(n.dataset.tune)]=n.valueAsNumber;
      write('setup',s.setup);range(n);applySetup();
    } else if(n.id==='seek'){
      s.playing=false;
      s.focusEnd=null;
      seek(n.valueAsNumber);range(n);
    }
  });
  ui.addEventListener('pointerdown',e=>{if(e.target.id==='seek'){s.seeking=true;s.playing=false;}});
  const endSeek=()=>{if(s.replay&&s.seeking){s.seeking=false;refresh();}};
  window.addEventListener('pointerup',endSeek);
  window.addEventListener('pointercancel',endSeek);
  const blur=()=>{
    audio.mute();s.input.clear();
    if(s.replay){s.playing=false;refresh();}
    else if(s.mode!==GARAGE&&s.mode!==BENCH&&!s.finished)pause(true);
  };
  window.addEventListener('blur',blur);
  document.addEventListener('visibilitychange',()=>{if(document.hidden)blur();last=performance.now();});
  document.addEventListener('fullscreenchange',refresh);
  window.addEventListener('resize',()=>{
    if(s.mode===BENCH && onePanel() && s.tuning && s.shopData){s.tuning=false;refresh();}
    dirty=true;
  });


  function draw(delta,now){
    const aspect=innerWidth/innerHeight;
    let zoom=s.zoom,shift=[0,0],az=s.az;
    if(s.mode===GARAGE) {
      if(!s.input.touching && !matchMedia('(prefers-reduced-motion:reduce)').matches && now-s.orbitTime>4500){
        az+=.052*Math.sin((now-s.orbitTime-4500)*.00047);
      }
      if(mobile()){
        zoom*=1.33/aspect;
        shift=[0,innerHeight<=745?.534:.50];
      } else {
        const narrow=clamp((1.62-aspect)*.56+(930-innerWidth)*.00026,0,.135);
        shift=[.294+narrow,.115];
        zoom*=Math.max(1.054,(1.89+narrow*2.)/aspect);
      }
    } else if(s.mode===BENCH&&!s.replay){
      if(mobile()){
        zoom*=1.45/aspect;shift=[0,s.shopData||s.tuning?.38:.09];
      } else {
        const panels=+s.shopData + +s.tuning;
        const width=innerWidth<1120?2.63:2.41;
        zoom*=Math.max(1.18,(panels===2?width:1.78)/aspect);
        shift=[(s.shopData-s.tuning)*.164,.036];
      }
    } else if(s.replay&&s.view>=4) {
      if(mobile()){zoom*=1.42/aspect;shift=[0,s.telemetry?.337:.165];}
      else {zoom*=Math.max(1,1.34/aspect);shift=[s.telemetry?.18:0,.14];}
    } else if(mobile()&&s.view!==1){
      zoom*=Math.max(1,.925/aspect);
      shift=[0,.062];
    }
    const right=(s.selected===1||s.selected===3)&&(s.view===5||s.view===6);
    const ghost=s.mode===TRIAL&&s.showGhost&&!s.replay?ghostCar(game,s.ghost,s.frame):null;
    renderer.render(s.frame,{index:s.subject,view:s.view+(right?4:0),az,el:s.el,zoom,shift,ghost,
      shell:s.shell,cutaway:s.cutaway?s.selected:-1,paint:s.paint,dt:delta,tape:s.tape,tick:s.replay?Math.floor(s.seek):s.tape.length-1});
    vectors.show(s,renderer);
    instruments(s);
    dirty=false;
  }
  function tick(pad){
    const flags=4+(pad.hand?1:0)+(s.input.recover?2:0);
    s.input.recover=false;
    game.step(pad.drive,pad.steer,pad.brake,flags,s.assist);
    const previous=s.tape.at(-1);
    remember(game.snapshot(true));
    if(s.mode===BENCH)return;
    const player=record(s.frame);
    if(player[36]>record(previous)[36] && s.mode!==SHOW && !s.changedAssist){
      if(!s.best||player[38]<s.best){
        s.best=player[38];s.newBest=true;write(s.bestKey,s.best);
        if(s.mode===TRIAL){
          s.ghost=lapTape(game,s.tape,s.best);
          if(s.ghost)write('ghost.'+s.bestKey,encodeLap(s.ghost));
        }
      }
    }
    if(player[40]>0) {
      s.finished=true;
      s.input.clear();audio.mute();
      refresh();
    }
  }
  function loop(now) {
    const ms=Math.max(0,now-last);
    const dt=Math.min(.14,ms*.001);
    last=now;
    const pad=s.input.sample(s,Math.min(dt,.045));
    const rate=s.replay?s.rate:(s.slow||s.input.slow?.25:1);
    const garage=s.mode===GARAGE, shop=s.mode===BENCH;
    const running=!s.help&&(s.replay?s.playing&&!s.seeking:!garage&&!s.finished&&!s.paused);
    if(!s.input.touching && s.returnView!=null){
      camera(s.returnView);dirty=true;
    }
    if(running) {
      if(s.replay) {
        const end=s.focusEnd??s.tape.length-1;
        seek(Math.min(end,s.seek+dt*60*rate));
        if(s.seek>=end){s.playing=false;s.focusEnd=null;refresh();}
      } else {
        elapsed+=dt*rate;
        while(elapsed>=1/60&&!s.finished) {
          tick(pad);
          elapsed-=1/60;
        }
        if(!s.finished && s.tape.length>=2){
          const end=s.tape.length-1;
          s.frame=rate<1?game.exposure(s.tape,end-1+elapsed*60):s.tape[end];
        }
      }
      if(s.sound&&(!s.finished||s.replay))audio.update(s.frame,s.subject,rate);
      dirty=true;
    } else if(!s.sound||s.paused||s.replay&&!s.playing||s.help||s.finished)audio.mute();
    // Reduce just the pixel cost on a slow GPU. The fixed physics step and
    // all data in the replay stay at their native frequency.
    if(!qualityLock && running && !shop && !s.replay) {
      slowFrames=clamp(slowFrames+(ms>37?1:-.39),0,30);
      if(slowFrames>=15 && renderer.resolution>.59){
        renderer.resolution=Math.max(.58,renderer.resolution*.82);
        if(renderer.resolution<.73)renderer.quality=0;
        slowFrames=0;
      }
    }
    const orbit=garage&&!s.help&&!document.hidden&&!matchMedia('(prefers-reduced-motion:reduce)').matches&&now-s.orbitTime>4500;
    if(dirty||orbit||s.input.touching)draw(dt*rate,now);
    requestAnimationFrame(loop);
  }
  // A shareable inspection shot. Drive the actual AI to the first jump,
  // record the settling motion and freeze the highest contact load.
  function inspectLanding() {
    const pad={drive:0,steer:0,brake:0};
    for(let i=0;i<420;i++){
      tick(pad);
      if(i%30===29 && landings(game,s.tape,0)[0]<=i-30)break;
    }
    replay();
    s.playing=false;s.shell=false;s.telemetry=true;s.forces=true;s.loadPlot=true;
    s.rate=.125;s.az=2.21;s.el=.252;s.zoom=1.48;
    seek(s.landings[0]??s.tape.length-1);
    seek(s.plot().at);
  }
  const route=({race:RACE,watch:SHOW,landing:SHOW,trial:TRIAL,shop:BENCH,practice:PRACTICE})[params.get('mode')]??GARAGE;
  start(route);
  if(params.get('mode')==='landing')inspectLanding();
  if(params.get('shell')==='off')s.shell=false;
  if(params.get('data')==='1')s.telemetry=true;
  if(route!==GARAGE && params.has('camera')){
    camera(choice(params.get('camera'),route===BENCH?[4,5,6,7,8]:[0,1,2,3],s.view));
  }
  if(route===BENCH && params.has('rig'))bench(choice(params.get('rig'),[0,1,2,3],1));
  refresh();draw(0,performance.now());
  document.body.dataset.ready='true';
  last=performance.now();
  requestAnimationFrame(loop);
}
run().catch(err=>{
  console.error(err);
  const message=document.createElement('p');
  message.style.cssText='max-width:38em;margin:12vh auto;padding:24px;line-height:1.6';
  message.textContent='ROOST RC could not start. '+err.message;
  ui.replaceChildren(message);
});
