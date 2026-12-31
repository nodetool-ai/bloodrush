in vec3 pos;
in vec3 normal;
in vec2 breaking; // plunge position and local wind
in vec3 coord; // arc length, distance to spilling edge, expected lip elevation
out vec4 color;

void main(){
    vec3 v=normalize(eye-pos);
    float arc=coord.x;
    float height=smoothstep(.15,5.6,pos.y);
    float curtain=smoothstep(9.4,13.8,arc);
    float floorMask=1.-smoothstep(3.,5.,arc);
    float lip=1.-smoothstep(.0,1.58,coord.y);
    float impact=1.-smoothstep(.08,1.12,coord.z);
    float distanceToEye=length(eye-pos);

    // Flow along the face and down the falling sheet. Pixel derivatives
    // select the filter footprint, including on the foreshortened horizon.
    vec2 uv=vec2(arc-time*1.65,pos.z+travel);
    vec4 warp=texture(grain,uv*vec2(.061,.08));
    vec2 eddy=vec2(warp.b,texture(grain,uv*.115+.31).b)-.5;
    vec2 st=uv+eddy*.14;
    vec4 large=texture(grain,st*vec2(.28,.164));
    vec4 crossChop=texture(grain,mat2(.81,.59,-.59,.81)*(st*vec2(.53,.32))+time*.12);
    vec4 small=texture(grain,uv*vec2(1.48,.78)+eddy*.1+crossChop.b*.01-time*.21);
    vec2 slope=(large.rg-.5)*.37+(crossChop.rg-.5)*.238+(small.rg-.5)*.148;
    vec3 n=normalize(normal);
    vec3 side=normalize(vec3(-n.y,n.x,0.));
    vec3 along=cross(side,n);
    n=normalize(n+(side*slope.x+along*slope.y)*(.74+.58*lip));
    if(dot(n,v)<0.)n=-n;
    vec3 r=reflect(-v,n);
    float fresnel=.022+.978*pow(1.-clamp(dot(n,v),0.,1.),5.);

    // Backlit crest, dark water at the foot and teal light in the thin wall.
    float lit=clamp(height*.82+lip*.22+curtain*.22,0.,1.);
    // Long filaments follow the falling water, not the triangle rows.
    vec4 flow=texture(grain,uv*vec2(.098,.59)+eddy*.096);
    float shaft=.38*warp.b+.26*large.b+.13*crossChop.b+.23*flow.b;
    vec3 deep=mix(vec3(.006,.078,.115),vec3(.014,.29,.36),shaft);
    vec3 shallow=mix(vec3(.008,.37,.45),vec3(.23,.94,.76),shaft);
    vec3 water=mix(deep,shallow,lit);
    float face=smoothstep(.2,2.4,arc)*(1.-curtain);
    float grazing=clamp(1.-dot(n,v),0.,1.);
    float transmission=clamp(.65*n.x+n.y*.26-.3*n.z,0.,1.);
    water+=face*vec3(.02,.18,.165)*transmission*(.33+large.b);
    water+=vec3(.09,.16,.13)*pow(lit,3.)*large.b;
    water+=face*vec3(.046,.13,.103)*(flow.b-.5)*height;
    water*=.91+.09*smoothstep(0.,2.7,pos.x)+.09*lit;
    float openSky=smoothstep(-.17,.32,r.y);
    float towardSun=clamp(dot(r,sun),0.,1.);
    float skyAccess=mix(.22,1.,smoothstep(-2.,12.,pos.z))*floorMask;
    vec3 reflected=mix(vec3(.018,.19,.25),vec3(.52,.77,.87),openSky);
    reflected+=vec3(.54,.32,.14)*pow(towardSun,10.);
    // The inside of the barrel reflects the opposite wall and the opening.
    vec3 inside=mix(vec3(.008,.13,.17),vec3(.19,.68,.68),smoothstep(-.36,.33,r.y));
    reflected=mix(reflected,inside,face*.79);
    water=mix(water,reflected,clamp(fresnel*.87+.065+.18*face*grazing,0.,.94));
    float rough=clamp(1.75*length(fwidth(n)),0.,1.);
    float gloss=mix(350.,45.,rough);
    float sparkle=pow(towardSun,gloss)*gloss/350.;
    water+=vec3(1.,.82,.54)*skyAccess*(sparkle*1.08+.21*pow(towardSun,22.));
    water+=vec3(.5,.79,.78)*face*pow(towardSun,gloss*.43)*.49;

    // Foam rides the same unwrapped arc as the curling surface. The falling
    // sheet and the water below it have independent particle deposits.
    vec2 delta=pos.xz-vec2(board.x,0.);
    float lateral=dot(delta,vec2(cos(board.z),-sin(board.z)));
    float white=impact*(1.-smoothstep(.12,2.4,abs(pos.x-breaking.x+eddy.y*.85)));
    float sweeping=smoothstep(.32,.68,flow.b)*breaking.y;
    float cap=lip*(.5+.52*breaking.y)+curtain*(.17+.45*sweeping)
        +floorMask*(white+.3*pool(pos.xz).y)+height*sweeping*.34;
    float light=clamp(.37+.39*large.b+.21*small.b+.13*n.y,0.,1.);
    vec2 flowUV=vec2(arc-time*1.12,pos.z+travel);
    water=whitewater(water,vec2(arc,pos.z),flowUV,eddy,cap,light);
    water*=1.-.49*floorMask*exp(-motion.x)*exp(-9.*lateral*lateral-pos.z*pos.z*1.55);
    float haze=1.-exp(-.009*max(distanceToEye-5.,0.));
    color=vec4(mix(water,vec3(.81,.85,.82),haze),1.);
}
