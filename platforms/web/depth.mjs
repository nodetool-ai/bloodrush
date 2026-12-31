import {texture} from "./gl.mjs";

// Render solid surfaces together, then sample their depth from the spray
// pass. Keep the depth texture detached from the active draw framebuffer.
export function depthTarget(gl,unit=2,maxSamples=4) {
  const available = format =>
    gl.getInternalformatParameter(gl.RENDERBUFFER, format, gl.SAMPLES);
  const supported = available(gl.DEPTH_COMPONENT24);
  const samples = available(gl.RGBA8).find(n => n <= maxSamples && supported.includes(n)) || 0;
  const scene = gl.createFramebuffer();
  const color = gl.createRenderbuffer();
  const depth = gl.createRenderbuffer();
  const resolved = gl.createFramebuffer();
  const previous = gl.getParameter(gl.ACTIVE_TEXTURE);
  const target = texture(gl,unit,gl.NEAREST);
  gl.activeTexture(previous);
  let width = 0, height = 0;

  function check() {
    if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE)
      throw Error("Failed to allocate the depth buffer");
  }
  function allocate(buffer, internalFormat, attachment) {
    gl.bindRenderbuffer(gl.RENDERBUFFER, buffer);
    gl.renderbufferStorageMultisample(gl.RENDERBUFFER, samples, internalFormat, width, height);
    gl.framebufferRenderbuffer(gl.FRAMEBUFFER, attachment, gl.RENDERBUFFER, buffer);
  }
  function begin(w, h) {
    gl.bindFramebuffer(gl.FRAMEBUFFER, scene);
    if (width === w && height === h) return;
    width = w;
    height = h;
    allocate(color, gl.RGBA8, gl.COLOR_ATTACHMENT0);
    allocate(depth, gl.DEPTH_COMPONENT24, gl.DEPTH_ATTACHMENT);
    check();
    const active = gl.getParameter(gl.ACTIVE_TEXTURE);
    gl.activeTexture(gl.TEXTURE0 + unit);
    gl.bindTexture(gl.TEXTURE_2D, target);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH_COMPONENT24, w, h, 0,
      gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, null);
    gl.activeTexture(active);
    gl.bindFramebuffer(gl.FRAMEBUFFER, resolved);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, target, 0);
    gl.drawBuffers([gl.NONE]);
    gl.readBuffer(gl.NONE);
    check();
    gl.bindFramebuffer(gl.FRAMEBUFFER, scene);
  }
  function resolve() {
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, resolved);
    gl.blitFramebuffer(0,0,width,height, 0,0,width,height, gl.DEPTH_BUFFER_BIT, gl.NEAREST);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, null);
    gl.blitFramebuffer(0,0,width,height, 0,0,width,height, gl.COLOR_BUFFER_BIT, gl.NEAREST);
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, null);
  }
  function release() {
    gl.deleteRenderbuffer(color);
    gl.deleteRenderbuffer(depth);
    gl.deleteFramebuffer(scene);
    gl.deleteFramebuffer(resolved);
    gl.deleteTexture(target);
  }
  return {begin, resolve, release, samples, texture:target};
}
