uniform sampler2D foamField,bubbleWalls;

// 'surface' is measured in metres on the wave, 'flow' follows water motion.
// Leave gaps between individual clusters even when a whole breaker is active.
vec3 whitewater(vec3 water,vec2 surfaceCoord,vec2 flow,vec2 eddy,float whitecap,float light){
    vec2 p=flow+eddy*.23;
    vec4 ripple=texture(grain,p*vec2(.31,.67));
    vec4 swirl=texture(grain,p*vec2(.86,1.27)+ripple.rg*.052);
    vec2 offset=(ripple.rg-.5)*.11+(swirl.rg-.5)*.044;
    vec2 patchUV=.5+(surfaceCoord+offset+eddy*.13-patchCentre)/32.;
    vec2 mask=smoothstep(vec2(.0),vec2(.15),.5-abs(patchUV-.5));
    float near=mask.x*mask.y;
    // Distort and feather the deposits where the turbulent flow pulls apart.
    vec2 spread=(.052+.11*swirl.b)*vec2(.77,1.05)/32.;
    vec3 clusters=texture(foamField,patchUV).rgb*.66;
    clusters+=.17*(texture(foamField,patchUV+spread).rgb+texture(foamField,patchUV-spread).rgb);
    clusters*=near;
    float density=clusters.r;
    float fresh=clusters.g;
    // At distance the wave envelope carries the subpixel whitecaps.
    float cap=clamp(whitecap,0.,1.);
    float amount=clamp(.86*pow(density,.68)+cap*mix(.79,.12,near),0.,.88);
    vec2 uv=p+.33*offset+.084*(ripple.rg-.5);
    vec2 big=texture(bubbleWalls,uv*vec2(.37,.45)).rg;
    vec2 fine=texture(bubbleWalls,mat2(.89,.42,-.42,.89)*uv*1.32+swirl.rg*.019).rg;
    float holes=big.g+.36*big.r-.48;
    float lace=.31*holes+.57*(fine.r-.19)+.31*(fine.g-.41);
    float breakup=1.09*(ripple.b-.5)+.81*(swirl.b-.5)+.22*(swirl.a-.5);
    float coverage=smoothstep(.19,1.22,amount+breakup+lace)*smoothstep(.0,.41,amount);
    // Air entrained below the surface tints the water through the open holes.
    float aeration=clamp(.24*cap+.29*density,0.,.48);
    vec3 body=mix(water,vec3(.17,.72,.74)*(.75+.25*light),aeration);
    float scattered=clamp(.37+.21*light+.24*fresh+.48*breakup+.28*lace+.094*clusters.b,0.,1.);
    vec3 froth=mix(vec3(.26,.59,.65),vec3(.99,1.,.992),scattered);
    froth+=vec3(.13,.11,.08)*fine.r;
    return mix(body,froth,coverage*.91);
}
