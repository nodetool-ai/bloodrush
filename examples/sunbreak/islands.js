import {upload} from "../../platforms/web/gl.mjs";

export function islands(g,program,loc,generate){
  const cache=new Map();
  return s=>{
    program(s);
    // Keep meshes near the board. Reuse GPU buffers across chart boundaries.
    const live=new Set();
    for(const a of s.map.land){
      const x=a.x-s.x,z=a.z-s.z;
      const dist=Math.hypot(x,z);
      if(dist-a.r*1.3>465)continue;
      const detail=dist<285,key=a.id+":"+detail;
      live.add(key);
      if(!cache.has(key)){
        cache.set(key,upload(g,generate(a.index+1,detail),0,[3,1]));
      }
      g.uniform2f(loc,x,z);
      cache.get(key).draw();
    }
    for(const [key,mesh] of cache)if(!live.has(key)){
      mesh.release();
      cache.delete(key);
    }
  };
}
