// Run after scripts/build-roost.sh. No browser or npm dependencies.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {Blood, record, wheel, PARTS, STRIDE, VERTEX, HEADER, RACE, TRIAL, BENCH, PRACTICE} from '../blood.mjs';
import {lapTape, encodeLap, decodeLap, ghostCar} from '../../../platforms/web/ghost.mjs';
import {landings, trace} from '../../../platforms/web/replay.mjs';
import {factory, settings, solverSetup} from '../setup.mjs';
import {cameraFrame, perspective, project} from '../../../platforms/web/matrix.mjs';

const bytes = readFileSync(new URL('../../../build/roost/roost.wasm', import.meta.url));
const game = new Blood((await WebAssembly.instantiate(bytes)).instance);
const finite = data => assert.ok(data.length && data.every(Number.isFinite));
const capture = 4;
const captureFrame = () => game.snapshot(true);
const stock = () => assert.ok(game.tune(solverSetup(factory)));

function geometry(kind) {
  // Exercise the resize-and-retry path on a small buffer.
  const {vertices, indices} = kind === 2 ? game.mesh(kind, 64, 64) : game.mesh(kind);
  finite(vertices);
  assert.equal(vertices.length % VERTEX, 0);
  assert.equal(indices.length % 3, 0);
  for (let j = 0; j < vertices.length; j += VERTEX) {
    const n = Math.hypot(vertices[j+3], vertices[j+4], vertices[j+5]);
    assert.ok(Math.abs(n - 1) < .001, `mesh ${kind}, normal ${j / VERTEX}`);
    assert.ok(vertices[j+10] >= 0 && vertices[j+10] < PARTS);
  }
  for (const index of indices) assert.ok(index * VERTEX < vertices.length);
  return indices.length / 3;
}
function poses(frame, ghost = null) {
  const instance = game.transforms(frame, ghost);
  assert.equal(instance.length, (frame[4] + Number(!!ghost)) * PARTS * 16);
  finite(instance);
  for (let view = 0; view <= 10; view++)
    finite(game.camera(frame, {view, index:frame[4]-1, az:1.04, el:.48}));
}
function rigs() {
  game.start(BENCH);
  assert.equal(game.rig(4), 0);
  for (let id = 0; id < 4; id++) {
    assert.ok(game.rig(id));
    const tape = [game.snapshot()];
    let stroke = 0, load = 0, power = 0;
    for (let i = 1; i <= 420; i++) {
      game.step(i <= 190 ? 1 : 0, 0, i > 190 ? 1 : 0, capture);
      const frame = captureFrame();
      tape.push(frame);
      finite(frame);
      const car = record(frame);
      stroke = Math.max(stroke, Math.abs(wheel(car, 0)[0] - wheel(car, 1)[0]));
      let watts = 0;
      for (let w = 0; w < 4; w++) watts += wheel(car, w)[22] * frame[w < 2 ? 12 : 14];
      power = Math.max(watts, power);
      if (i === 180) poses(frame);
      if (id === 2 && i < 50) {
        for (let sub = 1; sub <= 8; sub++) {
          const time = i - 1 + sub / 8;
          const sample = game.exposure(tape, time);
          finite(sample);
          assert.equal(sample[7], time);
          load = Math.max(load, wheel(record(sample), 0)[6]);
        }
      }
    }
    const last = tape.at(-1);
    if (id === 0) assert.ok(stroke < .0001);
    if (id === 1) assert.ok(stroke > .018);
    if (id === 2) {
      const hits = landings(game, tape, 0);
      assert.equal(hits.length, 1);
      assert.equal(record(game.exposure(tape, hits[0] - .125))[46], 0);
      assert.ok(record(game.exposure(tape, hits[0]))[46] > 0);
      const plot = trace(game, tape, 0, hits[0], true, 0);
      assert.equal(plot.count, 480);
      assert.equal(plot.peak, load);
      assert.equal(wheel(record(game.exposure(tape, plot.at)), 0)[6], load);
      assert.equal(trace(game,tape,0,null,false).count, 960);
      console.log('Drop landing', hits[0]/60, 's, front left peak', load.toFixed(2), 'N');
      assert.equal(record(tape[10])[46], 0);
      assert.equal(record(last)[46], 4);
      assert.ok(load > 35);
    }
    if (id === 3) {
      assert.ok(power > 300);
      assert.ok(tape[180][12] > 12);
      assert.ok(Math.abs(last[12]) + Math.abs(last[14]) < .02);
      console.log('Dyno peak', Math.round(power), 'W');
    }
  }
}

function setupRange() {
  const sag = [];
  for (const bound of [2,3]) {
    const setup = settings.map(row => row[bound]);
    assert.ok(game.tune(solverSetup(setup)));
    game.start(BENCH);
    game.rig(2);
    for (let i=0; i<270; i++) game.step();
    const frame = game.snapshot();
    finite(frame);
    const corner = wheel(record(frame), 0);
    const expected = 2.92 * 9.81 / (4 * setup[0]);
    assert.ok(Math.abs(corner[0] - expected) < .00015);
    sag.push(corner[0]);
  }
  assert.ok(sag[0] > 2 * sag[1]);
  stock();
}

function repeatability() {
  const run = flags => {
    const tape = [game.start(PRACTICE)];
    for (let i = 0; i < 300; i++) {
      game.step(1, Math.sin(i / 19), 0, flags);
      tape.push(game.snapshot(!!flags));
    }
    return tape;
  };
  const clean = run(0), filmed = run(capture);
  assert.deepEqual(filmed, clean);
  assert.equal(game.exposure(clean, 18.5), clean[18]);
  const slow = game.exposure(filmed, 18.5);
  assert.equal(slow[0], 18.5);
  assert.ok(record(slow)[3] > record(clean[18])[3] && record(slow)[3] < record(clean[19])[3]);
  const tracks = game.trails(filmed[55], filmed[56]);
  finite(tracks);
  assert.equal(tracks.length % 20, 0);
  assert.ok(tracks.length <= 4 * 20);
  game.step(0, 0, 0, 2);
  assert.equal(game.trails(filmed.at(-1), game.snapshot()).length, 0);
}

function race(id) {
  game.setCourse(id);
  stock();
  finite(game.course);
  if (id) for (const kind of [3, 4, 5, 6]) geometry(kind);
  let frame = game.start(RACE);
  assert.equal(frame.length, HEADER + 5 * STRIDE);
  let air = 0, top = 0;
  let previous = frame;
  for (let i = 0; !record(frame)[40] && i < 6300; i++) {
    game.step(1, 0, 0, capture, 2);
    frame = captureFrame();
    finite(frame);
    const p = record(frame);
    air = Math.max(air, p[32]);
    top = Math.max(top, p[11]);
    if (i % 90 === 0) {
      const halfway = game.exposure([previous, frame], .5);
      finite(halfway);
      poses(halfway);
    }
    // At default zoom the tyres must remain in view, even on touchdowns.
    const cam = game.camera(frame, {view:0});
    const basis = cameraFrame(cam.slice(0,3), cam.slice(4,7), cam.slice(8,11));
    const {vp} = perspective(basis, cam[3], 16/9, [0,0], .012, 198);
    for (let j=0; j<4; j++) {
      const xy = project(vp, wheel(p,j).subarray(16,19));
      assert.ok(xy && xy.every(v => Math.abs(v) < 1));
    }
    previous = frame;
  }
  const car = record(frame);
  console.log(`Track ${id + 1} · ${frame[2].toFixed(1)} m · ${(car[40]/60).toFixed(2)} s · P${car[41]} · ${(top*3.6).toFixed(1)} km/h · ${air.toFixed(3)} s airborne · ${car[42]} resets`);
  assert.equal(car[36], 3);
  assert.equal(car[40], frame[0]);
  assert.equal(car[42], 0);
  assert.ok(top > 9);
  if (id !== 1) assert.ok(air > .08);
  const ranks = Array.from({length:5}, (_, i) => record(frame, i)[41]);
  assert.deepEqual(ranks.sort(), [1, 2, 3, 4, 5]);
  game.step(1);
  assert.deepEqual(game.snapshot(), frame);
}

function trial() {
  game.setCourse(1);
  stock();
  const tape = [game.start(TRIAL)];
  for (let i = 0; i < 1800 && !record(tape.at(-1))[36]; i++) {
    game.step(1);
    tape.push(game.snapshot());
  }
  const best = record(tape.at(-1))[39];
  const lap = lapTape(game,tape, best);
  assert.ok(best > 500 && lap);
  const decoded = decodeLap(encodeLap(lap), best);
  assert.deepEqual(decoded, lap);
  assert.equal(decodeLap('bad data', best), null);
  assert.equal(decodeLap(encodeLap(lap), best + 1), null);
  assert.equal(lapTape(game,tape, 0), null);
  assert.equal(ghostCar(game,lap, tape[0]), null);
  assert.equal(ghostCar(game,lap, tape[200]), null);
  // Cross the line at speed. The recorded standing start should now be behind.
  for (let i = 0; i < 16; i++) game.step(1);
  const current = game.snapshot();
  const ghost = ghostCar(game,decoded, current);
  finite(ghost);
  const original = record(tape[tape.length - 1 - best + 16]);
  for (let axis = 0; axis < 3; axis++)
    assert.ok(Math.abs(ghost[axis] - original[axis]) <= .00051);
  poses(current, ghost);
  assert.deepEqual(current, game.snapshot());
  console.log('Time trial ghost round-trip', best, 'ticks');
}

try {
  const triangles = Array.from({length:9}, (_, kind) => geometry(kind));
  assert.ok(triangles[0] > 50000 && triangles[0] > triangles[1] && triangles[1] > triangles[8]);
  console.log('Car triangles at each detail level', triangles[0], triangles[1], triangles[8]);
  stock();
  rigs();
  setupRange();
  repeatability();
  for (let id = 0; id < 3; id++) race(id);
  trial();
} finally {
  game.close();
}
console.log('ROOST RC WebAssembly checks passed');
