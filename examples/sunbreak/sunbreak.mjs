import {loadWasm, BloodMemory} from '../../platforms/web/wasm.mjs';

// Browser adapter for game.blood. One instance can host several independent rides.
export async function loadGame(){
  const instance=await loadWasm('./sunbreak.wasm');
  instance.exports.__wasm_call_ctors?.();
  return instance.exports;
}

function readReef(s,a){
  [s.x,s.vx,s.ticks,s.scroll,s.lives,s.score,s.combo,s.air,s.cooldown,s.invuln,s.speed]=a;
  s.over=a[11]?(s.lives?"FINISH":"WIPEOUT"):"";
  s.riderZ=a[16];s.duration=a[17];s.spacing=a[18];
  let at=19;
  function rows(n,decode){
    const rows=[];
    for(let i=0;i<n;i++,at+=3)rows.push(decode(a[at],a[at+1],a[at+2]));
    return rows;
  }
  s.rings=rows(a[12],(x,z,done)=>({x,z,done:!!done}));
  s.rocks=rows(a[13],(x,z,r)=>({x,z,r}));
  s.spray=rows(a[14],(x,z,life)=>({x,z,life}));
  s.notices=rows(a[15],(x,points,life)=>({x,life,text:points===0?"WIPEOUT":points===250?"AIR +250":"+"+points}));
}
function readOcean(s,a){
  [s.x,s.z,s.distance,s.heading,s.course,s.turn,s.energy,s.yaw,s.tilt,s.high,s.look,s.zoom]=a.subarray(16);
  s.offset[0]=a[15];s.offset[1]=a[31];
  s.waves.set(a.subarray(32,96));
  s.trail.set(a.subarray(96,224));
  if(s.map?.x===a[28] && s.map.z===a[29])return;
  const land=[],near=[];
  for(let index=0,k=224;index<a[30];index++,k+=7){
    const island={index,x:a[k],z:a[k+1],r:a[k+2],h:a[k+3],phase:a[k+4],id:a[k+5]};
    land.push(island);
    if(a[k+6])near.push(island);
  }
  s.map={x:a[28],z:a[29],land,near};
}
function readBarrel(s,a){
  [s.travel,s.lead,s.offset,s.score]=a.subarray(16);
  s.bonus=!!a[20];s.spray=a[21];
  s.move=a[22]?["","SNAP","CUTBACK","AIR"][a[22]]+" +"+a[23]:"";
  s.moveTime=a[24];
  s.swell.set(a.subarray(28,32));
  s.track.set(a.subarray(32,116));
}
export const createFreeRide=(e,seed=7)=>createGame(e,0,seed);
export const createRide=(e,seed=1)=>createGame(e,1,seed);
export const createRun=e=>createGame(e,2,0);

function createGame(e,mode,seed){
  const s={seed};
  const open=mode===0,barrel=mode===1,reef=mode===2;
  const fieldSize=144*96*(reef?4:2),stateSize=2048,sectionSize=1540;
  const floats=n=>new Float32Array(n);
  if(!reef)Object.assign(s,{board:floats(4),eye:floats(3)});
  if(open)Object.assign(s,{offset:floats(2),waves:floats(64),trail:floats(128)});
  if(barrel)Object.assign(s,{swell:floats(4),track:floats(84),sections:floats(sectionSize)});
  let handle=e.sunbreak_new(mode,seed);
  if(!handle)throw Error("Could not create ride");
  const memory=new BloodMemory(e);
  const alloc=size=>memory.alloc(size,1);
  const state=alloc(stateSize*8),field=alloc(fieldSize*4),sections=barrel?alloc(sectionSize*4):0;
  function snapshot(){
    if(!e.sunbreak_state(handle,state,stateSize))throw Error("Invalid ride");
    const a=new Float64Array(e.memory.buffer,state,stateSize);
    if(reef)return readReef(s,a);
    [s.time,s.speed,s.air,s.pitch,s.roll,s.bank,s.landing]=a;
    s.ready=!!a[7];
    s.board.set(a.subarray(8,12));s.eye.set(a.subarray(12,15));
    if(open)readOcean(s,a);else readBarrel(s,a);
  }
  function step({steer=0,drive=0,tuck=false,jump=false,high=false,demo=false,target=null,look=0,zoom=1,energy=1}={}){
    const flags=+tuck | (jump<<1) | (high<<2) | (demo<<3) | ((target!=null)<<4);
    if(!e.sunbreak_step(handle,steer,drive,flags,target??0,look,zoom,energy))throw Error("Sunbreak could not advance");
    snapshot();
  }
  // These streams are consumed by WebGL immediately. Recreate views after
  // each export because growth of WebAssembly memory invalidates old views.
  function surface(){
    if(!e.sunbreak_surface(handle,field,fieldSize))throw Error("Missing Tide field");
    if(barrel){
      if(!e.sunbreak_sections(handle,sections,sectionSize))throw Error("Missing sections");
      s.sections.set(new Float32Array(e.memory.buffer,sections,sectionSize));
    }
    return new Float32Array(e.memory.buffer,field,fieldSize);
  }
  let particles;
  function foam(){
    const capacity=(reef?2048:12288)*8;
    particles??=alloc(capacity*4);
    const count=e.sunbreak_foam(handle,particles,capacity);
    return new Float32Array(e.memory.buffer,particles,count*8);
  }
  let data,indices;
  function mesh(kind=0,detail=false){
    const capacity=120001,limit=65535;
    data??=alloc(capacity*4);
    indices??=alloc(limit*2);
    const count=e.sunbreak_mesh(handle,kind,detail,data,capacity,indices,limit);
    if(!count)throw Error("Missing Sunbreak mesh");
    const raw=new Float32Array(e.memory.buffer,data,capacity);
    const index=new Uint16Array(e.memory.buffer,indices,count);
    return {vertices:raw.subarray(1,1+raw[0]),indices:index,index};
  }
  function dispose(){
    if(!handle)return;
    e.sunbreak_drop(handle);handle=0n;
    memory.release();
  }
  snapshot();
  return {s,step,surface,mesh,foam,dispose};
}
