import {floatTexture, program, shaderSource} from './gl.mjs';

// Overhead view of an RGBA field (surface height, depth, foam, bed).
// A negative shore width disables the optional scrolling beach.
export async function waterView(canvas, width, height, {
    shoreWidth = -1, ticksPerSecond = 60,
    shader = new URL('./water.frag', import.meta.url)
} = {}) {
  const gl = canvas.getContext("webgl2", {antialias:false});
  if (!gl) throw Error("WebGL 2 is required");
  const shade = program(gl, `#version 300 es
  out vec2 uv;
  void main(){
    vec2 p=vec2(gl_VertexID==1?2.:0.,gl_VertexID==2?2.:0.);
    uv=vec2(p.x,1.-p.y);
    gl_Position=vec4(p*2.-1.,0.,1.);
  }`, await shaderSource(shader), {field:0});
  const upload = floatTexture(gl, 0, width, height);
  function render(pixels, tick, offset = 0, course = -1) {
    gl.viewport(0, 0, canvas.width, canvas.height);
    shade({time:tick / ticksPerSecond, offset, course, shoreWidth});
    upload(pixels);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  render.release = () => { upload.release(); shade.release(); };
  return render;
}
