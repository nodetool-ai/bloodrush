import {planes, program, target} from './gl.mjs';
import {depth, post, screen} from './shading.mjs';
import {product, scale, sub} from './matrix.mjs';

// A frame has two optional shadow passes, an optional planar reflection,
// opaque and blended submissions, then a depth-aware fullscreen resolve.
// The application supplies shaders, matrices and draw callbacks. Callbacks
// can use the provided frustum for chunk and instance culling.
export class ForwardRenderer {
  constructor(canvas, shaders, units, {
    localDepth=units.depthMap, staticDepth=units.parkMap, mirror=units.mirrorMap,
    shadowSizes=[512,1536], staticSize=2048, pixels=2450000, maxDpr=1.8,
  }={}) {
    this.canvas=canvas;
    this.units=units;
    this.shaders=shaders;
    this.limits={localDepth,staticDepth,mirror,shadowSizes,pixels,maxDpr};
    const gl=this.gl=canvas.getContext('webgl2',{alpha:false,antialias:false,powerPreference:'high-performance'});
    if(!gl)throw Error('This game needs WebGL 2. Enable hardware acceleration to play.');
    this.surface=program(gl,shaders.model,shaders.surface,units);
    this.depth=program(gl,shaders.model,depth,units);
    this.backdrop=shaders.backdrop&&program(gl,screen,shaders.backdrop,units);
    this.background=shaders.sky&&program(gl,screen,shaders.sky,units);
    this.post=program(gl,screen,shaders.post||post,units);
    if(staticDepth!=null)this.staticMap=target(gl,staticSize,staticSize,{depth:staticDepth});
    this.quality=1;
    this.resolution=1;
    this.resize();
  }
  resize() {
    const {canvas,gl,limits,units}=this;
    const pixelRatio=Math.min(devicePixelRatio,limits.maxDpr,
      Math.sqrt(limits.pixels/Math.max(1,canvas.clientWidth*canvas.clientHeight)))*this.resolution;
    const w=Math.max(2,Math.round(canvas.clientWidth*pixelRatio));
    const h=Math.max(2,Math.round(canvas.clientHeight*pixelRatio));
    if(this.scene && w===this.w && h===this.h) return;
    canvas.width=this.w=w; canvas.height=this.h=h;
    this.mirror?.release(); this.scene?.release();
    if(limits.mirror!=null)this.mirror=target(gl,Math.ceil(w/2),Math.ceil(h/2),
      {color:limits.mirror,depth:units.sceneZ,blur:true});
    this.scene=target(gl,w,h,{color:units.scene,depth:units.sceneZ});
  }
  drawFrame({cam,settings,staticShadow,localShadow,reflection,background,opaque,blended,aperture=0}) {
    const {gl,limits,shaders,units}=this;
    const size=limits.shadowSizes[this.quality?1:0];
    if(limits.localDepth!=null && this.shadowSize!==size){
      this.shadow?.release();
      this.shadowSize=size;
      this.shadow=target(gl,size,size,{depth:limits.localDepth});
    }
    gl.enable(gl.DEPTH_TEST);
    gl.depthMask(true);
    gl.disable(gl.BLEND);
    gl.depthFunc(gl.LEQUAL);
    gl.clearColor(0,0,0,1);
    gl.enable(gl.POLYGON_OFFSET_FILL);
    gl.polygonOffset(1.05,1.25);
    for(const [map,submit] of [[this.staticMap,staticShadow],[this.shadow,localShadow]]){
      if(!map || !submit)continue;
      map.use();
      gl.clear(gl.DEPTH_BUFFER_BIT);
      this.depth({vp:submit.vp});
      submit.draw(this.depth,planes(submit.vp));
    }
    gl.disable(gl.POLYGON_OFFSET_FILL);
    if(this.mirror && reflection){
      this.mirror.use();
      gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
      if(this.quality>0){
        const y=reflection.height;
        const vp=product(cam.vp,new Float32Array([1,0,0,0,0,-1,0,0,0,0,1,0,0,2*y,0,1]));
        this.surface({...settings,vp,eye:[cam.eye[0],y*2-cam.eye[1],cam.eye[2]]});
        reflection.draw(this.surface,planes(vp));
      }
      this.mirror.mipmaps();
    }
    this.scene.use();
    gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
    const rays=[...scale(cam.x,cam.t*cam.aspect),...scale(cam.y,cam.t),...scale(cam.z,-1)];
    const fullscreen=pass=>{
      gl.bindVertexArray(null);
      pass({...settings,rays});
      gl.drawArrays(gl.TRIANGLES,0,3);
    };
    if(background==='backdrop'&&this.backdrop)fullscreen(this.backdrop);
    if(!this.quality && !this.fast && shaders.fast)this.fast=program(gl,shaders.model,shaders.fast,units);
    const pass=this.quality?this.surface:(this.fast||this.surface);
    pass(settings);
    opaque(pass,planes(cam.vp));
    if(background==='sky'&&this.background)fullscreen(this.background);
    blended?.(pass);
    gl.bindVertexArray(null);
    gl.bindFramebuffer(gl.FRAMEBUFFER,null);
    gl.viewport(0,0,this.w,this.h);
    gl.disable(gl.DEPTH_TEST);
    this.scene.bindDepth();
    const focus=Math.hypot(...sub(cam.eye,cam.target));
    this.post({bounds:[this.w,this.h],clipping:[cam.near,cam.far],focus,aperture,quality:this.quality});
    gl.drawArrays(gl.TRIANGLES,0,3);
  }
  // Fill depth first so overlapping parts have a constant silhouette opacity.
  translucent(pass,opacity,draw) {
    const {gl}=this;
    gl.colorMask(false,false,false,false);
    draw(this.depth);
    gl.colorMask(true,true,true,true);
    gl.enable(gl.BLEND);
    gl.blendColor(0,0,0,opacity);
    gl.blendFunc(gl.CONSTANT_ALPHA,gl.ONE_MINUS_CONSTANT_ALPHA);
    draw(pass);
    gl.disable(gl.BLEND);
  }
  release() {
    for(const resource of [this.staticMap,this.shadow,this.mirror,this.scene,
      this.depth,this.surface,this.fast,this.post,this.backdrop,this.background])resource?.release();
  }
}
