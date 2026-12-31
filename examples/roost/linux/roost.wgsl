struct Scene {
    eye: vec4f, right: vec4f, up: vec4f, forward: vec4f,
    light: vec4f, center: vec4f, flags: vec4f, paint: vec4f,
    optics:vec4f,
    poses: array<mat4x4f,336>
}
@group(0) @binding(0) var<uniform> s:Scene;
@group(0) @binding(1) var shadow:texture_depth_2d;
@group(0) @binding(2) var compare:sampler_comparison;
@group(0) @binding(3) var atlas:texture_2d<f32>;
@group(0) @binding(4) var linear:sampler;
@group(0) @binding(5) var hud:texture_2d<f32>;
struct Input {
    @location(0) p:vec3f, @location(1) n:vec3f, @location(2) uv:vec2f,
    @location(3) info:vec4f, @builtin(instance_index) id:u32
}
struct V {
    @builtin(position) clip:vec4f, @location(0) world:vec3f, @location(1) normal:vec3f,
    @location(2) uv:vec2f, @location(3) color:vec4f, @location(4) local:vec3f,
    @location(5) @interpolate(flat) kind:u32, @location(6) @interpolate(flat) id:u32
}
fn lightClip(p:vec3f)->vec4f {
    let a=normalize(cross(s.light.xyz,vec3f(0,1,0)));
    let b=cross(a,s.light.xyz);
    let r=p-s.center.xyz;
    return vec4f(dot(r,a)/s.center.w,dot(r,b)/s.center.w,.5-dot(r,s.light.xyz)/(4*s.center.w),1);
}
fn vertex(i:Input)->V {
    var o:V;
    o.world=i.p; o.normal=i.n; o.local=i.p; o.uv=i.uv; o.id=i.id;
    o.kind=u32(i.info.y);
    let rgb=u32(i.info.x);
    o.color=vec4f(vec3f(f32(rgb>>16u),f32((rgb>>8u)&255u),f32(rgb&255u))/255.,i.info.w);
    let k=u32(i.info.z);
    if i.id<6u {
        let m=s.poses[i.id*56u+k];
        let a=m[0]; let b=m[1]; let c=m[2]; let d=m[3];
        o.world=d.xyz+mat3x3f(a.xyz,b.xyz,c.xyz)*i.p*.001;
        o.normal=normalize(mat3x3f(cross(b.xyz,c.xyz),cross(c.xyz,a.xyz),cross(a.xyz,b.xyz))*i.n);
        if k>=9u && (k-9u)%12u==0u && d.w>.00001 {
            let n=vec3f(a.w,b.w,c.w);
            let h=dot(o.world-d.xyz,n)+.055-d.w;
            o.world+=n*max(0.,.00058-h)*(1.-smoothstep(-.001,.0025,h));
        }
    }
    let v=o.world-s.eye.xyz;
    let z=dot(v,s.forward.xyz);
    o.clip=vec4f(dot(v,s.right.xyz)*s.right.w+select(0.,z*.22,s.eye.w==1.),dot(v,s.up.xyz)*s.up.w+z*s.forward.w,z*1.00003-.005,z);
    o.clip+=vec4f(s.optics.xy*z,0,0);
    if i.id==0u && ((k==1u && s.flags.x>0.) || k==u32(s.flags.w)) {o.clip=vec4f(0,0,-1,1);}
    return o;
}
@vertex fn model(i:Input)->V {return vertex(i);}
@vertex fn depthVS(i:Input)->@builtin(position) vec4f {
    let o=vertex(i);
    if o.clip.w==1. && o.clip.z<0. {return o.clip;}
    return lightClip(o.world);
}
fn hash(p:vec2f)->f32{
    var t=fract(vec3f(p.xyx)*.1031);
    t+=dot(t,t.yzx+33.33);
    return fract((t.x+t.y)*t.z);
}
fn noise(p:vec2f)->f32 {
    let a=floor(p);let f=fract(p);let q=f*f*(3.-2.*f);
    return mix(mix(hash(a),hash(a+vec2f(1,0)),q.x),mix(hash(a+vec2f(0,1)),hash(a+1.),q.x),q.y);
}
fn sky(d:vec3f)->vec3f {
    let f=max(0.,dot(d,s.light.xyz));
    let horizon=vec3f(1,.86,.72);
    let blue=vec3f(.24,.57,.84);
    let uv=d.xz/max(.06,d.y+.085);
    let cloud=smoothstep(.57,.84,noise(uv*1.5)*.6+noise(uv*4.)*.3+noise(uv*11.)*.1);
    return mix(horizon,mix(blue,vec3f(.98,.96,.93),cloud*.78),smoothstep(-.08,.53,d.y))+
           vec3f(1,.83,.68)*(.39*pow(f,12.)+pow(f,500.));
}
fn decal(layer:u32,uv:vec2f)->vec2f {
    return (vec2f(f32(layer%4u)*512.,1024.+f32(layer/4u)*128.)+vec2f(2.)+
        clamp(uv,vec2f(0),vec2f(1))*vec2f(508,124))/2048.;
}
@fragment fn shade(i:V)->@location(0) vec4f {
    let k=i.kind;
    var n=normalize(i.normal);
    let delta=s.eye.xyz-i.world;
    let v=normalize(delta);
    if dot(n,v)<0. {n = -n;}
    var c=i.color.rgb;
    var gloss=.04;
    let l=s.light.xyz;
    let p=i.world.xz;
    let team=array<vec3f,6>(s.paint.rgb,vec3f(.03,.78,.97),vec3f(.73,.94,.06),vec3f(.95,.12,.38),vec3f(.96),vec3f(.53,.19,.97));
    let paint=team[min(i.id,5u)];
    if k==16u || k==17u {
        let grit=noise(p*148.);
        let stone=noise(p*44.);
        let base=noise(p*2.7);
        c=mix(vec3f(.49,.32,.205),vec3f(.93,.73,.51),.32+.34*base+.18*stone);
        if s.flags.z==1. {c=mix(c,vec3f(.91,.89,.83),.54);}
        if k==16u {
            let x=i.uv.x;
            let t=i.uv.y;
            let rut=abs(x-.084*sin(t*.74)-.05*sin(t*1.78));
            c*=.81+.22*smoothstep(.15,.87,abs(x))+.1*noise(vec2f(133.*x,t*1.3));
            c*=1.-.2*exp(-600.*(rut-.18)*(rut-.18));
            if abs(x)>.86 { c=mix(vec3f(.99,.88,.69),vec3f(.91,.21,.066),step(.5,fract(t*1.6))); }
            if t<.36 { c=vec3f(.18+.7*abs((floor(x*11.)+floor(t/.178))%2.)); }
        }
        let fine=1.-smoothstep(1.,6.,length(delta));
        c*=.91+.18*stone+fine*.36*(grit-.5);
        n=normalize(n+vec3f(grit-.5,0,stone-.5)*fine*.23);
        gloss=0.;
    } else if k==19u {
        let st=p+i.world.y*vec2f(.787,.741);
        let rock=noise(st*.79)+.5*noise(st*2.7)+.39*noise(st*6.9);
        let bands=sin(i.world.y*3.4+.11*p.y+rock*.69);
        c*=.64+.29*rock+.095*bands;
        if s.flags.z==1. {
            c=mix(c,vec3f(.91,.947,1.),smoothstep(8.,12.,i.world.y+rock*2.+n.y*6.3));
        }
        n=normalize(n+(vec3f(noise(st*3.),noise(st.yx*2.),noise(st*5.))-.5)*.32);
        gloss=0.;
    } else if k==20u {
        c*=mix(.56,1.25,i.uv.y);
    } else if k==18u {
        c=mix(c,vec3f(.97,.57,.07),step(.75,fract(i.uv.x*.392)));
    } else if k==1u {gloss=.74;}
    else if k==5u {c=paint;gloss=.46;}
    else if k==2u || k==6u {gloss=.43;}
    else if k==9u || k==10u || k>=32u || k==8u {
        var uv=decal(max(k,32u)-32u,i.uv);
        if k==8u {uv=decal(14u,vec2f(1.-i.uv.x,i.uv.y));}
        if k==33u && i.id>0u {uv=decal(15u+(i.id-1u)*3u,i.uv);}
        if k==9u || k==10u {
            var st=vec2f(.5-sign(i.local.x)*i.local.z/300.,clamp((21.-i.local.y)/46.,0.,.993)*.5);
            if k==10u {st=vec2f(.5-i.local.z/304.,.75-i.local.x/300.);}
            uv=st*vec2f(1.,.5);
            if i.id>0u {uv=decal(16u+(i.id-1u)*3u+u32(k==10u),vec2f(st.x,fract(st.y*2.)));}
            gloss=.52;
        }
        c=textureSampleLevel(atlas,linear,uv,0).rgb;
        if k==9u || k==10u || k==33u {c+=max(0.,c.r-max(c.g,c.b))*(paint-vec3f(1,0,0));}
    }
    let sp=lightClip(i.world+n*.0006);
    let uv=sp.xy*vec2f(.5,-.5)+.5;
    var vis=1.;
    if all(abs(sp.xyz)<vec3f(1)) {
        vis=textureSampleCompareLevel(shadow,compare,uv,sp.z-.00021);
    }
    let key=max(0.,dot(n,l))*vis;
    let r=reflect(-v,n);
    let spec=pow(max(0.,dot(normalize(l+v),n)),58.)*vis;
    var rgb=c*(.48+.14*n.y+key*vec3f(.68,.62,.56))*select(clamp(i.color.w,.22,1.),1.,k==16u || k==17u);
    rgb+=gloss*(spec*1.35+.32*vec3f(.68,.83,1.)*smoothstep(.1,.6,r.y));
    if k==7u || k==15u {rgb+=c*.5;}
    if k==22u {rgb=select(vec3f(.1,1,.28),vec3f(1,.08,.04),s.flags.y>0.);}
    if s.eye.w<0. && i.id==1u {
        if hash(i.clip.xy)>.55 {discard;}
        rgb=mix(rgb,vec3f(.15,.83,1.),.7);
    }
    if s.optics.z>0. {
        // Direct sunlight, hemispheric sky, warm ground bounce and a GGX lobe.
        let h=normalize(l+v);
        let nv=max(.001,dot(n,v));
        let nl=max(.001,dot(n,l));
        let nh=max(0.,dot(n,h));
        let rough=clamp(.79-gloss+.045*(noise(i.local.xy*1.8)-.5),.19,.94);
        let a=rough*rough;
        let den=nh*nh*(a*a-1.)+1.;
        let dist=a*a/(3.14159*den*den);
        let g=.5/(nl*mix(nv,1.,a)+nv*mix(nl,1.,a));
        let base=pow(max(c,vec3f(0)),vec3f(2.2));
        let metal=select(.01,.83,k==1u);
        let f0=mix(vec3f(.038),base,metal);
        let fr=f0+(1.-f0)*pow(1.-clamp(dot(h,v),0.,1.),5.);
        let ao=select(clamp(i.color.w,.16,1.),1.,k==16u || k==17u);
        let hemi=mix(vec3f(.23,.105,.047),vec3f(.175,.255,.405),.5+.5*n.y);
        let sun=vec3f(3.92,2.68,1.72);
        let refl=mix(vec3f(.16,.077,.034),sky(r)*.74,smoothstep(-.17,.23,r.y));
        let rim=f0+(1.-f0)*pow(1.-nv,5.);
        rgb=base*(1.-metal)*(hemi*ao+sun*key*.3183)
            +sun*key*fr*dist*g+refl*rim*ao*(1.-rough*.83);
        if k==15u || k==7u || k==22u {rgb+=base*1.5;}
        // Short-range diffuse occlusion below the chassis and each tyre.
        if k==16u || k==17u {
            for(var j=0u;j<u32(s.optics.w);j++){
                let root=s.poses[j*56u];
                let d=i.world-root[3].xyz;
                if dot(d,d)>.32 {continue;}
                let local=vec3f(dot(d,root[0].xyz),dot(d,root[1].xyz),dot(d,root[2].xyz));
                let q=local*vec3f(7.,8.,4.5);
                rgb*=1.-.91*exp(-dot(q,q));
                for(var w=0u;w<4u;w++){
                    let hub=s.poses[j*56u+9u+w*12u][3].xyz;
                    let a=(hub-i.world)*vec3f(22.,14.,21.);
                    rgb*=1.-.93*exp(-dot(a,a));
                }
            }
        }
        let fog=1.-exp(-.010*length(delta));
        rgb=mix(rgb,vec3f(.64,.54,.47),fog);
        if k==6u || k==9u || k==10u {
            let streak=pow(max(0.,1.-abs(r.y-.11)*3.),5.);
            rgb+=vec3f(.76,.89,1.)*streak*(.17+.54*(1.-nv));
        }
        return vec4f(rgb,1.);
    }
    if s.eye.w<=0. {rgb=mix(rgb,vec3f(.91,.8,.71),1.-exp(-.009*length(delta)));}
    return vec4f(rgb,1);
}
struct Screen { @builtin(position) clip:vec4f,@location(0) uv:vec2f }
@vertex fn screen(@builtin(vertex_index) id:u32)->Screen {
    let xy=vec2f(f32((id<<1u)&2u),f32(id&2u));
    return Screen(vec4f(xy*vec2f(2,-2)+vec2f(-1,1),1,1),xy);
}
@fragment fn backdrop(i:Screen)->@location(0) vec4f {
    let d=i.uv*vec2f(2,-2)+vec2f(-1,1)-s.optics.xy;
    let ray=normalize(s.forward.xyz+s.right.xyz*(d.x-select(0.,.22,s.eye.w==1.))/s.right.w+s.up.xyz*(d.y-s.forward.w)/s.up.w);
    if s.eye.w>0. {
        let p=s.eye.xyz-ray*(s.eye.y+select(0.,.043,s.eye.w==2.))/min(-.0001,ray.y);
        let shade=.058+.14*exp(-dot(p,p)*1.4)-.12*exp(-dot(p.xz*vec2f(6,4),p.xz*vec2f(6,4)));
        let q=lightClip(p);
        let vis=textureSampleCompareLevel(shadow,compare,q.xy*vec2f(.5,-.5)+.5,q.z-.0005);
        let ao=select(1.,.51+.49*vis,all(abs(q.xy)<vec2f(1)));
        return vec4f(vec3f(.89,.94,1.05)*shade*ao,1);
    }
    if s.optics.z>0. {
        let glow=pow(max(0.,dot(ray,s.light.xyz)),14.);
        return vec4f(sky(ray)*sky(ray)*.73+vec3f(1,.51,.18)*glow,1);
    }
    return vec4f(sky(ray),1);
}
@fragment fn overlay(i:Screen)->@location(0) vec4f {
    return textureLoad(hud,vec2i(i.clip.xy),0);
}

// One contact from game2d.racing.Tracks emits a tread strip and a dust puff.
struct Contact { a:vec4f, b:vec4f, velocity:vec4f, left:vec4f, right:vec4f }
@group(0) @binding(6) var<storage,read> tracks:array<Contact>;
struct Trail { @builtin(position) clip:vec4f, @location(0) uv:vec2f, @location(1) tint:vec4f }
@vertex fn particles(@builtin(vertex_index) j:u32,@builtin(instance_index) index:u32)->Trail {
    let c=tracks[index];
    let age=(s.paint.w-c.velocity.w)/60.;
    let uv=array<vec2f,6>(vec2f(-1,-1),vec2f(1,-1),vec2f(-1,1),vec2f(-1,1),vec2f(1,-1),vec2f(1,1))[j%6u];
    var p=select(c.a.xyz+c.left.xyz*uv.x,c.b.xyz+c.right.xyz*uv.x,uv.y>0.);
    var o:Trail;
    o.tint=vec4f(.16,.075,.025,c.a.w*.38*(1.-smoothstep(.2,2.,age)));
    o.uv=vec2f(uv.x,0);
    if j>=6u {
        let q=hash(c.b.xz*73.);
        let t=age*(1.1-.35*q);
        let radius=.021+t*(.16+.15*q)*mix(1.,1.62,s.optics.z);
        p=c.b.xyz+c.velocity.xyz*t/(1.+3.*t)+radius*(s.up.xyz*uv.y+s.right.xyz*uv.x);
        o.tint=vec4f(.93,.73,.52,.33*c.b.w*(1.-smoothstep(.03,.61,t)));
        if s.optics.z>0. {
            let scatter=pow(max(0.,dot(normalize(p-s.eye.xyz),s.light.xyz)),4.);
            o.tint=vec4f(vec3f(.72,.39,.165)*(1.+2.8*scatter),o.tint.w*1.35);
        }
        o.uv=uv;
    }
    let v=p-s.eye.xyz;
    let z=dot(v,s.forward.xyz);
    o.clip=vec4f(dot(v,s.right.xyz)*s.right.w+select(0.,z*.22,s.eye.w==1.),dot(v,s.up.xyz)*s.up.w+z*s.forward.w,z*1.00003-.005,z);
    o.clip+=vec4f(s.optics.xy*z,0,0);
    if age<0. || o.tint.w<.002 {o.clip=vec4f(0,0,-1,1);}
    return o;
}
@fragment fn dust(i:Trail)->@location(0) vec4f {
    var density=1.;
    if s.optics.z>0. && abs(i.uv.y)>.00001 {
        density=.36+.79*noise(i.uv*3.)+.28*noise(i.uv*8.);
    }
    let a=density*i.tint.w*(1.-smoothstep(.03,1.,dot(i.uv,i.uv)));
    return vec4f(i.tint.rgb*a,a);
}
