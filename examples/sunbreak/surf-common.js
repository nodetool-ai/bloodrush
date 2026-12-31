import {streamMesh} from "../../platforms/web/gl.mjs";

// Both rides light the same skin, wet fabric, hair and board materials.
export const surferVertex=`
  layout(location=0) in vec3 point;
  layout(location=1) in vec3 norm;
  layout(location=2) in vec4 material;
  out vec3 worldPos,worldNormal,localPos;
  out vec4 cloth;
`;
export const surferFragment=`
  in vec3 worldPos,worldNormal,localPos;
  in vec4 cloth;
  out vec4 color;
  void main(){
    vec3 n=normalize(worldNormal);
    vec3 v=normalize(eye-worldPos);
    vec3 h=normalize(v+sun);
    float edge=pow(1.-clamp(dot(n,v),0.,1.),3.);
    float direct=max(0.,dot(n,sun));
    float spec=pow(max(0.,dot(n,h)),53.);
    vec3 ambient=mix(vec3(.33,.51,.58),vec3(.95,.962,1.),n.y*.5+.5);
    vec3 albedo=cloth.rgb*(ambient+direct*vec3(.66,.53,.42));
    vec3 wet=cloth.a*(vec3(.98,.77,.53)*(.53*spec+edge*(.23+.82*direct))
      +vec3(.077,.125,.18)*pow(max(0.,n.y),4.));
    // Foot contact and the soft shadow cast over the deck by the legs.
    vec2 foot=localPos.xz-vec2(0.,.245);
    vec2 front=vec2(foot.x+foot.y,foot.x-foot.y);
    vec2 rear=localPos.xz+vec2(0.,.421);
    float occlusion=exp(-dot(front*front,vec2(22.,136.)))+
                    exp(-dot(rear*rear,vec2(46.,224.)));
    float deck=1.-smoothstep(.067,.098,localPos.y);
    vec2 st=vec2(localPos.x+.47*localPos.z,localPos.y);
    float weave=texture(grain,st*3.).b-.5;
    float shade=1.-deck*(.52*occlusion+.17*exp(-2.7*localPos.z*localPos.z));
    color=vec4((albedo*(1.+.139*weave)+wet)*shade,1.);

  }`;

export function makeSurfer(g,mesh){
  const draw=streamMesh(g,[3,3,4]);
  return ()=>draw(mesh());
}
