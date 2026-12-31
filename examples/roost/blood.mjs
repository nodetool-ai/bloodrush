import {loadWasm} from '../../platforms/web/wasm.mjs';
import {RaceStream, HEADER, STRIDE, record, wheel} from '../../platforms/web/racing.mjs';

export {HEADER, STRIDE, record, wheel};
export const PARTS = 56, VERTEX = 12;
export const GARAGE = 0, RACE = 1, TRIAL = 2, SHOW = 3, BENCH = 4, PRACTICE = 5;

export class Blood extends RaceStream {
  constructor(wasm, course = 0) {
    const e = wasm.exports;
    e.__wasm_call_ctors?.();
    super(e, {
      state:e.roost_state, samples:e.roost_samples, exposure:e.roost_exposure, layout:e.roost_layout,
      trails:e.roost_trails, pack:e.roost_pack, unpack:e.roost_unpack,
    }, 6);
    this.palette = this.alloc(PARTS * 16 * 6);
    this.stations = this.alloc(32768);
    this.setCourse(course);
  }
  setCourse(id) {
    const handle = this.e.roost_new(id);
    if (!handle) throw Error('Unknown course');
    if (this.h) this.e.roost_drop(this.h);
    this.h = handle;
    this.id = id;
    const n = this.e.roost_course(handle, this.stations, this.capacity(this.stations));
    this.course = this.floats(this.stations, n * 8).slice();
  }
  start(mode) {
    if (!this.e.roost_start(this.h, mode)) throw Error('Unknown race mode');
    return this.snapshot();
  }
  rig(id) { return this.e.roost_rig(this.h, id); }
  tune(settings) { return this.e.roost_setup(this.h, ...settings); }
  step(drive = 0, steer = 0, brake = 0, flags = 0, assist = 2) {
    return this.e.roost_step(this.h, drive, steer, brake, flags, assist);
  }
  transforms(frame, ghost = null) {
    const data=this.floats(this.state);
    data.set(frame);
    if(ghost) {
      data.set(ghost,frame.length);
      data[4]++;
    }
    const n = this.e.roost_pose(this.state, frame.length + (ghost?STRIDE:0), this.palette, this.capacity(this.palette));
    if (!n) throw Error('Invalid pose');
    return this.floats(this.palette, n * 16);
  }
  camera(frame, {view = 0, index = 0, az = 0, el = 0, zoom = 1}) {
    this.floats(this.state).set(frame);
    if (!this.e.roost_camera(this.h, this.state, frame.length, view, index, az, el, zoom, this.scratch, 12))
      throw Error('Invalid camera rig');
    return this.floats(this.scratch, 12).slice();
  }
  mesh(kind, maxFloats = 1900000, maxIndices = 600000) {
    return this.indexedMesh((...args) => this.e.roost_mesh(this.h, kind, ...args), maxFloats, maxIndices);
  }
  close() {
    if (this.h) this.e.roost_drop(this.h);
    this.release();
    this.h = 0;
  }
}
export async function loadBlood(course) {
  return new Blood(await loadWasm('./roost.wasm'), course);
}
