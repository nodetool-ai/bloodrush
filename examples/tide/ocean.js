import {waterView} from "../../platforms/web/water-view.mjs";
import {BloodMemory, loadWasm} from "../../platforms/web/wasm.mjs";
const {exports:e} = await loadWasm('./tide.wasm');
const memory = new BloodMemory(e);
const W = 144, H = 96, size = W * H * 9;
const ptr = memory.alloc(size, 8);
const cells = () => memory.doubles(ptr);
const pixels = new Float32Array(W * H * 4);
const draw = await waterView(document.querySelector("canvas"), W, H);
export { e, W, H, size, ptr, cells };
export function render(tick, offset = 0, course = -1) {
  const a = cells();
  let volume = 0;
  for (let k = 0; k < W*H; k++) {
    const i = 9*k, h = a[i+1];
    volume += h;
    pixels[4*k] = a[i]+h;
    pixels[4*k+1] = h;
    pixels[4*k+2] = a[i+4]/Math.max(.001,h);
    pixels[4*k+3] = a[i];
  }
  draw(pixels, tick, offset, course);
  return volume;
}
