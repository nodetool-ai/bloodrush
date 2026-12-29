"""Translate the shared sprite material functions to GLSL ES 3."""
import re
from pathlib import Path
src = Path("examples/sunder/sunder.metal").read_text()
code = src[src.index("float2 spin"):src.index("vertex SpriteOut")]
code += src[src.index("float hash21"):src.index("constexpr sampler")]
code += src[src.index("float3 sky"):src.index("fragment float4")]
code += "vec4 paint(){\n"+src[src.index("    float2 p = v.local"):src.index("float3 customShader")]
code = re.sub(r'(\w+)\.sample\(atlas,',r'texture(\1,',code)
for a,b in [('float2','vec2'),('float3','vec3'),('float4','vec4'),('Image','sampler2D'),('atan2','atan'),('fmod','mod'),('v.','v_'),('uv_','uv.'),('u[0].z','state.x'),('u[2].w','state.y'),('u[3].w','state.z')]:
    code=code.replace(a,b)
# Metal accepts implicit integer-to-float promotions.
code=re.sub(r'(?<![.\w])([0-9]+)(?![.\w])',r'\1.0',code)
code=re.sub(r'kind ([=<]+) (\d+)\.0',r'kind \1 \2',code)
Path("build/web/sprite.frag").write_text("""#version 300 es
precision highp float;
uniform sampler2D bg, head, scale, blade, type;
uniform vec3 state;
in vec2 v_local;
flat in vec3 v_mat;
flat in vec4 v_color;
flat in vec2 v_size;
out vec4 result;
float saturate(float a){return clamp(a,0.,1.);}
"""+code+"void main(){ result=paint(); }\n")
