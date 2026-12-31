const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const wasm = fs.readFileSync(path.join(__dirname, "../../build/splinter/storm.wasm"));
const e = new WebAssembly.Instance(new WebAssembly.Module(wasm)).exports;
const count = 4096 * 6;
const ptr = e.blood_alloc(count * 8, 16);
const state = new Float64Array(e.memory.buffer, ptr, count);
e.storm_init(ptr, count);
for (let t = 0; t < 61; t++) e.storm_step(0, 0, 0, ptr, count);
const snapshot = state.slice();

function future(power) {
  state.set(snapshot);
  e.storm_step(0.88, -0.06, power, ptr, count);
  for (let t = 62; t < 720; t++) e.storm_step(0, 0, 0, ptr, count);
  assert(state.every(Number.isFinite));
  for (let i = 1; i < count; i += 6) assert(state[i] >= -3.785 - 1e-9);
  return Buffer.from(new Uint8Array(state.buffer, ptr, state.byteLength));
}
const split = future(15);
assert(!split.equals(future(0)));
assert(split.equals(future(15)));
console.log("Split diverged and replayed byte-for-byte through tick 720.");
