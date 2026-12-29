// WebGL 2 backend for render3d.MeshBank, Scene.batch and Camera.uniforms.
export function renderer(canvas, mesh) {
  const gl = canvas.getContext("webgl2", { alpha: false, antialias: true });
  if (!gl) throw Error("WebGL 2 required");
  const vs = `
 layout(location=0) in vec3 position;
 layout(location=1) in vec3 normal;
 layout(location=2) in vec4 X;
 layout(location=3) in vec4 Y;
 layout(location=4) in vec4 Z;
 layout(location=5) in vec4 tint;
 layout(location=6) in vec4 info;
 uniform mat4 vp,sun;
 uniform vec4 eye;
 uniform bool depth;
 out vec3 N,P;
 out vec4 shadow;
 flat out vec4 color,draw;
 void main(){
 vec4 v=vec4(position,1);
 P=vec3(dot(X,v),dot(Y,v),dot(Z,v));
 if(info.z==7.||info.z==8.)P.x+=sin(eye.w*1.9+P.z+P.x*.78)*.066*max(0.,position.y);
 mat3 m=mat3(X.xyz,Y.xyz,Z.xyz);
 N=normalize(inverse(m)*normal);
 color=tint;draw=info;
 shadow=sun*vec4(P,1);
 gl_Position=depth?shadow:vp*vec4(P,1);
 gl_Position.z=2.*gl_Position.z-gl_Position.w;
 if(info.z==1.)gl_Position=vec4(P.xy*vec2(2,-2)+vec2(-1,1),0,1);
 }`;
  const fs = `
 in vec3 N,P;
 in vec4 shadow;
 flat in vec4 color,draw;
 uniform vec4 light,eye;
 uniform highp sampler2DShadow map;
 out vec4 frag;
 void main(){
 if(draw.z==1.){frag=vec4(color.rgb,draw.w);return;}
 float d=distance(eye.xyz,P);
 if(draw.w>0. && d<draw.w) discard;
 vec3 n=normalize(N);
 vec3 q=shadow.xyz/shadow.w;q.xy=q.xy*.5+.5;
 float l=max(dot(n,light.xyz),0.);
 float vis=1.;
 if(all(lessThan(abs(q.xy-.5),vec2(.497)))&&q.z<1.){
 q.z-=.00055+.001*(1.-l);
 vis=texture(map,q);
 }
 vec3 rgb=color.rgb*(vec3(.55,.63,.77)+.12*n.y+vec3(.58,.47,.32)*l*vis);
 rgb+=color.rgb*clamp(color.w,0.,1.4)*.68;
 rgb+=.08*pow(1.-abs(dot(normalize(eye.xyz-P),n)),3.);
 float fog=1.-exp(-light.w*max(d-8.,0.));
 frag=vec4(mix(rgb,vec3(.85,.91,.98),fog),1);
 }`;
  const skyVS = `out vec2 uv;void main(){uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(uv*2.-1.,0,1);}`;
  const skyFS = `in vec2 uv;out vec4 frag;void main(){
 vec3 c=mix(vec3(.53,.71,.88),vec3(.97,.94,.87),smoothstep(0.,.55,uv.y));
 c=mix(c,vec3(.21,.62,.94),smoothstep(.50,1.08,uv.y));
 frag=vec4(c,1);}`;
  function program(v, f) {
    const p = gl.createProgram();
    for (const [kind, text] of [
      [gl.VERTEX_SHADER, v],
      [gl.FRAGMENT_SHADER, f],
    ]) {
      const sh = gl.createShader(kind);
      gl.shaderSource(sh, "#version 300 es\nprecision highp float;\n" + text);
      gl.compileShader(sh);
      if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS))
        throw Error(gl.getShaderInfoLog(sh));
      gl.attachShader(p, sh);
    }
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS))
      throw Error(gl.getProgramInfoLog(p));
    return p;
  }
  const scene = program(vs, fs),
    depth = program(vs, "void main(){}"),
    sky = program(skyVS, skyFS);
  const shadow = gl.createTexture(),
    fb = gl.createFramebuffer(),
    size = 1536;
  gl.bindTexture(gl.TEXTURE_2D, shadow);
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.DEPTH_COMPONENT24, size, size);
  gl.texParameteri(
    gl.TEXTURE_2D,
    gl.TEXTURE_COMPARE_MODE,
    gl.COMPARE_REF_TO_TEXTURE,
  );
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.bindFramebuffer(gl.FRAMEBUFFER, fb);
  gl.framebufferTexture2D(
    gl.FRAMEBUFFER,
    gl.DEPTH_ATTACHMENT,
    gl.TEXTURE_2D,
    shadow,
    0,
  );
  gl.drawBuffers([gl.NONE]);
  gl.readBuffer(gl.NONE);
  if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE)
    throw Error("Shadow target unavailable");
  gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
  gl.bufferData(gl.ARRAY_BUFFER, mesh, gl.STATIC_DRAW);
  for (let i = 0; i < 2; i++) {
    gl.enableVertexAttribArray(i);
    gl.vertexAttribPointer(i, 3, gl.FLOAT, false, 32, i * 16);
  }
  gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
  for (let i = 2; i < 7; i++) {
    gl.enableVertexAttribArray(i);
    gl.vertexAttribDivisor(i, 1);
  }
  gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
  return function render(u, data) {
    gl.bufferData(gl.ARRAY_BUFFER, data, gl.STREAM_DRAW);
    function pass(p) {
      gl.useProgram(p);
      const loc = (name) => gl.getUniformLocation(p, name);
      gl.uniformMatrix4fv(loc("vp"), false, u.subarray(0, 16));
      gl.uniformMatrix4fv(loc("sun"), false, u.subarray(16, 32));
      gl.uniform4fv(loc("eye"), u.subarray(32, 36));
      gl.uniform4fv(loc("light"), u.subarray(36, 40));
      gl.uniform1i(loc("depth"), p === depth);
      let hud = false;
      for (let i = 0, j; i < data.length; i = j) {
        const first = data[i + 16],
          count = data[i + 17],
          overlay = data[i + 18] === 1;
        for (
          j = i + 20;
          j < data.length &&
          data[j + 16] === first &&
          data[j + 17] === count &&
          (data[j + 18] === 1) === overlay;
          j += 20
        ) {}
        if (overlay && p === depth) continue;
        if (overlay && !hud) {
          gl.disable(gl.DEPTH_TEST);
          gl.enable(gl.BLEND);
          hud = true;
        }
        for (let k = 0; k < 5; k++)
          gl.vertexAttribPointer(k + 2, 4, gl.FLOAT, false, 80, i * 4 + k * 16);
        gl.drawArraysInstanced(gl.TRIANGLES, first, count, (j - i) / 20);
      }
    }
    gl.disable(gl.BLEND);
    gl.enable(gl.DEPTH_TEST);
    gl.bindFramebuffer(gl.FRAMEBUFFER, fb);
    gl.viewport(0, 0, size, size);
    gl.clear(gl.DEPTH_BUFFER_BIT);
    pass(depth);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.viewport(0, 0, canvas.width, canvas.height);
    gl.clear(gl.DEPTH_BUFFER_BIT);
    gl.disable(gl.DEPTH_TEST);
    gl.useProgram(sky);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.enable(gl.DEPTH_TEST);
    pass(scene);
  };
}
