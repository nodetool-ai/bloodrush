import {record} from './racing.mjs';
import {clamp} from './matrix.mjs';

// Mechanical sound follows the simulated rotor and contact patches.
// The oscillator frequencies are proportional to shaft revolutions per
// second. No recordings, external samples, or background track.
export class MotorSound {
  async unlock() {
    if(!window.AudioContext) return;
    if(!this.ctx)this.connect(new AudioContext());
    if(this.ctx.state==='suspended') await this.ctx.resume().catch(()=>{});
  }
  // The capture tool routes the same engine into an OfflineAudioContext.
  connect(ctx) {
    this.ctx=ctx;
    this.output=ctx.createGain();
    this.output.gain.value=0;
    this.output.connect(ctx.destination);
    this.sources=[];
    for (const type of ['sine','triangle','sine','sine','sine','sine']) {
      const osc=ctx.createOscillator(), amp=ctx.createGain();
      osc.type=type;
      amp.gain.value=0;
      osc.connect(amp);amp.connect(this.output);osc.start();
      this.sources.push([osc,amp]);
    }
    const buffer=this.buffer=ctx.createBuffer(1,ctx.sampleRate*2,ctx.sampleRate);
    const noise=buffer.getChannelData(0);
    for(let i=0;i<noise.length;i++)noise[i]=Math.random()*2-1;
    this.terrain=this.noise('lowpass',820);
    this.scrub=this.noise('bandpass',2500);
    this.wind=this.noise('lowpass',330);
  }
  noise(type,frequency) {
    const ctx=this.ctx;
    const source=ctx.createBufferSource(),amp=ctx.createGain(),filter=ctx.createBiquadFilter();
    amp.gain.value=0;
    filter.type=type;filter.frequency.value=frequency;
    source.buffer=this.buffer; source.loop=true;
    source.connect(filter);filter.connect(amp);amp.connect(this.output);
    source.start();
    return {amp,filter};
  }
  impact(force,t) {
    const ctx=this.ctx;
    const noise=ctx.createBufferSource(),filter=ctx.createBiquadFilter(),amp=ctx.createGain();
    noise.buffer=this.buffer;filter.type='lowpass';filter.frequency.value=1370;
    amp.gain.setValueAtTime(.42*force,t);
    amp.gain.exponentialRampToValueAtTime(.0001,t+.129);
    noise.connect(filter);filter.connect(amp);amp.connect(this.output);
    noise.start(t,.26);noise.stop(t+.14);
    const thud=ctx.createOscillator(),volume=ctx.createGain();
    thud.frequency.setValueAtTime(145,t);
    thud.frequency.exponentialRampToValueAtTime(56,t+.096);
    volume.gain.setValueAtTime(.19*force,t);
    volume.gain.exponentialRampToValueAtTime(.0001,t+.12);
    thud.connect(volume);volume.connect(this.output);
    thud.start(t);thud.stop(t+.125);
  }
  beep(go,t=this.ctx?.currentTime) {
    if(!this.ctx)return;
    const ctx=this.ctx;
    const beep=ctx.createOscillator(),volume=ctx.createGain();
    beep.frequency.value=go?1395:787;
    volume.gain.setValueAtTime(.103,t);
    volume.gain.exponentialRampToValueAtTime(.0001,t+(go?.54:.19));
    beep.connect(volume);volume.connect(this.output);
    beep.start(t);beep.stop(t+.55);
  }
  mute() {
    if(this.ctx)this.output.gain.setTargetAtTime(0,this.ctx.currentTime,.018);
  }
  update(frame,index,rate,t=this.ctx?.currentTime) {
    if(!this.ctx)return;
    const p=record(frame,index);
    const speed=Math.hypot(p[8],p[9],p[10]),drive=Math.abs(p[26]);
    const pitch=(.38+.62*rate)*p[20]/60;
    const load=clamp(Math.abs(p[25])/4.7);
    const tone=clamp(p[20]/1800);
    const set=(param,value,k=.034)=>param.setTargetAtTime(value,t,k);
    set(this.output.gain,.69);
    const motor=(i,f,v)=>{
      const [osc,amp]=this.sources[i];
      set(osc.frequency,clamp(f,32,11500),.019);
      set(amp.gain,v);
    };
    motor(0,pitch*2+78,.054*tone*(.25+.75*drive));
    motor(1,pitch*.755+46,.076*tone*(.36+.64*load));
    motor(2,pitch*5.15+136,.022*tone*(.17+.83*load));
    motor(3,pitch*1.04+122,.034*tone);
    let rivals=0,nearest=10,rpm=0;
    for(let i=0;i<frame[4];i++){
      if(i===index)continue;
      const r=record(frame,i);
      const dist=Math.hypot(p[0]-r[0],p[1]-r[1],p[2]-r[2]);
      if(dist<nearest){nearest=dist; rpm=r[20];rivals=.023*clamp(rpm/4000)/(.61+dist);}
    }
    motor(4,rpm/30+89,rivals);
    motor(5,rpm/84+105,rivals);
    const rolling=clamp(speed/8)*p[46]*.25;
    set(this.terrain.filter.frequency,275+60*speed);
    set(this.terrain.amp.gain,rolling*(.146+.13*p[35]));
    set(this.wind.amp.gain,.115*clamp(speed/17));
    set(this.scrub.amp.gain,.112*rolling*clamp(p[34]-.32)*1.3);
    set(this.scrub.filter.frequency,1420+74*speed);
    if((p[33]>.41 || this.air>.054 && p[46]>0) && (!this.hit || t-this.hit>.16)){
      this.impact(clamp(p[33]*.31+(this.air||0)*1.35+.14),t);
      this.hit=t;
    }
    this.air=p[32];
    const count=Math.ceil(frame[1]/50);
    if(this.count>count || count===3&&this.count!==count)this.beep(count===0,t);
    this.count=count;
  }
}
