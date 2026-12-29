const canvas = document.querySelector("canvas"),
  status = document.querySelector("#status");
const gl = canvas.getContext("webgl2", { alpha: false, antialias: false });
const vs = `#version 300 es
layout(location=0) in vec4 rect;
layout(location=1) in vec4 material;
layout(location=2) in vec4 tint;
layout(location=3) in vec4 camera;
out vec2 v_local;
flat out vec3 v_mat;
flat out vec4 v_color;
flat out vec2 v_size;
vec2 rotatePoint(vec2 p,float a){return mat2(cos(a),sin(a),-sin(a),cos(a))*p;}
void main(){
 v_local=vec2((gl_VertexID&1)*2-1,(gl_VertexID>>1)*2-1);
 vec2 p=rect.xy+rotatePoint(v_local*rect.zw*.5,material.x);
 gl_Position=vec4((rotatePoint(p-vec2(800,450),camera.w)*camera.z+camera.xy)/vec2(800,-450),0,1);
 v_mat=material.yzw;v_color=tint;v_size=abs(rect.zw);
}`;
function shader(kind, src) {
  const s = gl.createShader(kind);
  gl.shaderSource(s, src);
  gl.compileShader(s);
  if (!gl.getShaderParameter(s, gl.COMPILE_STATUS))
    throw Error(gl.getShaderInfoLog(s));
  return s;
}
async function run() {
  if (!gl) throw Error("WebGL 2 is required.");
  const [wasm, frag, ...images] = await Promise.all([
    fetch("sunder.wasm")
      .then((r) => r.arrayBuffer())
      .then((b) => WebAssembly.instantiate(b)),
    fetch("sprite.frag").then((r) => r.text()),
    ...["sky", "head", "scale", "blade", "type"].map(async (name) => {
      const img = new Image();
      img.src = "assets/" + name + ".png";
      await img.decode();
      return img;
    }),
  ]);
  const program = gl.createProgram();
  gl.attachShader(program, shader(gl.VERTEX_SHADER, vs));
  gl.attachShader(program, shader(gl.FRAGMENT_SHADER, frag));
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program, gl.LINK_STATUS))
    throw Error(gl.getProgramInfoLog(program));
  gl.useProgram(program);
  gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, true);
  images.forEach((img, i) => {
    gl.activeTexture(gl.TEXTURE0 + i);
    gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, img);
    gl.generateMipmap(gl.TEXTURE_2D);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.uniform1i(
      gl.getUniformLocation(
        program,
        ["bg", "head", "scale", "blade", "type"][i],
      ),
      i,
    );
  });
  gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
  for (let i = 0; i < 4; i++) {
    gl.enableVertexAttribArray(i);
    gl.vertexAttribPointer(i, 4, gl.FLOAT, false, 64, i * 16);
    gl.vertexAttribDivisor(i, 1);
  }
  gl.enable(gl.BLEND);
  gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  const state = gl.getUniformLocation(program, "state"),
    e = wasm.instance.exports;
  e.__wasm_call_ctors?.();
  const handle = e.sunder_new(),
    cap = 1048576,
    ptr = e.blood_alloc(cap * 4, 16);
  const view = (n) => new Float32Array(e.memory.buffer, ptr, n);
  const sounds = Array.from({ length: 12 }, (_, i) =>
    view(e.sunder_sound(i, ptr, cap)).slice(),
  );
  const music = new Audio("assets/flight.wav");
  music.loop = true;
  let ac,
    buffers,
    muted = false,
    title = true,
    paused = false,
    auto = false,
    reset = false,
    held = false,
    press = false,
    x = 800,
    y = 450,
    end = 0;
  function audio() {
    if (!ac) {
      ac = new AudioContext();
      buffers = sounds.map((s) => {
        const b = ac.createBuffer(1, s.length, 48000);
        b.copyToChannel(s, 0);
        return b;
      });
    }
    if (paused || muted || title) {
      music.pause();
      ac.suspend();
    } else {
      ac.resume();
      music.play().catch(() => {});
    }
  }
  function start(watch) {
    title = paused = held = press = false;
    auto = watch;
    reset = true;
    end = 0;
    music.currentTime = 0;
    audio();
  }
  function down() {
    if (title || auto || end > 160 || end < -47) {
      start(false);
      return;
    }
    if (paused) {
      paused = false;
      audio();
      return;
    }
    held = press = true;
  }
  function point(ev) {
    const b = canvas.getBoundingClientRect();
    x = ((ev.clientX - b.left) * 1600) / b.width;
    y = ((ev.clientY - b.top) * 900) / b.height;
  }
  canvas.onpointerdown = (ev) => {
    if (ev.isPrimary) {
      canvas.setPointerCapture(ev.pointerId);
      point(ev);
      down();
    }
  };
  canvas.onpointermove = (ev) => {
    if (ev.isPrimary) point(ev);
  };
  canvas.onpointerup = (ev) => {
    if (ev.isPrimary) {
      point(ev);
      held = false;
    }
  };
  canvas.onpointercancel = () => {
    held = false;
  };
  window.onkeydown = (ev) => {
    if (ev.repeat || ev.metaKey || ev.ctrlKey) return;
    switch (ev.code) {
      case "Space":
        ev.preventDefault();
        down();
        break;
      case "KeyA":
        start(true);
        break;
      case "KeyR":
        start(false);
        break;
      case "KeyM":
        muted = !muted;
        audio();
        break;
      case "KeyF":
        document.fullscreenElement
          ? document.exitFullscreen()
          : document.body.requestFullscreen();
        break;
      case "Escape":
      case "KeyP":
        if (!title && !end) {
          paused = !paused;
          audio();
        }
        break;
    }
  };
  window.onkeyup = (ev) => {
    if (ev.code === "Space") held = false;
  };
  window.onblur = () => {
    held = press = false;
    if (!title && !end) {
      paused = true;
      audio();
    }
  };
  let last = 0,
    dt = 0;
  function frame(now) {
    dt += Math.min(100, now - last);
    last = now;
    let count = 0;
    while (dt >= 1000 / 60) {
      dt -= 1000 / 60;
      view(32).fill(0);
      count = e.sunder_frame(
        handle,
        title ? now / 1000 : x,
        y,
        (held || press ? 1 : 0) |
          (auto ? 2 : 0) |
          (paused ? 4 : 0) |
          (title ? 8 : 0) |
          (reset ? 16 : 0),
        ptr,
        cap,
      );
      press = reset = false;
      const meta = view(32);
      end = meta[3];
      music.volume =
        (end > 0 && end < 30 ? 0.1 : end > 90 || end < -25 ? 0.27 : 0.72) *
        (1 - 0.28 * meta[2]);
      if (ac && !paused && !muted)
        buffers.forEach((buffer, i) => {
          if (meta[i + 8]) {
            const node = ac.createBufferSource(),
              gain = ac.createGain();
            node.buffer = buffer;
            gain.gain.value = [
              0.33, 0.33, 0.2, 0.39, 0.39, 0.39, 0.46, 0.42, 0.3, 0.11, 0.4,
              0.32,
            ][i];
            node.connect(gain).connect(ac.destination);
            node.start();
          }
        });
    }
    if (count) {
      const data = view(count + 32);
      gl.uniform3f(state, title ? now / 1000 : data[0], data[1], data[2]);
      gl.bufferData(gl.ARRAY_BUFFER, data.subarray(32), gl.STREAM_DRAW);
      gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, count / 16);
      status.hidden = true;
    }
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
}
run().catch((err) => {
  console.error(err);
  status.textContent = err.message;
});
