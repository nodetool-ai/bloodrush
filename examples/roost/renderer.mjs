import {PARTS, GARAGE, BENCH, record} from './blood.mjs';
import {printLayers, bodyArt} from './graphics.mjs';
import * as shader from './shaders.mjs';
import {cameraFrame, perspective, ortho, norm, color, sub, pickSphere, dampView} from '../../platforms/web/matrix.mjs';
import {visible, planes, upload, paletteTexture, noiseTexture, imageTexture} from '../../platforms/web/gl.mjs';
import {ForwardRenderer} from '../../platforms/web/forward.mjs';
import {ContactTrails} from '../../platforms/web/trails.mjs';

export const PAINTS = [0xff4b0d, 0x13bced, 0xc3ee19, 0xe82f62, 0xf0f0e2, 0x9474ff];
const units = {bones:0,depthMap:1,parkMap:2,noiseMap:3,prints:4,art:5,mirrorMap:6,scene:7,sceneZ:8};

export class Renderer extends ForwardRenderer {
  constructor(canvas, game) {
    super(canvas,shader,units);
    this.game=game;
    const gl=this.gl;
    this.smooth=null;
    this.dirt=new ContactTrails(gl,units,(a,b)=>game.trails(a,b),5);
    this.textures=[noiseTexture(gl,units.noiseMap),imageTexture(gl,units.art,bodyArt()),
      imageTexture(gl,units.prints,printLayers())];
    this.palette=paletteTexture(gl,units.bones,PARTS*6);
    this.player=upload(gl,game.mesh(0));
    this.opponent=upload(gl,game.mesh(1));
    this.farCar=upload(gl,game.mesh(8));
    this.platform=upload(gl,game.mesh(2));
    this.rollers=upload(gl,game.mesh(7));
  }
  release(){
    for(const mesh of [this.player,this.opponent,this.farCar,this.platform,this.rollers,...(this.terrain||[])])mesh.release();
    for(const tex of this.textures)this.gl.deleteTexture(tex);
    this.palette.release();
    this.dirt.release();
    super.release();
  }
  camera(frame, opts, studio) {
    const aspect=this.w/this.h;
    const cam=this.game.camera(frame,opts);
    const key=[frame[5],opts.view,opts.index,record(frame,opts.index)[42]].join(':');
    const vehicle=record(frame,opts.index);
    const follow=!studio && opts.view===0;
    this.smooth=dampView(follow?this.smooth:null,cam,vehicle,key,frame[0],opts.dt,
      Math.min(1,.37+.31*Math.abs(vehicle[9])));
    const f=cameraFrame(cam.slice(0,3),cam.slice(4,7),cam.slice(8,11));
    const fov=cam[3];
    return perspective(f,fov,aspect,opts.shift||[0,0],studio?.006:.012,studio?8:198);
  }
  vehicles(frame, pass, opts, frustum=null) {
    const depth=pass===this.depth;
    const shop=frame[5]===GARAGE || frame[5]===BENCH;
    const driver=opts.index||0;
    const origin=record(frame,driver);
    const distance=i=>Math.hypot(...sub(record(frame,i),this.cam.eye));
    const hideWheel=opts.cutaway>=0 ? PARTS*driver+10+12*opts.cutaway : 0;
    pass({parts:1,first:0,hideShell:opts.shell===false?driver+1:0,hideWheel});
    for(let i=0;i<frame[4];i++) {
      const pos=record(frame,i);
      if(frustum && !visible(frustum,pos,.37))continue;
      if(depth && !shop && Math.hypot(...sub(pos,origin))>3.18)continue;
      if(i)pass({first:i});
      const dist=distance(i);
      const full=(shop||i===0||driver===i) && (dist<3.6||opts.shell===false||shop);
      const simplified=!this.quality && opts.shell!==false && !shop && (depth || opts.view===0);
      if(full && !simplified)this.player.draw();
      else if(dist>5.9 || (!this.quality && dist>2.6))this.farCar.draw();
      else this.opponent.draw();
    }
    if(frame[5]===BENCH && frame[6]===1)this.platform.draw();
    if(frame[5]===BENCH && frame[6]===3)this.rollers.draw();
  }
  wheelUnder(x,y) {
    return pickSphere(this.cam,this.canvas.getBoundingClientRect(),x,y,this.hubs,.055,14);
  }
  prepareCourse() {
    if(this.map===this.game.id) return;
    this.map=this.game.id;
    this.terrain?.forEach(m=>m.release());
    this.terrain=[3,4,5,6].map((kind,i)=>upload(this.gl,this.game.mesh(kind),[192,180,120,128][i]));
    this.dirty=true;
  }
  render(frame, opts={}) {
    const {game}=this;
    this.resize();
    const studio=frame[5]===GARAGE || frame[5]===BENCH;
    if(!studio) this.prepareCourse();
    const cam=this.cam=this.camera(frame,opts,studio);
    const frustum=planes(cam.vp);
    const origin=record(frame,opts.index).slice(0,3);
    const ghost=opts.ghost&&visible(frustum,opts.ghost,.37)?opts.ghost:null;
    const palette=game.transforms(frame,ghost);
    this.palette.write(palette);
    const pads=frame[5]===BENCH && frame[6]===1;
    const floorY=pads?-.044:frame[5]===BENCH&&frame[6]===3?-.078:0;
    const hub=[];
    this.axes=[];
    for (let i=0;i<4;i++) {
      const row=(PARTS*(opts.index||0)+9+i*12)*16;
      hub.push(...palette.subarray(row+12,row+15));
      this.axes.push(Array.from(palette.subarray(row-8,row-5)));
    }
    this.hubs=hub;
    const sun=norm(studio?[.47,.964,.61]:game.id===2?[.56,.54,.82]:[.54,.87,.49]);
    const shadowVP=ortho(origin,sun,studio?.407:1.75,studio?.593:5.82);
    const parkVP=ortho([0,0,0],sun,37,48);
    const teams=[opts.paint||0,...[1,2,3,4,5,0].filter(i=>i!==(opts.paint||0))].slice(0,6);
    const settings={
      studio:+studio, circuit:game.id, time:(frame[0]+frame[7])/60, origin, hub, floorY, sun, countdown:frame[1],
      shadowVP,parkVP,vp:cam.vp,eye:cam.eye,shift:cam.shift,phantom:0,
      team:teams.flatMap(i=>color(PAINTS[i])),
      cars:teams.slice(0,5).flatMap((_,i)=>i<frame[4]?[...record(frame,i).slice(0,3),1]:[0,0,0,0]),
      brake:teams.map((_,i)=>record(frame,i)[27]||0),
      fading:teams.map((_,i)=>record(frame,i)[43]>0?.32:0)
    };
    this.drawFrame({
      cam, settings, background:studio?'backdrop':'sky',
      aperture:studio?9:opts.view>=3?2.45:0,
      staticShadow:!studio && this.dirty && {vp:parkVP, draw:pass=>{
        pass({parts:0,first:0,hideShell:0});
        for (const mesh of this.terrain)mesh.draw();
        this.dirty=false;
      }},
      localShadow:{vp:shadowVP,draw:(pass,volume)=>{
        this.vehicles(frame,pass,opts);
        if(!studio) {
          pass({parts:0,first:0});
          this.terrain[1].partial(volume);
        }
      }},
      reflection:studio && {height:floorY,draw:pass=>this.vehicles(frame,pass,opts)},
      opaque:(pass,volume)=>{
        this.vehicles(frame,pass,opts,volume);
        if(!studio){
          pass({parts:0,first:0});
          for(const mesh of this.terrain)mesh.partial(volume);
        }
      },
      blended:pass=>{
        if(!studio && opts.tape) this.dirt.draw(opts.tape,opts.tick,frame,cam,
          game.id===1?[.93,.89,.82,.47]:[0,0,0,0]);
        if(ghost)this.translucent(pass,.4,layer=>{
          layer({vp:cam.vp,first:frame[4],parts:1,phantom:1,hideShell:0});
          this.opponent.draw();
        });
      }
    });
  }
}
