const assert = require("node:assert/strict");
const bytes = require("node:fs").readFileSync(__dirname + "/../../build/tide/tide.wasm");
const e = new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports;
const size = 144 * 96 * 9;
const p = e.blood_alloc(size * 8, 16);
const a = new Float64Array(e.memory.buffer, p, size);
for (let i = 0; i < size; i += 9) {
  a[i] = (i / 9 % 144) / 128;
  a[i + 1] = Math.max(0, 0.75 - a[i]);
}
const initial = a.slice();
function run(ticks) {
  for (let t = 0; t < ticks; t++) assert.equal(e.tick(p, size), 0);
  assert(a.every(Number.isFinite));
  let volume = 0;
  for (let i = 0; i < size; i += 9) {
    assert(a[i + 1] >= 0 && a[i + 4] >= 0 && a[i + 4] <= a[i + 1]);
    volume += a[i + 1];
  }
  return volume;
}
run(10);
assert.deepEqual(a, initial);
for (let i = 0; i < size; i += 9) {
  a[i] = 0;
  a[i+1] = i / 9 % 144 < 60 ? 1 : 0;
}
const dam = a.slice();
function replay() {
  a.set(dam);
  e.splash(p, size, 30, 30, 4);
  assert(Math.abs(run(120) - 60 * 96) < 1e-8);
  assert(a[9*80 + 1] > 0);
  return a.slice();
}
assert.deepEqual(replay(), replay());
console.log("Still lake, wetting front, volume, foam bounds and replay passed.");
a.set(initial);
const before = run(1);
for (let t = 0; t < 600; t++) {
  if (t % 4 === 0) e.splash(p, size, (t * 13) % 100, (t * 7) % 96, 3.5);
  const drift = Math.abs(run(1) - before);
  assert(drift < 1e-8, "volume drift at step " + t + " = " + drift);
}
console.log("600 steps with repeated shoreline impacts passed.");
