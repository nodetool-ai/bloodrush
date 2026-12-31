import { e, W, H, size, ptr, cells, render } from "./ocean.js";
const canvas = document.querySelector("canvas");
const output = document.querySelector("output");
let mode = 0, tick = 0, paused = false, carry = 0;
const modes = document.querySelectorAll("header button");
function reset(scene) {
  mode = scene;
  tick = carry = 0;
  modes.forEach((b, i) => b.setAttribute("aria-pressed", i === mode));
  const a = cells();
  a.fill(0);
  for (let k = 0; k < W * H; k++) {
    const x = k % W, z = Math.floor(k / W);
    const hill = (cx, cz, r, s) => 1.7 * Math.exp(-(((x-cx)/r)**2 + ((z-cz)/s)**2));
    const rock = Math.sin(x*.49 + z*.32)*Math.cos(z*.65)*.09 + Math.sin(x*.21-z*.18)*.12;
    const bed = mode === 1
      ? -0.5 + hill(79,24,7,17) + hill(79,72,7,17)
      : -1.02 + hill(99,28,21,16) + hill(81,43,11,9) + hill(24,93,26,23)
        + hill(148,78,23,23) + hill(46,8,7,6) + rock;
    a[k*9] = bed;
    a[k*9+1] = mode === 1 ? (x < 51 ? 1.55 : 0) : Math.max(0, -bed);
  }
  if (mode !== 1) e.splash(ptr,size,54,49,4);
  draw();
}
function draw() {
  const volume = render(tick);
  output.textContent = (volume*.14*.14).toFixed(2)+" m³  /  "+(tick/60).toFixed(2)+" s";
}
modes.forEach((b,i) => b.onclick = () => reset(i));
document.querySelector("#reset").onclick = () => reset(mode);
const pause = document.querySelector("#pause");
pause.onclick = () => {
  paused = !paused;
  pause.textContent = paused ? "Resume" : "Pause";
};
let pointer = null;
function aim(event) {
  const r = canvas.getBoundingClientRect();
  pointer = [(event.clientX-r.left)*W/r.width-.5, (event.clientY-r.top)*H/r.height-.5];
}
canvas.onpointerdown = event => {
  canvas.setPointerCapture(event.pointerId);
  aim(event);
};
canvas.onpointermove = event => {
  if (canvas.hasPointerCapture(event.pointerId)) aim(event);
};
let last = performance.now();
function frame(now) {
  if (!paused) {
    carry += Math.min(.067,(now-last)/1000);
    while (carry >= 1/60) {
      if (pointer) {
        e.splash(ptr,size,...pointer,2.1);
        pointer = null;
      }
      if (mode === 0 && tick % 150 === 0)
        e.splash(ptr,size,5,20+Math.sin(tick*.03)*15,4);
      if (mode === 2 && tick%5 === 0)
        e.splash(ptr,size,(tick*37)%W,(tick*71)%H,1.3);
      if (e.tick(ptr,size) > 0) throw Error("Water step budget exceeded");
      tick++;
      carry -= 1/60;
    }
    draw();
  }
  last = now;
  requestAnimationFrame(frame);
}
reset(0);
requestAnimationFrame(frame);
