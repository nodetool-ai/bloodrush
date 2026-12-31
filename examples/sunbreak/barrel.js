import {loadGame,createRide} from "./sunbreak.mjs";
import {scene} from "./surf.js";

const $=q=>document.querySelector(q);
const canvas=$("canvas");
const url=new URL(location.href);
if(!url.searchParams.has("seed")){
  url.searchParams.set("seed",Math.floor(Math.random()*1e6));
  history.replaceState(null,"",url);
}
function fail(error){$("#tip").textContent=error.message;throw error;}
const e=await loadGame().catch(fail);
const {s,step,surface,mesh,foam}=createRide(e,Number(url.searchParams.get("seed"))>>>0);
const draw=await scene(canvas,mesh,foam).catch(fail);

function newSet(){
  url.searchParams.set("seed",(s.seed+1)>>>0);
  location.replace(url);
}
$("#set").onclick=newSet;
let paused=false,target=null,drive=0,duck=false,pop=false,carry=0;
const keys=new Set();
function pause(){
  paused=!paused;
  $("#pause").textContent=paused?"Resume":"Pause";
  keys.clear();target=null;duck=pop=false;drive=0;
}
$("#pause").onclick=pause;
window.onblur=()=>{if(!paused)pause();};
window.onkeydown=ev=>{
  if(ev.code==="Space"||ev.code.startsWith("Arrow"))ev.preventDefault();
  if(ev.repeat)return;
  if(ev.code==="KeyP"||ev.code==="Escape")pause();
  if(ev.code==="KeyR")newSet();
  if(!paused && ev.code==="KeyX")pop=true;
  keys.add(ev.code);
};
window.onkeyup=ev=>keys.delete(ev.code);

function aim(ev){
  // Absolute target across the wave, with a neutral strip for speed.
  target=(ev.clientX/innerWidth-.5)*7.4;
  const vertical=.5-ev.clientY/innerHeight;
  drive=Math.sign(vertical)*Math.max(0,Math.abs(vertical)-.09)*3.1;
}
canvas.onpointerdown=ev=>{canvas.setPointerCapture(ev.pointerId);aim(ev);};
canvas.onpointermove=ev=>{if(canvas.hasPointerCapture(ev.pointerId))aim(ev);};
canvas.onlostpointercapture=()=>{target=null;drive=0;};
$("#duck").onpointerdown=ev=>{ev.target.setPointerCapture(ev.pointerId);duck=true;};
$("#duck").onlostpointercapture=()=>{duck=false;};
$("#air").onpointerdown=()=>{if(!paused)pop=true;};
$("#air").onclick=ev=>{if(!ev.detail&&!paused)pop=true;};

function paint(){
  draw(s,surface());
  $("#tip").textContent=s.moveTime?s.move:s.bonus?"BARREL ×3":"";
  $("#air").disabled=!s.ready;
  $("output").textContent=Math.floor(s.score)+" pts";
  $("#speed").textContent=Math.round(s.speed*3.6)+" km/h";
}
let last=performance.now();
const held=(key,alt)=>keys.has(key)||keys.has(alt);
function frame(now){
  if(!paused){
    carry+=Math.min(.083,(now-last)/1000);
    const dir=+held("ArrowRight","KeyD")-held("ArrowLeft","KeyA");
    const throttle=+held("ArrowUp","KeyW")-held("ArrowDown","KeyS");
    while(carry>=1/60){
      step({steer:dir,target,tuck:duck||keys.has("Space"),drive:target===null?throttle:drive,jump:pop});
      pop=false;
      carry-=1/60;
    }
    paint();
  }
  last=now;requestAnimationFrame(frame);
}
window.onresize=paint;
paint();requestAnimationFrame(frame);
