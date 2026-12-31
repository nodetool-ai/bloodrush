// Feed elapsed wall seconds from requestAnimationFrame. Only whole simulation
// ticks run. Keep the fractional remainder for substep presentation and
// discard excess wall time after a stall. Returning false ends the batch.
export class FixedStep {
  constructor(hz = 60, maxDelta = .14) {
    if (!(hz > 0) || !(maxDelta > 0) || !Number.isFinite(hz * maxDelta))
      throw RangeError('Invalid simulation frequency or time limit');
    this.hz = hz;
    this.maxDelta = maxDelta;
    this.reset();
  }
  reset() { this.elapsed = 0; }
  get phase() { return this.elapsed * this.hz; }
  advance(seconds, step, rate = 1) {
    if (!Number.isFinite(seconds) || !Number.isFinite(rate) || rate < 0)
      throw RangeError('Invalid elapsed time or playback rate');
    const dt = 1 / this.hz;
    this.elapsed += Math.min(this.maxDelta, Math.max(0, seconds)) * rate;
    let count = 0;
    while (this.elapsed >= dt) {
      this.elapsed -= dt;
      count++;
      if (step(dt) === false) {
        this.reset();
        break;
      }
    }
    return count;
  }
}

// Track sustained slow frames separately from the simulation clock. The
// caller decides which scenes can adapt and when to restore full quality.
export class AdaptiveResolution {
  constructor({budget = 37, frames = 15, minimum = .58, factor = .82} = {}) {
    this.budget = budget;
    this.frames = frames;
    this.minimum = minimum;
    this.factor = factor;
    this.reset();
  }
  reset() { this.pressure = 0; }
  sample(ms, scale) {
    this.pressure = Math.max(0, this.pressure + (ms > this.budget ? 1 : -.39));
    if (this.pressure < this.frames) return scale;
    this.reset();
    return scale > this.minimum ? Math.max(this.minimum, scale * this.factor) : scale;
  }
}

// Disabled storage, invalid data and quota exhaustion are recoverable.
// Resolve the store lazily because accessing localStorage can itself throw.
export function localStore(prefix, resolve = () => globalThis.localStorage) {
  return {
    read(key, fallback) {
      try { return JSON.parse(resolve().getItem(prefix + key)) ?? fallback; }
      catch { return fallback; }
    },
    write(key, value) {
      try { resolve().setItem(prefix + key, JSON.stringify(value)); return true; }
      catch { return false; }
    }
  };
}
