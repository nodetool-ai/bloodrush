import {readFileSync} from "node:fs";
import assert from "node:assert/strict";
import {createRun,createRide,createFreeRide} from "./sunbreak.mjs";
const bytes=readFileSync(new URL("../../build/sunbreak/sunbreak.wasm",import.meta.url));
const mod=new WebAssembly.Module(bytes);
assert.deepEqual(WebAssembly.Module.imports(mod),[]);
const e=new WebAssembly.Instance(mod).exports;
e.__wasm_call_ctors?.();
assert.equal(e.sunbreak_new(3,1),0n);
function checkFoam(run,capacity=12288){
  const data=run.foam();
  assert(data.length>0 && data.length%8===0 && data.length<=capacity*8);
  assert(data.every(Number.isFinite));
  for(let i=0;i<data.length;i+=8){
    assert(data[i+2]>0 && data[i+3]>=0 && data[i+3]<=1);
    assert(data[i+5]>=0 && data[i+6]>=0 && data[i+6]<=1);
  }
  return data.slice();
}
function play(auto){
  const run=createRun(e);
  const {s,step}=run;
  while(!s.over){
    const z=s.scroll+s.riderZ;
    const ring=s.rings.find(r=>!r.done);
    const danger=s.rocks.some((r,i)=>i%2===0 && r.z-z>0 && r.z-z<8.5);
    step({target:auto?ring.x:null,jump:auto && danger});
    if(s.ticks%600===0) console.log(s.ticks,s.lives,s.score);
  }
  console.log(s.over,s.ticks,s.score,s.lives);
  assert(run.surface().every(Number.isFinite));
  checkFoam(run,2048);
  run.dispose();
  return s;
}
const idle=play(false);
assert.equal(idle.over,"WIPEOUT");
assert.equal(idle.score,200);
assert.equal(idle.ticks,533);
const active=play(true);
assert(active.score>idle.score);
assert.equal(active.ticks,active.duration);
assert.equal(active.score,30000);
assert.equal(active.lives,3);
const intro=createRun(e);
for(let i=0;i<270;i++)intro.step({demo:true});
assert.equal(intro.s.ticks,0);
assert.equal(intro.s.score,0);
assert.equal(intro.foam().length,0);
intro.dispose();

// Exercise the moving water window and both rail limits with the actual solver.
const ride=createRide(e);
let deepest=0, highest=0;
for(let tick=0;tick<720;tick++){
  const prev=ride.s.board[1];
  const turn=tick>=120 && tick<147 ? -1 : tick>=192 && tick<270 ? 1 : 0;
  ride.step({steer:turn,tuck:tick>=21 && tick<99});
  const state=ride.s;
  assert(state.offset>=0 && state.offset<1);
  assert(Math.abs(state.board[1]-prev)<.06, "board height jumped at tick "+tick);
  assert(Math.abs(state.track[0]-state.board[0])<1e-5);
  assert(state.track.every(Number.isFinite));
  if(tick===140) assert(state.track[0]<state.track[24]-.3, "missing wake in left carve");
  if(tick===230) assert(state.track[0]>state.track[24]+.3, "missing wake in right carve");
  const field=ride.surface();
  for(let i=0;i<field.length;i+=2){
    deepest=Math.min(deepest,field[i]);
    highest=Math.max(highest,field[i]);
  }
}
assert(deepest>-.55 && highest<.45, "persistent wave depression or spike");
assert(highest>.04 && deepest<-.08, "missing wake");
console.log("Barrel ride passed, Tide displacement in metres:",deepest,highest);

// Acceleration must change the section reached, not just the camera.
const fresh=seed=>createRide(e,seed);
const fast=fresh(2),slow=fresh(2),replay=fresh(2),other=fresh(3);
assert(fast.s.track.every(Number.isFinite));
assert.notDeepEqual(fast.s.swell,other.s.swell);
let peak=0,landings=0,barrel=0,open=0;
for(let t=0;t<245;t++){
  fast.step({drive:1});
  slow.step({drive:-1});
  replay.step({drive:1});
  other.step({steer:t<28?-1:1,jump:t===28});
  if(other.s.air>0) assert.equal(other.s.track[2],0);
  peak=Math.max(peak,other.s.air);
  if(other.s.landing===1) landings++;
  if(slow.s.swell[2]>4.85)barrel++;
  if(fast.s.swell[2]<3.2)open++;
}
assert(fast.s.travel-slow.s.travel>15);
assert(peak>.5 && landings===1 && other.s.ready);
assert(barrel>30 && open>30);
fast.surface();
replay.surface();
assert.deepEqual(fast.s,replay.s);
assert.deepEqual(checkFoam(fast),checkFoam(replay));
assert.deepEqual(fast.s.sections.slice(160,164),fast.s.swell);
console.log("Speed control, airborne wake, landing and seeded sections passed.");

for(const run of [fast,slow,replay,other])run.dispose();

// Turn past 360 degrees, change sea state in motion and land an aerial.
// The wake, waterline and camera must remain attached in every direction.
const free=createFreeRide(e), twin=createFreeRide(e);
const initialFoam=checkFoam(free);
let west=false,south=false,airborne=false;
for(let i=0;i<278;i++){
  const input={steer:i<230?1:0,drive:i<208?1:-1,high:i>180,jump:i===41,energy:1.49};
  free.step(input);twin.step(input);
  if(i%20===0)checkFoam(free);
  const s=free.s;
  west ||= s.trail[4]>.01;
  south ||= s.trail[5]>.01;
  airborne ||= s.air>.3;
  assert.equal(s.trail[3]===0,s.air>0 || s.speed===0);
  assert(s.eye.every(Number.isFinite));
  assert(s.board.every(Number.isFinite));
}
assert(west && south && airborne && free.s.ready && free.s.heading>2*Math.PI);
assert(free.s.high>.96 && free.s.speed<5 && free.s.energy>1.4);
const {map:mapA,...riderA}=free.s, {map:mapB,...riderB}=twin.s;
assert.deepEqual(riderA,riderB);
assert.deepEqual(mapA.land,mapB.land);
assert.deepEqual(free.surface(),twin.surface());
assert.deepEqual(checkFoam(free),checkFoam(twin));
assert.notDeepEqual(initialFoam,checkFoam(free));
console.log("Foam replay is independent of rendering frequency.");

console.log("Open Sea replay, turning, wake and landing passed.");

// The views refer to shared upload buffers. Copy before the next mesh call.
function validateMesh(run,kind,detail,stride){
  const {vertices,index}=run.mesh(kind,detail);
  assert(vertices.length>0 && vertices.length%stride===0 && vertices.every(Number.isFinite));
  assert(index.length>0 && index.length%3===0 && index.every(i=>i<vertices.length/stride));
  return {vertices:vertices.slice(),index:index.slice()};
}
for(const run of [free,ride]){
  const first=validateMesh(run,0,false,10);
  assert.equal(first.vertices.length,83400);
  assert.equal(first.index.length,44520);
  for(let i=0;i<15;i++)run.step({tuck:true,steer:-1});
  const next=validateMesh(run,0,false,10);
  assert.deepEqual(next.index,first.index);
  assert.notDeepEqual(next.vertices,first.vertices);
}
const island=free.s.map.near[0].index+1;
const low=validateMesh(free,island,false,4);
const high=validateMesh(free,island,true,4);
assert(high.index.length>low.index.length);
assert.deepEqual(high,validateMesh(twin,island,true,4));
const close=createFreeRide(e);
for(let i=0;i<60;i++)close.step({zoom:.48,look:1});
assert(Math.hypot(close.s.eye[0],close.s.eye[2])<2.6 && close.s.look>.99);
for(const run of [close,twin,free,ride])run.dispose();
console.log("Animated rider, island detail, seeded meshes and camera zoom passed.");
