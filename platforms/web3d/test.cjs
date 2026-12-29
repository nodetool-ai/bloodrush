const assert = require("node:assert/strict");
const bytes = require("node:fs").readFileSync("build/web3d/skyward.wasm");
const e = new WebAssembly.Instance(new WebAssembly.Module(bytes)).exports;
e.__wasm_call_ctors?.();
const cap = 1048576;
const ptr = e.blood_alloc(cap * 4, 16);
const view = () => new Float32Array(e.memory.buffer, ptr, cap);
const handle = e.web3d_new(ptr, cap);
assert(handle);
const mesh = view()[0];
assert(mesh > 0 && mesh % 8 === 0);
function step(keys) {
  assert.equal(e.web3d_step(handle, keys, ptr, cap), 1);
  const data = view();
  assert(data.subarray(0, 1604).every(Number.isFinite));
  return data.slice(1600, 1604);
}
function frame() {
  const size = e.web3d_frame(handle, false, ptr, cap);
  assert(size > 0 && size % 20 === 0 && size + 44 <= cap);
  const data = view();
  assert(data.subarray(0, size + 44).every(Number.isFinite));
  for (let i = 44; i < size + 44; i += 20) {
    assert(data[i + 16] + data[i + 17] <= mesh / 8);
  }
}
frame();
assert.equal(step(16384)[0], 1);
assert.equal(step(2048)[0], 1);
assert.equal(step(2)[0], 0);
let state = step(3);
for (let i = 0; !state[3] && i < 1800; i++) {
  if (state[0] % 60 === 0) frame();
  state = step(0);
}
assert.equal(state[3], 1);
assert(state[1] > 0);
frame();
console.log("Course complete", { ticks: state[0], score: state[1], falls: state[2] });
