import {loadGame,createRun} from "./sunbreak.mjs";
import {waterView} from "../../platforms/web/water-view.mjs";
const $=q=>document.querySelector(q);
const canvas=$("#play"), c=canvas.getContext("2d");
const [e,render]=await Promise.all([
  loadGame(),waterView(document.querySelector("canvas"),144,96,{shoreWidth:31})
]).catch(error=>{
  $("#detail").textContent=error.message;
  throw error;
});
let run=createRun(e), mode="intro", target=null, jump=false, carry=0;
let best=0;
try { best=Number(localStorage.sunbreakBest)||0; } catch {}
const keys=new Set();
function panel(state){
  mode=state;
  target=null; jump=false; keys.clear(); carry=0;
  $("#modal").hidden=state==="ride";
  $("header").hidden=$("footer").hidden=state!=="ride";
  if(state==="ride") return;
  const {s}=run;
  if(state==="end"){
    best=Math.max(best,s.score);
    try { localStorage.sunbreakBest=best; } catch {}
  }
  $("h1").textContent=state==="intro"?"SUNBREAK":state==="pause"?"PAUSED":s.over;
  $("#detail").innerHTML=state==="end"?
    s.score+" POINTS &nbsp; / &nbsp; "+(s.ticks/60).toFixed(1)+" SEC<br>Chain gold rings for up to 5× points.":
    "Chase gold rings. Jump rocks. Survive 60s.<br>← → or drag to carve · Space or Jump for air";
  $("#best").textContent="BEST  "+String(best).padStart(6,"0");
  $("#start").textContent=state==="intro"?"RIDE NOW":state==="pause"?"RESUME":"RIDE AGAIN";
  $("#start").disabled=false;
}
function start(){
  if(mode!=="pause"){run.dispose();run=createRun(e);}
  panel("ride");
  document.activeElement.blur();
  draw();
}
$("#start").onclick=start;
$("#pause").onclick=()=>panel("pause");
$("#jump").onpointerdown=()=>{jump=true;};
$("#jump").onclick=ev=>{if(!ev.detail)jump=true;};
function aim(ev){
  const box=canvas.getBoundingClientRect();
  target=(ev.clientX-box.left)*144/box.width;
}
canvas.onpointerdown=ev=>{canvas.setPointerCapture(ev.pointerId);aim(ev);};
canvas.onpointermove=ev=>{if(canvas.hasPointerCapture(ev.pointerId))aim(ev);};
canvas.onlostpointercapture=()=>{target=null;};
window.onkeydown=ev=>{
  if(ev.repeat)return;
  if(["ArrowLeft","ArrowRight","Space"].includes(ev.code))ev.preventDefault();
  if(ev.code==="Escape"||ev.code==="KeyP"){
    if(mode==="ride")panel("pause");else if(mode==="pause")start();
  }else if(mode!=="ride"){
    if(ev.code==="Enter"||ev.code==="Space")start();
  }else if(ev.code==="Space") jump=true;
  else keys.add(ev.code);
};
window.onkeyup=ev=>keys.delete(ev.code);
window.onblur=()=>{if(mode==="ride")panel("pause");};
function ellipse(x,y,w,h,fill,stroke,width=2){
  c.beginPath();c.ellipse(x,y,w,h,0,0,Math.PI*2);
  if(fill){c.fillStyle=fill;c.fill();}
  if(stroke){c.lineWidth=width;c.strokeStyle=stroke;c.stroke();}
}
function line(col,w,...points){
  c.beginPath();c.moveTo(points[0],points[1]);
  for(let i=2;i<points.length;i+=2)c.lineTo(points[i],points[i+1]);
  c.lineCap=c.lineJoin="round";c.lineWidth=w;c.strokeStyle=col;c.stroke();
}
function rider(s){
  const lift=Math.sin(s.air*Math.PI/40);
  c.save();
  c.translate(s.x*10+5,s.riderZ*10+5);
  ellipse(7+lift*20,8+lift*40,13,39,"#00273477");
  c.translate(0,-lift*28);
  c.rotate(-s.vx*.83+Math.PI*2*s.air/40);
  c.scale(1+lift*.45,1+lift*.45);
  if(s.invuln%12>6)c.globalAlpha=.48;
  const ink="#092332",skin="#e28c57";
  ellipse(0,0,13,43,"#fff4d5",ink,3);
  line("#ff5b29",6,0,-38,0,38);
  line(ink,8,-5,-16,8,-9,0,1,-9,9,5,14);
  line(skin,5,-5,-16,8,-9,0,1,-9,9,5,14);
  line(ink,15,3,-7,-3,3);
  const reach=24*s.vx;
  line(ink,8,-31,-5+reach,-17,-7,0,1,16,6,31,11-reach);
  line(skin,5,-31,-5+reach,-17,-7,0,1,16,6,31,11-reach);
  line("#ff4824",14,-9,-3,2,1,10,4);
  ellipse(-3,6,9,10,skin,ink);
  ellipse(-3,3,9,8,"#321e25");
  line("#ffdc49",3,-11,6,4,8);
  c.restore();
}
// Cache the palm canopy so the banks scroll with the simulated terrain.
function palm(){
  const sprite=document.createElement("canvas");
  sprite.width=sprite.height=240;
  const g=sprite.getContext("2d");
  g.translate(120,120);
  for(let i=0;i<13;i++){
    g.rotate(2.4);
    const length=102-i*3;
    for(let j=0;j<21;j++){
      const x=j*length/21, w=15*Math.sin(j/21*Math.PI)**.65;
      for(const side of [-1,1]){
        g.beginPath();
        g.moveTo(x,0);
        g.lineTo(x+10+5*Math.sin(j),side*w);
        g.lineTo(x+6,0);
        g.fillStyle=side<0?["#19866a","#229e68","#66ba51"][i%3]:["#09564d","#136948","#378d43"][i%3];
        g.fill();
      }
    }
    g.fillStyle="#aacf57";g.fillRect(0,-1,length*.85,1.4);
  }
  return sprite;
}
const canopy=palm();
function banks(scroll){
  for(let i=Math.floor(scroll/14)-1;i<scroll/14+9;i++){
    for(const side of [-1,1]){
      const seed=i*17+side;
      const x=720+side*(492+Math.cos(seed*9)*67);
      const y=(i*14-scroll+side*4)*10;
      c.save();
      c.translate(x,y);
      c.rotate(seed);
      const scale=1+Math.sin(seed)*.29;
      c.scale(scale,scale);
      c.shadowColor="#02272788";c.shadowOffsetX=14;c.shadowOffsetY=19;c.shadowBlur=6;
      c.drawImage(canopy,-120,-120);
      c.restore();
    }
  }
}
// Use several irregular fleck patterns so the overhead view keeps the
// smaller clusters distinct. Fade them against the depth of the reef.
const bubbles=Array.from({length:6},(_,k)=>{
  const sprite=document.createElement("canvas");
  sprite.width=sprite.height=32;
  const brush=sprite.getContext("2d");
  const halo=brush.createRadialGradient(16,16,0,16,16,15);
  halo.addColorStop(0,"#c4fafaa4");
  halo.addColorStop(1,"#b6f8ff00");
  brush.fillStyle=halo;
  brush.fillRect(0,0,32,32);
  for(let i=0;i<24;i++){
    const t=i*2.4+k,r=6+6*Math.cos(23*i+k);
    brush.beginPath();
    brush.arc(16+r*Math.sin(t),16+r*Math.cos(t),1.9+1.4*Math.cos(9*i+k),0,Math.PI*2);
    brush.fillStyle=i%3?"#edffffdf":"#acdfeb87";
    brush.fill();
  }
  return sprite;
});
function drawFoam(s,foam,field){
  const scale=10/s.spacing;
  c.save();
  for(let i=0;i<foam.length;i+=8){
    const x=foam[i]*scale,y=foam[i+1]*scale,d=foam[i+2]*scale*.79;
    const u=Math.floor(x/10),v=Math.floor(y/10+s.scroll%1);
    if(u<0||u>=144||v<0||v>=96)continue;
    const wet=Math.min(1,field[4*(u+144*v)+1]*8);
    if(wet<=0)continue;
    c.globalAlpha=foam[i+3]*wet;
    const sprite=bubbles[Math.floor(foam[i+4]*bubbles.length)%bubbles.length];
    c.drawImage(sprite,x-d*.5,y-d*.5,d,d);
  }
  c.restore();
}
function draw(){
  const {s}=run;
  const foam=run.foam(),field=run.surface();
  render(field,s.ticks,s.scroll%1,Math.floor(s.scroll));
  c.clearRect(0,0,1440,960);
  drawFoam(s,foam,field);
  banks(s.scroll);
  for(const r of s.rings){
    const y=(r.z-s.scroll)*10+5,x=r.x*10+5;
    if(r.done||y<0||y>1020)continue;
    const h=29+3*Math.sin(s.ticks*.09);
    ellipse(x,y+5,37,h,null,"#063345a6",12);
    ellipse(x,y,37,h,null,"#ff9322",10);
    ellipse(x,y-2,37,h,null,"#ffdf31",7);
    ellipse(x,y-4,36,h,null,"#fff7aa",2);
    line("#fffdd5",4,x+21,y-22,x+37,y-22);
    line("#fffdd5",4,x+29,y-30,x+29,y-14);
  }
  for(const p of s.spray)ellipse(p.x*10,p.z*10,p.life*.18,p.life*.23,"#eaffffae");
  rider(s);
  c.textAlign="center";c.font="italic 1000 31px Arial";c.lineWidth=6;
  for(const p of s.notices){
    const y=185+p.life*1.35;
    c.strokeStyle="#092f40";c.strokeText(p.text,p.x*10,y);
    c.fillStyle="#fff6ad";c.fillText(p.text,p.x*10,y);
  }
  $("#score").textContent=String(s.score).padStart(5,"0")+(s.combo>1?" ×"+s.combo:"");
  $("#clock").textContent=Math.ceil((s.duration-s.ticks)/60)+"s";
  $("#hearts").textContent="♥".repeat(s.lives);
  $("#jump").disabled=!!s.cooldown;
  $("#jump").textContent=s.cooldown?(s.cooldown/60).toFixed(1)+"s":"JUMP";
}
let last=performance.now();
function frame(now){
  if(mode==="ride"||mode==="intro"){
    carry+=Math.min(.08,(now-last)/1000);
    while(carry>=1/60){
      carry-=1/60;
      const dir=Number(keys.has("ArrowRight")||keys.has("KeyD"))-
        Number(keys.has("ArrowLeft")||keys.has("KeyA"));
      run.step({steer:dir,target,jump,demo:mode==="intro"});
      jump=false;
      if(mode==="ride" && run.s.over){panel("end");break;}
    }
    draw();
  }
  last=now;requestAnimationFrame(frame);
}
panel("intro");draw();requestAnimationFrame(frame);
