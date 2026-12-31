export const add = (a,b) => [a[0]+b[0],a[1]+b[1],a[2]+b[2]];
export const sub = (a,b) => [a[0]-b[0],a[1]-b[1],a[2]-b[2]];
export const scale = (a,k) => [a[0]*k,a[1]*k,a[2]*k];
export const dot = (a,b) => a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
export const cross = (a,b) => [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]];
export const norm = a => scale(a,1/Math.max(1e-8,Math.hypot(...a)));
export const mix = (a,b,t) => a+(b-a)*t;
export const clamp = (x,lo=0,hi=1) => Math.min(hi,Math.max(x,lo));
export const color = x => [((x>>16)&255)/255,((x>>8)&255)/255,(x&255)/255];
export function product(a,b) {
  const c=new Float32Array(16);
  for(let i=0;i<4;i++) for(let j=0;j<4;j++) {
    for(let k=0;k<4;k++) c[i*4+j]+=a[k*4+j]*b[i*4+k];
  }
  return c;
}
export function cameraFrame(eye, target, up=[0,1,0]) {
  const z=norm(sub(eye,target)), x=norm(cross(up,z)), y=cross(z,x);
  return {eye, target, x, y, z, view:new Float32Array([
    x[0],y[0],z[0],0, x[1],y[1],z[1],0, x[2],y[2],z[2],0,
    -dot(x,eye),-dot(y,eye),-dot(z,eye),1
  ])};
}
export function perspective(frame, fov, aspect, shift, near, far) {
  const t = Math.tan(fov*Math.PI/360);
  const projection = new Float32Array([
    1/(aspect*t),0,0,0, 0,1/t,0,0, -shift[0],-shift[1],(near+far)/(near-far),-1,
    0,0,2*near*far/(near-far),0
  ]);
  return {...frame, shift, near, far, t, aspect, vp:product(projection,frame.view)};
}
export function ortho(center, sun, halfSize, height) {
  const frame = cameraFrame(add(center,scale(sun,height)),center);
  return product(new Float32Array([
    1/halfSize,0,0,0, 0,1/halfSize,0,0, 0,0,-1/height,0, 0,0,-1,1
  ]),frame.view);
}
export function project(m,v) {
  const w=v[0]*m[3]+v[1]*m[7]+v[2]*m[11]+m[15];
  if(w<=0) return null;
  return [0,1].map(i=>(v[0]*m[i]+v[1]*m[4+i]+v[2]*m[8+i]+m[12+i])/w);
}

// Apply translational camera lag in subject space. Cuts, resets and large
// time jumps discard the old offset, including during reverse scrubbing.
export function dampView(previous,cam,subject,key,tick,dt,vertical=1) {
  const ticks=tick-previous?.tick;
  if(previous?.key===key && ticks>=0 && ticks<=9 && dt>0 && dt<.15){
    for(const i of [0,1,2,4,5,6]){
      const j=i%4;
      const lag=1-Math.exp(-dt*(j===1?17:14));
      const prev=previous.cam[i]+(subject[j]-previous.center[j])*(j===1?vertical:1);
      cam[i]=mix(prev,cam[i],lag);
    }
  }
  return {key,cam,tick,center:subject.slice(0,3)};
}

// Centres are packed XYZ in world units. Pick the nearest projected disc
// in CSS pixels, with an optional minimum hit area for touch input.
export function pickSphere({vp,z,t,eye},rect,x,y,centres,radius,minimum=0) {
  let nearest=Infinity, hit=-1;
  for(let i=0;i+2<centres.length;i+=3){
    const p=centres.slice(i,i+3);
    const pos=project(vp,p);
    if(!pos)continue;
    const depth=dot(sub(eye,p),z);
    const pixels=radius*rect.height/(2*t*depth);
    const distance=Math.hypot(rect.left+rect.width*(1+pos[0])*.5-x,
      rect.top+rect.height*(1-pos[1])*.5-y);
    if(depth<nearest && distance<=Math.max(minimum,pixels)){hit=i/3;nearest=depth;}
  }
  return hit;
}
