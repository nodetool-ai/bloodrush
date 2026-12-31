import {BloodMemory} from './wasm.mjs';

// Offsets match game2d.racing.telemetry. Each adapter verifies the layout
// against the compiled library before reading its first record.
export const HEADER = 32, STRIDE = 144, WHEELS = 48, WHEEL_STRIDE = 24;
export const SUBSTEPS = 8, SAMPLE = STRIDE + 8, FOOTPRINT = 20, GHOST_WORDS = 23;
export const record = (frame, i = 0) => frame.subarray(HEADER + i * STRIDE, HEADER + (i + 1) * STRIDE);
export const wheel = (car, i) => car.subarray(WHEELS + WHEEL_STRIDE * i, WHEELS + WHEEL_STRIDE * (i+1));

// The host owns history and storage. Blood owns the physics sample layout,
// substep reconstruction, contact emission and compressed ghost format.
export class RaceStream extends BloodMemory {
  constructor(exports, api, capacity) {
    super(exports);
    this.api = api;
    this.film = new WeakMap();
    this.state = this.alloc(HEADER + STRIDE * capacity);
    this.next = this.alloc(this.capacity(this.state));
    this.result = this.alloc(this.capacity(this.state));
    this.scratch = this.alloc(Math.max((SUBSTEPS-1)*SAMPLE, capacity*4*FOOTPRINT));
    const format = [HEADER, STRIDE, WHEELS, WHEEL_STRIDE, SUBSTEPS, SAMPLE, FOOTPRINT, GHOST_WORDS];
    if (!api.layout(this.scratch, format.length) || !format.every((n, i) => n === this.floats(this.scratch)[i])) {
      this.release();
      throw Error('Incompatible game2d.racing stream layout');
    }
  }
  snapshot(capture = false) {
    const n = this.api.state(this.h, this.state, this.capacity(this.state));
    if (!n) throw Error('Lost race handle');
    const frame = this.floats(this.state, n).slice();
    if (capture) {
      const size = this.api.samples(this.h, this.scratch, this.capacity(this.scratch));
      if (size) this.film.set(frame, this.floats(this.scratch, size).slice());
    }
    return frame;
  }
  // Inspect a single channel without reconstructing the other participants.
  carAt(tape, tick, driver = 0) {
    const i = Math.floor(tick), j = Math.floor((tick - i) * SUBSTEPS);
    if (!driver && j) {
      const samples = this.film.get(tape[i + 1]);
      const k = (j - 1) * SAMPLE;
      if (samples) return samples.subarray(k, k + STRIDE);
    }
    return record(tape[i], driver);
  }
  exposure(tape, tick) {
    const i = Math.floor(tick), j = Math.floor((tick - i) * SUBSTEPS);
    const first = tape[i], next = tape[i + 1];
    if (!j || !next) return first;
    const samples = this.film.get(next);
    if (!samples) return first;
    this.floats(this.state).set(first);
    this.floats(this.next).set(next);
    this.floats(this.scratch).set(samples);
    const count = this.api.exposure(this.state, first.length, this.next, next.length,
      this.scratch, samples.length, j, this.result, this.capacity(this.result));
    if (!count) throw Error('Invalid intermediate race frame');
    return this.floats(this.result, count).slice();
  }
  trails(last, frame) {
    this.floats(this.state).set(last);
    this.floats(this.next).set(frame);
    const n = this.api.trails(this.state,last.length,this.next,frame.length,this.scratch,this.capacity(this.scratch));
    return this.floats(this.scratch,n*FOOTPRINT).slice();
  }
  packGhost(car, out) {
    this.floats(this.state).set(car);
    if (!this.api.pack(this.state,car.length,this.scratch,GHOST_WORDS)) return false;
    out.set(new Int16Array(this.e.memory.buffer,this.scratch,GHOST_WORDS));
    return true;
  }
  unpackGhost(words) {
    if (words.length !== GHOST_WORDS) return null;
    new Int16Array(this.e.memory.buffer,this.scratch,GHOST_WORDS).set(words);
    if (!this.api.unpack(this.scratch,GHOST_WORDS,this.state,STRIDE)) return null;
    return this.floats(this.state, STRIDE).slice();
  }
}
