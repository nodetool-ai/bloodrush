import {texture} from "./gl.mjs";

// Seed the GPU ripple and spray textures independently of the simulated sea.
export function randomStream(seed) {
  let n=seed;
  return ()=>{
    n=(n+0x9e3779b9)|0;
    let v=Math.imul(n^(n>>>16),0x21f0aaad);
    v=Math.imul(v^(v>>>15),0x735a2d97);
    return ((v^(v>>>15))>>>0)/4294967296;
  };
}

// Periodic height, signed slopes and fine spray noise. Derive the slopes before
// building mip levels so small ripples average out when seen at a distance.
export function waterTexture(size, random) {
  const height = new Float32Array(size * size);
  const bytes = new Uint8ClampedArray(size * size * 4);
  const smooth = t => t * t * (3 - 2 * t);
  const mix = (a, b, t) => a + (b - a) * t;
  const wrap = (i, n) => (i + n) % n;
  for (let n = 8; n <= size / 4; n *= 2) {
    const values = Float32Array.from({ length: n * n }, random);
    const value = (x, y) => values[wrap(y, n) * n + wrap(x, n)];
    const amplitude = .54 * (8 / n) ** .82;
    for (let y = 0; y < size; y++) {
      const v = y * n / size, j = Math.floor(v), fy = smooth(v - j);
      for (let x = 0; x < size; x++) {
        const u = x * n / size, i = Math.floor(u), fx = smooth(u - i);
        const a = mix(value(i, j), value(i + 1, j), fx);
        const b = mix(value(i, j + 1), value(i + 1, j + 1), fx);
        height[y * size + x] += (mix(a, b, fy) - .5) * amplitude;
      }
    }
  }
  const h = (x, y) => height[wrap(y, size) * size + wrap(x, size)];
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const k = 4 * (y * size + x);
      bytes[k] = 128 + (h(x+1,y) - h(x-1,y)) * 1540;
      bytes[k+1] = 128 + (h(x,y+1) - h(x,y-1)) * 1540;
      bytes[k+2] = 128 + h(x,y) * 295;
      bytes[k+3] = 255 * random();
    }
  }
  return new Uint8Array(bytes.buffer);
}

// Filter slopes and foam detail at the scale of a screen pixel.
export function rippleTexture(gl,unit,random,size=512) {
  const tex=texture(gl,unit,gl.LINEAR_MIPMAP_LINEAR,true);
  gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,size,size,0,gl.RGBA,gl.UNSIGNED_BYTE,waterTexture(size,random));
  gl.generateMipmap(gl.TEXTURE_2D);
  return tex;
}
