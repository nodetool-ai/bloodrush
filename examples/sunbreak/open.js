import {loadGame,createFreeRide} from "./sunbreak.mjs";
import {ocean} from "./open-sea.js";
const $=q=>document.querySelector(q);
const canvas=$("canvas");

async function start(){
  const e=await loadGame();
  const seed=new URLSearchParams(location.search).get("seed")??7;
  const {s,step,surface,mesh,foam}=createFreeRide(e,Number(seed)>>>0);
  const draw=await ocean(canvas,mesh,foam);
  const conditions=[["Swell",1],["Wild",1.49],["Calm",.31]];
  const keys=new Set();
  let paused=false,high=false,jump=false,drag=null,mode=0,zoom=1;
  let last=performance.now(),carry=0;
  function pause(){
    paused=!paused;
    $("#pause").textContent=paused?"▶":"Ⅱ";
    $("#pause").ariaLabel=paused?"Resume":"Pause";
    $("#tip").textContent=paused?"PAUSED":"";
    keys.clear();drag=null;jump=false;
    last=performance.now();
  }
  function changeView(){
    high=!high;
    $("#view span").textContent=high?"Chase":"High view";
  }
  function changeSea(){
    mode=(mode+1)%conditions.length;
    $("#sea span").textContent=conditions[mode][0];
  }
  $("#tip").textContent="";
  $("#pause").onclick=pause;
  $("#view").onclick=changeView;
  $("#sea").onclick=changeSea;
  $("#air").onclick=()=>{if(!paused)jump=true;};
  window.onblur=()=>{if(!paused)pause();};
  window.onkeydown=ev=>{
    if(ev.code==="Space"||ev.code.startsWith("Arrow"))ev.preventDefault();
    if(ev.repeat)return;
    if(ev.code==="KeyP"||ev.code==="Escape")pause();
    if(ev.code==="KeyC")changeView();
    if(ev.code==="KeyV")changeSea();
    if(!paused && ev.code==="KeyX")jump=true;
    keys.add(ev.code);
  };
  window.onkeyup=ev=>keys.delete(ev.code);
  canvas.addEventListener("wheel",ev=>{
    if(paused||ev.ctrlKey||high)return;
    ev.preventDefault();
    const delta=ev.deltaY*(ev.deltaMode===1?16:ev.deltaMode===2?innerHeight:1);
    zoom=Math.max(.48,Math.min(1.42,zoom*Math.exp(.0013*delta)));
  },{passive:false});
  canvas.onpointerdown=ev=>{
    if(paused||drag)return;
    canvas.setPointerCapture(ev.pointerId);
    drag={x:ev.clientX,y:ev.clientY,steer:0,drive:0,look:0};
  };
  canvas.onpointermove=ev=>{
    if(!drag||!canvas.hasPointerCapture(ev.pointerId))return;
    if(ev.pointerType==="mouse")drag.look=(drag.x-ev.clientX)*Math.PI*2/innerWidth;
    else{
      drag.steer=(ev.clientX-drag.x)/66;
      drag.drive=(drag.y-ev.clientY)/82;
    }
  };
  canvas.onlostpointercapture=()=>{drag=null;};
  const directions=["N","NE","E","SE","S","SW","W","NW"];
  const ticks=Array.from({length:51},()=>{
    const el=document.createElement("i");
    $("#ticks").append(el);
    return el;
  });
  let anchor;
  function compass(){
    const bearing=s.yaw*24/Math.PI;
    const k=Math.floor(bearing);
    if(k!==anchor){
      anchor=k;
      ticks.forEach((el,i)=>{
        const d=k+i-25;
        el.style.left=(i-25)*8+"px";
        el.className=d%6===0?"main":"";
        el.textContent=d%6===0?directions[((d/6)%8+8)%8]:"";
      });
    }
    $("#ticks").style.transform="translateX("+((k-bearing)*8)+"px)";
  }
  function paint(){
    draw(s,surface());
    compass();
    $("#air").disabled=!s.ready;
    $("output").textContent=Math.round(s.speed*3.6);
    $("#meters").textContent=s.distance<1000?Math.floor(s.distance)+" M":(s.distance*.001).toFixed(2)+" KM";
  }
  const held=(a,b)=>keys.has(a)||keys.has(b);
  function frame(now){
    if(!paused){
      carry+=Math.min(.083,Math.max(0,(now-last)/1000));
      const steer=+held("ArrowRight","KeyD")-held("ArrowLeft","KeyA")+(drag?.steer||0);
      const drive=+held("ArrowUp","KeyW")-held("ArrowDown","KeyS")+(drag?.drive||0);
      while(carry>=1/60){
        step({steer,drive,tuck:keys.has("Space"),high,jump,zoom,look:drag?.look||0,energy:conditions[mode][1]});
        jump=false;carry-=1/60;
      }
      paint();
    }
    last=now;requestAnimationFrame(frame);
  }
  window.onresize=paint;
  paint();requestAnimationFrame(frame);
}
start().catch(e=>{$("#tip").textContent=e.message;console.error(e);});
