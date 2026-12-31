import {clamp} from '../../platforms/web/matrix.mjs';
import {GARAGE, BENCH} from './blood.mjs';

export class Input {
  constructor(s, action, unlock, invalidate, pickWheel) {
    this.keys=new Set();
    this.touchKeys=new Map();
    this.pointers=new Map();
    this.pad=false;this.steer=0;this.slow=false;
    const canvas=document.getElementById('view');
    this.clear=()=>{
      this.keys.clear();
      this.touchKeys.clear();
      this.pointers.clear();
      this.thumb=0;this.analog=0;
      this.touching=false;
      this.press=null;
      this.slow=false;
      this.recover=false;
      document.querySelectorAll('.pressed').forEach(el=>el.classList.remove('pressed'));
    };
    this.clear();
    const shortcuts={
      KeyM:'sound',KeyF:'fullscreen',Slash:'help',KeyC:'camera',KeyV:'slow',
      KeyT:'telemetry',KeyX:'shell',KeyG:'assist',KeyR:'recover',KeyP:'pause',
      KeyB:'shop', KeyH:'help',Escape:'escape',Enter:'start',KeyY:'replay',KeyL:'forces',KeyJ:'landing',
      Digit1:'cam-0',Digit2:'cam-1',Digit3:'cam-2',Digit4:'cam-3',
    };
    const driving=['KeyW','KeyS','KeyA','KeyD','ArrowLeft','ArrowRight','ArrowUp','ArrowDown',
      'ShiftLeft','ShiftRight','KeyE','Space'];
    window.addEventListener('keydown',e=>{
      if(e.metaKey||e.ctrlKey||e.altKey)return;
      if(e.target.matches?.('input[type="range"]') && ['ArrowLeft','ArrowRight','ArrowUp','ArrowDown'].includes(e.code))return;
      if(e.target.matches?.('button:focus-visible') && ['Enter','Space'].includes(e.code))return;
      const code=e.code;
      if(!shortcuts[code] && !driving.includes(code))return;
      e.preventDefault();
      if(e.repeat)return;
      unlock();
      if(s.help){if(['Escape','KeyH','Slash','Enter'].includes(code))action('close-help');return;}
      this.keys.add(code);
      if(s.replay && code==='Space') {action('play');return;}
      if(s.replay && code==='ArrowRight') {action('step');return;}
      if(s.replay && code==='ArrowLeft') {action('rewind');return;}
      if(s.mode===GARAGE && ['ArrowLeft','ArrowRight'].includes(code)){
        action(code==='ArrowLeft'?'prev':'next');return;
      }
      if(s.mode===BENCH && code==='KeyR'){action('rig-2');return;}
      if(shortcuts[code])action(shortcuts[code]);
    });
    window.addEventListener('keyup',e=>this.keys.delete(e.code));
    window.addEventListener('pointerdown',e=>{
      if(!e.isTrusted)return;
      unlock();
      if(e.pointerType==='touch'&&!s.touch){
        s.touch=true;
        document.body.classList.add('touch');
        document.querySelector('.racing')?.classList.add('touch');
      }
    },{capture:true});
    const ui=document.getElementById('ui');
    // Camera and telemetry toggles rebuild the HUD. Capture on the
    // persistent container and keep any fingers already on the controls.
    this.rebind=()=>{
      for(const [id,button] of this.touchKeys){
        const steer=button.hasAttribute('data-steer');
        const selector=steer?'[data-steer]':'[data-action="'+button.dataset.action+'"]';
        const replacement=ui.querySelector(selector);
        if(replacement){
          this.touchKeys.set(id,replacement);
          replacement.classList.add('pressed');
        }else{
          if(steer)this.thumb=0;
          this.touchKeys.delete(id);
        }
      }
    };
    ui.addEventListener('click',e=>{
      const button=e.target.closest('button');
      if(!button || button.dataset.action.startsWith('hold-'))return;
      button.blur();
      action(button.dataset.action);
    });
    const setThumb=(e,el)=>{
      const rect=el.getBoundingClientRect();
      this.thumb=clamp((.5-(e.clientX-rect.x)/rect.width)*2.65,-1,1);
    };
    ui.addEventListener('pointerdown',e=>{
      const button=e.target.closest('[data-steer],button[data-action^="hold-"]');
      if(!button)return;
      e.preventDefault();
      ui.setPointerCapture(e.pointerId);
      this.touchKeys.set(e.pointerId,button);
      button.classList.add('pressed');
      if(button.hasAttribute('data-steer'))setThumb(e,button);
    });
    ui.addEventListener('pointermove',e=>{
      const btn=this.touchKeys.get(e.pointerId);
      if(btn?.hasAttribute('data-steer'))setThumb(e,btn);
    });
    const release=e=>{
      if(this.press?.id===e.pointerId){
        const hit=e.type==='pointerup'&&(s.replay||s.mode===BENCH);
        this.press=null;
        if(hit)pickWheel(e.clientX,e.clientY);
      }
      const button=this.touchKeys.get(e.pointerId);
      button?.classList.remove('pressed');
      if(button?.hasAttribute('data-steer'))this.thumb=0;
      this.touchKeys.delete(e.pointerId);
      this.pointers.delete(e.pointerId);
      if(!this.pointers.size)this.touching=false;
    };
    for(const ev of ['pointerup','pointercancel','lostpointercapture'])window.addEventListener(ev,release);
    canvas.addEventListener('contextmenu',e=>e.preventDefault());
    canvas.addEventListener('wheel',e=>{
      if(s.help || s.finished&&!s.replay || s.paused&&!s.replay)return;
      e.preventDefault();
      s.zoom=clamp(s.zoom*Math.exp(e.deltaY*.00074),s.view>=4?.49:.73,1.96);
      invalidate();
    },{passive:false});
    canvas.addEventListener('pointerdown',e=>{
      canvas.setPointerCapture(e.pointerId);
      this.touching=true;
      this.press=!this.pointers.size?{id:e.pointerId,x:e.clientX,y:e.clientY}:null;
      this.pointers.set(e.pointerId,[e.clientX,e.clientY]);
    });
    canvas.addEventListener('pointermove',e=>{
      const last=this.pointers.get(e.pointerId);
      if(!last)return;
      if(this.press && Math.hypot(this.press.x-e.clientX,this.press.y-e.clientY)<5)return;
      this.press=null;
      const dx=e.clientX-last[0], dy=e.clientY-last[1];
      if(this.pointers.size===2) {
        const [other]=[...this.pointers].filter(([i])=>i!==e.pointerId);
        const point=other[1];
        const d=Math.hypot(last[0]-point[0],last[1]-point[1]);
        const l=Math.hypot(e.clientX-point[0],e.clientY-point[1]);
        s.zoom=clamp(s.zoom*d/Math.max(1,l),s.view>=4?.49:.73,1.94);
      } else {
        if(s.view<4) {
          if(s.replay)action('cam-4');
          else if(!s.paused && !s.finished) {
            s.returnView=s.view; s.view=4; s.az=Math.PI; s.el=.32;
            s.zoom=1.86;
          }
        }
        s.az-=dx*4.2/innerWidth;
        s.el=clamp(s.el+dy*2.85/innerHeight,.065,1.496);
      }
      this.pointers.set(e.pointerId,[e.clientX,e.clientY]);
      s.orbitTime=performance.now();
      invalidate();
    });
    window.addEventListener('blur',this.clear);
    this.action=action;
    this.previousPad=[];
  }
  gamepad(s) {
    const p=navigator.getGamepads?.().find(p=>p?.connected);
    this.pad=!!p;
    if(!p){this.previousPad=[];return;}
    const down=p.buttons.map(b=>b.pressed);
    const press=i=>down[i]&&!this.previousPad[i];
    if(press(9))this.action(s.mode===GARAGE?'start':'pause');
    if(press(0)&&s.mode===GARAGE)this.action('start');
    if(press(1))this.action('escape');
    if(press(3))this.action('camera');
    if(press(2))this.action('recover');
    if(press(4))this.action(s.mode===GARAGE?'prev':'shell');
    if(press(5))this.action(s.mode===GARAGE?'next':'telemetry');
    this.previousPad=down;
    return p;
  }
  sample(s,dt) {
    const p=this.gamepad(s);
    const key=(a,b)=>this.keys.has(a)||this.keys.has(b);
    const buttons=[...this.touchKeys.values()].map(b=>b.dataset.action);
    const held=name=>buttons.includes('hold-'+name);
    const left=key('KeyA','ArrowLeft')||held('left');
    const right=key('KeyD','ArrowRight')||held('right');
    const steering=+left-+right;
    const rate=steering===0||steering*this.analog<0?9.8:5.7;
    this.analog+=clamp(steering-this.analog,-dt*rate,dt*rate);
    const stick=-(p?.axes[0]||0);
    const turn=Math.sign(stick)*clamp((Math.abs(stick)-.105)/.895);
    this.steer=clamp(this.analog+this.thumb+turn,-1,1);
    this.slow=key('ShiftLeft','ShiftRight');
    const go=key('KeyW','ArrowUp')||held('go');
    const reverse=key('KeyS','ArrowDown')||held('reverse');
    const drive=Math.max(+go,p?.buttons[7]?.value||0)-+reverse;
    const brake=Math.max(+(this.keys.has('Space')||held('stop')),p?.buttons[6]?.value||0);
    return {drive,brake,steer:this.steer,hand:this.keys.has('KeyE')||!!p?.buttons[0]?.pressed};
  }
}
