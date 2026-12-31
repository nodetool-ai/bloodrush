import {record, wheel} from './blood.mjs';
import {project, norm, cross, sub, add, scale, clamp} from '../../platforms/web/matrix.mjs';

// Draw vectors on top of the exact 3D tyre patch. The three directions
// are resolved in contact space, so banking and steering move the axes.
export class ForceDisplay {
  constructor() {
    this.canvas=document.createElement('canvas');
    this.canvas.id='forces';
    this.ctx=this.canvas.getContext('2d');
    this.canvas.hidden=true;
    document.getElementById('view').after(this.canvas);
  }
  show(s,renderer) {
    const {canvas,ctx}=this;
    const visible=s.forces && !s.help && (s.replay || (!s.finished && !s.paused));
    canvas.hidden=!visible;
    if(!visible)return;
    const width=innerWidth,height=innerHeight,dpr=Math.min(2,devicePixelRatio);
    if(canvas.width!==Math.round(width*dpr)||canvas.height!==Math.round(height*dpr)){
      canvas.width=Math.round(width*dpr);
      canvas.height=Math.round(height*dpr);
    }
    ctx.setTransform(dpr,0,0,dpr,0,0);
    ctx.clearRect(0,0,width,height);
    const screen=p=>{
      const pos=project(renderer.cam.vp,p);
      if(!pos||Math.abs(pos[0])>2||Math.abs(pos[1])>2)return null;
      return [(1+pos[0])*width*.5,(1-pos[1])*height*.5];
    };
    const car=record(s.frame,s.subject);
    // Keep the relative forces legible during a hard landing. One shared
    // scale prevents a 30 N and a 130 N arrow from hitting the same cap.
    let largest=0;
    for(let i=0;i<4;i++){
      const w=wheel(car,i);
      largest=Math.max(largest,w[6],Math.abs(w[10]),Math.abs(w[11]));
    }
    const metresPerNewton=Math.min(.009,.15/Math.max(1,largest));
    const depth=i=>Math.hypot(...sub(renderer.hubs.slice(i*3,i*3+3),renderer.cam.eye));
    const order=[0,1,2,3].sort((a,b)=>depth(b)-depth(a));
    ctx.lineJoin='round';
    ctx.lineCap='round';
    for (const i of order) {
      if(s.selected>=0 && s.selected!==i)continue;
      const w=wheel(car,i);
      const p=[...w.subarray(16,19)], center=renderer.hubs.slice(i*3,i*3+3);
      const normal=norm(sub(center,p));
      const f=renderer.axes[i];
      const left=norm(cross(normal,f)), forward=norm(cross(left,normal));
      const start=screen(p);
      if(!start)continue;
      const [x,y]=start;
      ctx.shadowColor='#080a0c';
      ctx.shadowBlur=5;
      const arrow=(axis,value,color)=>{
        if(Math.abs(value)<.08)return;
        const end=screen(add(p,scale(axis,value*metresPerNewton)));
        if(!end)return;
        const [u,v]=end;
        const angle=Math.atan2(v-y,u-x);
        const size=clamp(Math.hypot(v-y,u-x)*.29,3.8,10);
        ctx.beginPath();
        ctx.moveTo(x,y);ctx.lineTo(u,v);
        ctx.lineTo(u-size*Math.cos(angle-.46),v-size*Math.sin(angle-.46));
        ctx.moveTo(u,v);ctx.lineTo(u-size*Math.cos(angle+.46),v-size*Math.sin(angle+.46));
        ctx.strokeStyle='#101418a8';ctx.lineWidth=5.1;ctx.stroke();
        ctx.strokeStyle=color;ctx.lineWidth=2.7;ctx.stroke();
      };
      arrow(normal,w[6],'#ffcf39');
      arrow(forward,w[10],'#6ff58c');
      arrow(left,w[11],'#45ddf6');
      ctx.fillStyle=w[6]<.01?'#ff8c48':'#fff';
      ctx.beginPath();ctx.arc(x,y,3.3,0,2*Math.PI);ctx.fill();
      if(width>670||s.selected>=0){
        const label=w[6]<.01?'AIR':w[6].toFixed(1)+' N';
        ctx.font='bold 11px "Liberation Mono", monospace';
        ctx.textAlign='center';
        ctx.fillStyle='#101217df';
        ctx.fillRect(x-25,y+8,50,18);
        ctx.fillStyle='#fff9eb';
        ctx.fillText(label,x,y+21);
      }
    }
  }
}
