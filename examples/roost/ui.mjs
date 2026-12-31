import {record, wheel, GARAGE, RACE, TRIAL, SHOW, BENCH, PRACTICE} from './blood.mjs';
import {PAINTS} from './renderer.mjs';
import {display, icon, flagLogo} from './display.mjs';
import {numbers} from './graphics.mjs';
import {clamp} from '../../platforms/web/matrix.mjs';
import {settings} from './setup.mjs';

export const tracks = [
  {name:'Copper Ridge', type:'Clay', layout:['Copper','Ridge']},
  {name:'Salt Flats', type:'Hardpack', layout:['Salt','Flats']},
  {name:'Switchback', type:'Loose dirt', layout:['Switch','Back']},
];
const views=['Chase','Wheel cam','Driver stand','Trackside','Orbit','Front shock','Rear shock','Powertrain','Steering'];
export const assists=['Manual','Sport','Guided'];
const modes={1:'Race',2:'Time trial',3:'Exhibition',5:'Practice'};
const paints=['Ember','Glacier','Acid','Rally','Arctic','Iris'];
const names=['You','I. Park','B. Vega','S. Watts','M. Reyes'];
const rigs=['Rest','Articulate','Drop test','Dyno'];
export const timecode = ticks => {
  const ms=Math.round(ticks*1000/60);
  return `${Math.floor(ms/60000)}:${pad(Math.floor(ms/1000)%60)}.${String(ms%1000).padStart(3,'0')}`;
};
const ui=()=>document.getElementById('ui');
const el=id=>document.getElementById(id);
const pad=n=>String(n).padStart(2,'0');
const key=(k,action)=>`<span class="key"><kbd>${k}</kbd>${action}</span>`;
const btn=(action,body,cls='',title='',attrs='')=>
  `<button type="button" class="${cls}" data-action="${action}" ${title?'title="'+title+'" aria-label="'+title+'"':''} ${attrs}>${body}</button>`;
const tool=(action,symbol,title,extra='')=>btn(action,icon(symbol),'tool '+extra,title);
const back=(text='Garage',act='home')=>btn(act,icon('back',19)+text,'quiet back');
const hex=c=>'#'+c.toString(16).padStart(6,'0');
const check=(v)=>v?' chosen':'';
const tab=(id,text,active,cl='')=>btn(id,text,'tab '+cl+check(active),'','aria-pressed="'+active+'"');
function universal(s,help=true) {
  return `<nav class="system">${help?btn('help',icon('keys',22)+'<span>Controls</span>','quiet key-help','Controls (?)'):''}
    ${tool('sound',s.sound?'sound':'mute',s.sound?'Mute sound (M)':'Enable sound (M)')}
    ${tool('fullscreen',document.fullscreenElement?'collapse':'expand','Fullscreen (F)','full')}</nav>`;
}
function colors(s) {
  return `<div class="colors" aria-label="Paint color">${PAINTS.map((c,i)=>
    btn('paint-'+i,`<i style="background:${hex(c)}"></i>`,'paint'+check(s.paint===i),paints[i],'aria-pressed="'+(s.paint===i)+'"')).join('')}</div>`;
}
export function lineMap(nodes) {
  let x0=1e5,x1=-1e5,y0=1e5,y1=-1e5;
  for(let i=0;i<nodes.length;i+=8){
    x0=Math.min(x0,nodes[i]); x1=Math.max(x1,nodes[i]);
    y0=Math.min(y0,nodes[i+2]); y1=Math.max(y1,nodes[i+2]);
  }
  const scale=172/Math.max(x1-x0,y1-y0);
  const pos=(x,y)=>[100-(x-(x1+x0)*.5)*scale,100-(y-(y1+y0)*.5)*scale];
  let d='M';
  for(let i=0;i<nodes.length;i+=8*7)d+=pos(nodes[i],nodes[i+2]).map(n=>n.toFixed(1)).join(' ')+' ';
  d+='Z';
  return {d,pos,start:pos(nodes[0],nodes[2])};
}
function chart(s,live=false) {
  const map=s.map;
  const [x,y]=map.start;
  const cars=live?Array.from({length:s.frame[4]},(_,j)=>{
    const i=s.frame[4]-1-j;
    const c=hex(i?s.teams[i]:0xffffff);
    return `<circle id="pin${i}" cx="0" cy="0" r="${i?5.7:8.1}" fill="${c}" stroke="${i?'#181918':'#ff510d'}" stroke-width="${i?2.3:4.7}"/>`;
  }).join(''):'';
  return `<svg class="route" viewBox="0 0 200 200" role="img" aria-label="${tracks[s.track].name} track map">
    <path d="${map.d}" fill="none" stroke="#151619" stroke-width="15"/>
    <path d="${map.d}" fill="none" stroke="${live?'#eeeae1':'#cfd1ce'}" stroke-width="${live?7.4:5.7}"/>
    <path d="M${x-11} ${y}h22" stroke="#fc5017" stroke-width="5"/>${cars}</svg>`;
}
function assistButton(s) {
  return btn('assist',icon('steer',18)+`<span>${assists[s.assist]}</span>`+icon('right',13),'assist','Steering assist · '+assists[s.assist]+' (G)');
}
function home(s) {
  const track=tracks[s.track];
  const start=s.event===RACE?'Start race':s.event===TRIAL?'Time trial':'Practice';
  return `<div class="home">
    <header>${flagLogo()}${universal(s)}</header>
    <section class="event">
      <div class="track-selector">
        <span class="eyebrow"><i></i> Circuit 0${s.track+1}<small> / 03</small></span>
        <div class="row">${tool('prev','left','Previous track')+tool('next','right','Next track')}</div>
      </div>
      <div class="track-title">
        <h1>${track.layout.map(line=>display(line,.8)).join('')}</h1>
        ${chart(s)}
      </div>
      <div class="track-meta">${Math.round(s.frame[2])} m <em></em> ${track.type} <em></em> ${s.event===PRACTICE?'Free run':s.event===RACE?'3 laps · 5 cars':'3 laps · Solo'}</div>
      <div class="events tabs">${[RACE,TRIAL,PRACTICE].map(e=>tab('event-'+e,modes[e],e===s.event)).join('')}</div>
      <div class="actions">
        ${btn('start',display(start,.85)+icon('go',27),'primary start',start+' (Enter)')}
        <div class="secondary-row">
          ${btn('shop',icon('wrench',20)+'Workshop','secondary')}
          ${btn('watch',icon('play',17)+'Watch','secondary','Watch AI race')}
        </div>
      </div>
      <div class="assist-row">${assistButton(s)}${s.event===TRIAL?
        btn('ghost',icon('clock',16)+'Best lap ghost '+(s.showGhost?'ON':'OFF'),'assist','Race your best time on this device'):
        `<span>${['Full steering and throttle','Cornering help','Hold throttle to follow the line'][s.assist]}</span>`}</div>
    </section>
    <section class="spec">
      <span class="eyebrow">1:8 SCALE <span class="slash">/</span> ELECTRIC 4WD</span>
      <span class="spec-name">RX-8 <b>BUGGY</b></span>
    </section>
    <div class="livery">${colors(s)}<div class="drag">${icon('rotate',18)} Drag to rotate</div></div>
    <footer><span class="built"><i class="pulse"></i>Powered by <b>BLOODRUSH</b></span>
      <div class="home-keys">${key('↵','Start')+key('X','Shell')+key('← →','Circuit')}</div>
    </footer>
  </div>`;
}
function stats(s) {
  const wheelInfo=s.selected>=0;
  const dyno=s.mode===BENCH&&s.rig===3;
  const rows=wheelInfo?[
    ['spin','Wheel'],['steering','Steer / camber'],['angle','Slip angle'],['tractionForce','Drive / lateral'],
    ['compression','Spring / oil'],['rate','Stroke rate'],['tire','Tire temp']
  ]:[
    ['rpm','Motor'],['torque','Drive'],['current','Battery'],['temp','Motor temp'],['traction','TC cut'],
    ...(dyno?[['dyno','Rollers'],['watts','Wheel power']]:[['accel','Lateral'],['air','Airtime']])
  ];
  return `<aside class="telemetry">
    <div class="section-title">${wheelInfo&&(s.mode===BENCH||s.replay)?
      btn('cutaway',s.cutaway?'Show wheel':'Hide wheel','axis-toggle'+check(s.cutaway),'Inspect the upright and driveshaft'):
      `<span class="eyebrow"><i></i> ${s.replay&&s.subject?'60':'480'} Hz</span>`}
      ${btn('forces','Forces '+(s.forces?'ON':'OFF'),'axis-toggle'+check(s.forces),'Show tire force vectors (L)')}</div>
    <div class="corners">${['FL','FR','RL','RR'].map((w,i)=>`<button class="corner${check(s.selected===i)}" data-action="wheel-${i}" title="Inspect ${w} wheel" aria-pressed="${s.selected===i}"><div><strong>${w}</strong><b id="travel${i}">—</b></div>
      <div class="meter"><i id="spring${i}"></i></div>
      <div><small id="load${i}">—</small><small id="slip${i}">—</small></div>
      </button>`).join('')}</div>
    <p class="legend">${s.forces?'<b>↑ Load</b> <b>↑ Drive</b> <b>↑ Lateral</b>':'Travel &nbsp; / &nbsp; Load &nbsp; / &nbsp; Slip'}</p>
    <div class="metrics">
      ${rows.map(([id,t])=>
        `<div><span>${t}</span><b id="${id}">—</b></div>`).join('')}
    </div>
    <div class="plot">
      <div class="plot-title">
        ${btn('plot',(s.loadPlot?'Load':'Travel')+icon('right',12),'','Switch between shock travel and wheel load')}
        ${s.replay?btn('peak','','','Pause at the peak in this window','id="peak"'):'<span id="peak"></span>'}
      </div>
      <canvas id="scope" width="510" height="128" aria-label="${s.loadPlot?'Wheel load':'Shock travel'} history"></canvas>
      <div class="scope-key"><span>Front L / R</span><small>${s.replay?'1 s':'2 s'}</small><span>Rear L / R</span></div>
    </div>
    <div class="inspect-tip">${wheelInfo?'Tap wheel again for car data':'Tap a wheel for details'}</div>
  </aside>`;
}
function sliders(s) {
  return `<aside class="tuning">
    <div class="section-title"><span class="eyebrow">Setup</span>${btn('factory','Reset','link')}</div>
    ${settings.map(([name,unit,min,max,step],i)=>`<label class="setting">
      <span>${name}<output id="out${i}">${s.setup[i]} ${unit}</output></span>
      <input type="range" min="${min}" max="${max}" step="${step}" value="${s.setup[i]}" data-tune="${i}" aria-label="${name}">
    </label>`).join('')}
    <small>Saved to this device</small>
  </aside>`;
}
function rigsMenu(s) {
  return `<div class="tabs rig-select">${rigs.map((name,i)=>tab('rig-'+i,name,s.rig===i)).join('')}</div>`;
}
function focuses(s) {
  return `<div class="view-control">${tool('focus-prev','left','Previous detail')}
    <span>${views[s.view]}</span>${tool('focus-next','right','Next detail')}</div>`;
}
function workshop(s) {
  const hint=['Steer with A / D','Four-post suspension rig','Drop height 290 mm · Tap to repeat','Hold W for throttle · Space to brake'][s.rig];
  return `<div class="workshop">
    <header><div class="row">${back()}<h2>${display('Workshop')}</h2></div>${universal(s)}</header>
    <div class="instruments">${s.shopData?stats(s):''}</div>
    <div class="tune-pane">${s.tuning?sliders(s):''}</div>
    <div class="shop-tools">
      ${btn('telemetry',icon('data')+'Data','quiet'+check(s.shopData))}
      ${btn('shell',icon('body')+(s.shell?'Hide shell':'Show shell'),'quiet')}
      ${btn('tuning',icon('tune')+'Setup','quiet'+check(s.tuning))}
      ${btn('replay',icon('clock')+'Replay','quiet review','Review at 480 Hz (Y)')}
    </div>
    <div class="shop-bottom">${focuses(s)}${rigsMenu(s)}<div class="hint">${hint}</div></div>
    <div class="shop-touch">
      ${btn('hold-left',icon('left'),'pad','Steer left')+btn('hold-right',icon('right'),'pad','Steer right')}
      ${s.rig===3?btn('hold-stop','Brake','pad stop')+btn('hold-go','Gas','pad gas'):''}
      ${s.rig===2?btn('rig-2',icon('reset'),'pad','Repeat drop'):''}
    </div>
  </div>`;
}


function racing(s){
  const game=s.mode===RACE||s.mode===SHOW;
  const show=s.mode===SHOW;
  const controls=tool('camera','camera','Camera (C)')+
    tool('telemetry','data','Telemetry (T)',check(s.telemetry))+
    tool('shell','body','Toggle shell (X)',check(!s.shell))+
    tool('slow','clock','Slow motion (V)',check(s.slow))+
    (show?'':tool('recover','reset','Recover (R)','recover'))+
    tool('pause','pause','Pause (Esc)');
  return `<div class="racing ${s.touch?'touch':''} ${s.telemetry?'data-on':''}">
    <div class="race-info">
      ${game?`<div><span class="eyebrow">Pos</span><strong id="rank"></strong><small>/ 5</small></div>`:''}
      <div><span class="eyebrow">Lap</span><strong id="lap"></strong><small>${s.mode===PRACTICE?'':'/ 3'}</small></div>
      <div class="timer"><span id="timer">0:00.000</span><small>BEST &nbsp;<b id="best">—</b></small></div>
    </div>
    <div class="race-tools">${controls}</div>
    <div class="banner" id="banner"></div>
    <div class="action-tip" id="action-tip"></div>
    <div id="notice"></div>
    <div class="race-map">${chart(s,true)}<span class="eyebrow">${tracks[s.track].name}</span></div>
    <div class="gauge">
      <div class="speed"><div id="speed"></div><span>KM/H</span></div>
      <div class="rev-bar"><i id="revs"></i></div>
      <div class="gauge-labels"><span id="motor">—</span><span id="battery">—</span></div>
    </div>
    ${show?`<div class="watching"><strong><i class="pulse"></i>Exhibition</strong>${btn('start','Take the wheel','quiet')}</div>`:
      `<div class="driving">${assistButton(s)}<span class="control-hint">${key('C','Camera')+key('T','Data')+key('X','Shell')+key('Y','Replay')}</span></div>`}
    ${s.telemetry?`<div class="instruments">${stats(s)}</div>`:''}
    ${!show?`<div class="mobile-drive">
      <div class="steer-pad" data-steer><span>${icon('left')}</span><i id="thumb"></i><span>${icon('right')}</span></div>
      <div class="pedals">${btn('hold-reverse','R','pad reverse','Reverse')+btn('hold-stop','Brake','pad stop')+btn('hold-go','Gas','pad gas')}</div>
    </div>`:''}
  </div>`;
}
function replay(s){
  return `<div class="replay">
    <header><div class="row">${back('Exit replay','exit-replay')}
      <h2>${display('Replay')}</h2></div>
      <div class="race-tools">
        ${tool('camera','camera','Cycle camera (C)')+
        tool('telemetry','data','Telemetry (T)',check(s.telemetry))+
        tool('shell','body','Toggle shell (X)',check(!s.shell))}
      </div>
    </header>
    ${s.telemetry?`<div class="instruments">${stats(s)}</div>`:''}
    <div class="replay-tools">
      <div class="row">${focuses(s)}
        ${s.frame[4]>1?btn('subject','#'+numbers[s.subject]+icon('right',14),'quiet driver','Follow another driver · '+names[s.subject]):''}
        ${s.landings.length?btn('landing','Landing'+icon('right',14),'quiet driver landing','Review next landing at ⅛ speed (J)'):''}
      </div>
      <div class="transport">
        ${tool('play',s.playing?'pause':'play','Play or pause')+tool('step','step','Advance one step (1/480 s)')}
        <div class="timeline">
          ${s.landings.map(t=>`<i style="left:${100*t/(s.tape.length-1)}%"></i>`).join('')}
          <input id="seek" type="range" step="0.125" min="0" max="${s.tape.length-1}" value="${s.seek}" aria-label="Seek replay">
        </div>
        <time id="at"></time>
        ${btn('rate',s.rate+'×','quiet rate','Playback speed')}
      </div>
    </div>
  </div>`;
}
function results(s) {
  const count=s.frame[4], player=record(s.frame);
  const title=count===1?'Finished':player[41]===1?'Victory':'Finish';
  const recap=Array.from({length:count},(_,i)=>({p:record(s.frame,i),i}))
    .sort((a,b)=>a.p[41]-b.p[41]).map(({p,i})=>{
      const result=p[40] ? timecode(p[40]) : '+'+Math.max(0,s.frame[2]*3-p[3]).toFixed(1)+' m';
      return `<div class="result-row ${i===0?'mine':''}">
        <span>${p[41]}</span><span><i style="background:${hex(s.teams[i])}"></i>${numbers[i]} ${names[i]}</span><span>${p[39]?timecode(p[39]):'—'}</span><b>${result}</b>
      </div>`;
    }).join('');
  return `<div class="shade"><section class="dialog results">
    <div class="eyebrow">${tracks[s.track].name} &nbsp; / &nbsp; ${modes[s.mode]}</div>
    <h2>${display(title,.91)}</h2>
    <div class="result-row result-head"><span>#</span><span>Driver</span><span>Best lap</span><span>Finish / gap</span></div>
    ${recap}
    <div class="podium">${s.newBest?'Personal best · ':''}Fastest lap &nbsp; <b>${timecode(player[39])}</b> &nbsp; / &nbsp; ${player[42]} resets</div>
    ${btn('restart',display('Race again')+icon('go',24),'primary')}
    <div class="secondary-row">${btn('replay',icon('play',17)+'Replay','secondary')+btn('home','Garage','secondary')}</div>
  </section></div>`;
}
function pauseMenu(s) {
  return `<div class="shade"><section class="dialog pause-menu">
    <div class="eyebrow">${tracks[s.track].name} &nbsp; / &nbsp; ${modes[s.mode]}</div>
    <h2>${display('Paused')}</h2>
    ${btn('resume',display('Resume')+icon('go',24),'primary')}
    <div class="secondary-row">${btn('restart',icon('reset',17)+'Restart','secondary')+btn('replay',icon('play',18)+'Replay','secondary')}</div>
    <div class="secondary-row">${btn('home','Garage','secondary')+btn('help',icon('keys',17)+'Controls','secondary')}</div>
    <div class="dialog-tools">${assistButton(s)}${universal(s,false)}</div>
  </section></div>`;
}
function help(s) {
  const pairs=[['W / ↑','Throttle'],['S / ↓','Brake, then reverse'],['A D / ← →','Steer'],['Space','Brake'],['E','Handbrake'],
    ['G','Change assist'],['R','Recover to track'],['C','Cycle camera'],['X','Remove body shell'],['T','Live telemetry'],['V / Shift','Toggle / hold slow motion'],
    ['L','Tire forces'],['Y','480 Hz replay'],
    ['J','Next landing in replay'],['Esc / P','Pause / resume'],['M / F','Sound / fullscreen'],['Drag · scroll','Orbit · zoom']];
  return `<div class="shade"><section class="dialog help">
    <div class="row"><h2>${display('Controls')}</h2>${tool('close-help','close','Close')}</div>
    <div class="binding-list">${pairs.map(([k,a])=>key(k,a)).join('')}</div>
    <p><b>Guided</b> follows the course while you set throttle and lane. <b>Sport</b> helps you corner. <b>Manual</b> gives you the wheel and full power.</p>
    <p>On a jump, tap the throttle to lift the nose or brake to bring it down. Use the workshop to see the suspension and tune the car.</p>
    <p>Gamepad · Left stick to steer, triggers for throttle and brake, Y for camera, X for recovery and Menu for pause.</p>
    ${btn('close-help','Got it','primary')}
  </section></div>`;
}
export function layout(s) {
  ui().innerHTML=s.help?help(s):s.replay?replay(s):s.mode===GARAGE?home(s):s.mode===BENCH?workshop(s):
    s.finished?results(s):s.paused?pauseMenu(s):racing(s);
  document.body.dataset.scene=s.replay?'replay':s.mode===GARAGE?'garage':s.mode===BENCH?'shop':'race';
  document.body.classList.toggle('touch',s.touch);
  ui().querySelectorAll('input[data-tune]').forEach(n=>range(n));
}
export function range(n) {
  n.style.setProperty('--pos',((+n.value-n.min)/(n.max-n.min)*100)+'%');
  if(n.dataset.tune!==undefined){
    const i=+n.dataset.tune;
    el('out'+i).textContent=n.value+' '+settings[i][1];
  }
}


function set(id, text) {
  const node=el(id);
  if(node && node.textContent!==text) node.textContent=text;
}
function glyph(id, number) {
  const node=el(id);
  if(node && node.dataset.current!==String(number)){
    node.innerHTML=display(number,.78);
    node.dataset.current=number;
  }
}
function telemetry(s,car) {
  if(!el('scope'))return;
  for(let i=0;i<4;i++){
    const w=wheel(car,i);
    set('travel'+i,(w[0]*1000).toFixed(1)+' mm');
    set('load'+i,w[6].toFixed(1)+' N');
    set('slip'+i,Math.round(w[8]*100)+'%');
    const bar=el('spring'+i);
    bar.style.transform='scaleX('+clamp(w[0]/.046)+')';
    bar.classList.toggle('limit',w[0]>.038);
  }
  set('rpm',Math.round(car[20])+' rpm');
  set('torque',car[25].toFixed(2)+' N·m');
  set('current',car[22].toFixed(1)+' V / '+car[21].toFixed(1)+' A');
  set('temp',car[23].toFixed(1)+' °C');
  set('traction',Math.round(car[30]*100)+'%');
  const lat=car[16]*(1-2*(car[5]**2+car[6]**2))+car[17]*2*(car[4]*car[5]+car[6]*car[7])+car[18]*2*(car[4]*car[6]-car[5]*car[7]);
  set('accel',(lat/9.81).toFixed(2)+' g');
  set('air',car[32].toFixed(2)+' s');
  if(s.selected>=0){
    const w=wheel(car,s.selected);
    const angle=n=>(n*180/Math.PI).toFixed(1)+'°';
    set('spin',Math.round(w[4]*30/Math.PI)+' rpm');
    set('steering',angle(w[2])+' / '+angle(w[3]));
    set('angle',angle(w[9]));
    set('tractionForce',w[10].toFixed(1)+' / '+w[11].toFixed(1)+' N');
    set('compression',w[12].toFixed(1)+' / '+w[13].toFixed(1)+' N');
    set('rate',Math.round(w[1]*1000)+' mm/s');
    set('tire',w[15].toFixed(1)+' °C');
  } else if(s.mode===BENCH && s.rig===3){
    const front=s.frame[12],rear=s.frame[14];
    const power=front*(wheel(car,0)[22]+wheel(car,1)[22])+rear*(wheel(car,2)[22]+wheel(car,3)[22]);
    set('dyno',((front+rear)*1.8).toFixed(1)+' km/h');
    set('watts',Math.round(power)+' W');
  }
  const cv=el('scope'), ctx=cv.getContext('2d');
  const {lines,first,last,count,max,peak,cursor}=s.plot();
  set('peak','Peak '+peak.toFixed(1)+(s.loadPlot?' N':' mm'));
  ctx.clearRect(0,0,510,128);
  ctx.strokeStyle='#ffffff25'; ctx.lineWidth=1;
  for(let i=0;i<=4;i++){
    ctx.beginPath();ctx.moveTo(0,i*31+.5);ctx.lineTo(510,i*31+.5);ctx.stroke();
  }
  for(let i=0;i<4;i++){
    ctx.lineWidth=s.selected===i?4.7:2.7;
    ctx.globalAlpha=s.selected<0||s.selected===i?1:.27;
    ctx.strokeStyle=['#ff6023','#ffad73','#4ac3dc','#adeeff'][i];
    ctx.beginPath();
    for(let j=first;j<=last;j++){
      ctx.lineTo(510*j/count,125-122*lines[i][j]/max);
    }
    ctx.stroke();
  }
  ctx.globalAlpha=1;
  if(s.replay){
    ctx.fillStyle='#ffde76';
    ctx.fillRect(clamp(510*cursor/count-1.5,0,507),0,3,128);
  }
}
export function instruments(s) {
  if(s.help || s.mode===GARAGE || ((s.finished||s.paused) && !s.replay))return;
  const frame=s.frame, car=record(frame,s.subject);
  telemetry(s,car);
  if(s.replay){
    const seek=el('seek');
    if(seek && !s.seeking){seek.value=String(s.seek); range(seek);}
    set('at',timecode(frame[5]===BENCH?frame[7]:frame[0]));
    return;
  }
  if(s.mode===BENCH)return;
  glyph('rank',car[41]);
  glyph('lap',s.mode===PRACTICE?car[36]+1:Math.min(3,car[36]+1));
  set('timer',timecode(frame[0]-car[37]));
  set('best',(s.best||car[39])?timecode(s.best||car[39]):'—');
  const speed=Math.hypot(car[8],car[9],car[10]);
  glyph('speed',pad(Math.round(speed*3.6)));
  el('revs').style.transform='scaleX('+clamp(car[20]/34000)+')';
  set('motor',Math.round(car[20])+' RPM');
  set('battery',car[22].toFixed(1)+' V');
  for(let i=0;i<frame[4];i++){
    const r=record(frame,i);
    const pos=s.map.pos(r[0],r[2]);
    el('pin'+i).setAttribute('cx',pos[0]);
    el('pin'+i).setAttribute('cy',pos[1]);
  }
  const banner=frame[1]>0?Math.ceil(frame[1]/50):(s.mode!==SHOW&&s.mode!==PRACTICE&&frame[0]<39?'GO':'');
  glyph('banner',banner);
  const tip=(frame[1]>0||frame[0]<260&&speed<.68)&&s.mode!==SHOW?
    (s.touch?'Hold GAS to launch':s.input.pad?'Hold RT to launch':'Hold W or ↑ to launch'):'';
  set('action-tip',tip);
  const jump=car[32]>.14?car[32].toFixed(2)+' s AIR':car[45]>.18&&car[44]>.98?car[44].toFixed(1)+' m JUMP':'';
  const notice=car[43]>0?'RECOVERED':s.slow||s.input.slow?'¼× SLOW MOTION':
    s.notice && performance.now()<s.noticeUntil?s.notice:car[36]&&frame[0]-car[37]<120?'LAP '+car[36]+'   '+timecode(car[38]):jump;
  set('notice',notice);
  if(el('thumb'))el('thumb').style.transform='translateX('+(-s.input.steer*98)+'%)';
}

