import {BloodMemory, loadWasm} from "../../platforms/web/wasm.mjs";
const $ = (selector) => document.querySelector(selector);
const canvas = $("canvas"),
  ctx = canvas.getContext("2d"),
  slider = $("input");
const N = 4096,
  size = N * 6,
  end = 720;
const {exports:e} = await loadWasm('./storm.wasm');
const memory = new BloodMemory(e);
function allocate() {
  const ptr = memory.alloc(size, 8);
  return { ptr, state: () => memory.doubles(ptr) };
}
const live = allocate(),
  original = allocate(),
  replay = allocate();
e.storm_init(live.ptr, size);
const initial = live.state().slice();
original.state().set(initial);
let tick = 0,
  fork = null,
  paused = false,
  carry = 0;
const checkpoints = new Map();
function step(world, t, event) {
  const impulse = event?.tick === t;
  e.storm_step(
    impulse ? event.x : 0,
    impulse ? event.y : 0,
    impulse ? 15 : 0,
    world.ptr,
    size,
  );
}
function advance() {
  if (fork && tick >= fork.tick) step(original, tick, null);
  step(live, tick++, fork);
  if (tick % 30 === 0)
    checkpoints.set(tick, {
      live: live.state().slice(),
      original: fork && tick > fork.tick ? original.state().slice() : null,
    });
}
function seek(target) {
  tick = Math.floor(target / 30) * 30;
  while (tick && !checkpoints.has(tick)) tick -= 30;
  const snapshot = checkpoints.get(tick);
  live.state().set(snapshot?.live ?? initial);
  original.state().set(snapshot?.original ?? live.state());
  while (tick < target) {
    if (tick === fork?.tick) original.state().set(live.state());
    advance();
  }
}
function pause(value) {
  paused = value;
  $("#pause").textContent = paused ? "Play" : "Pause";
  carry = 0;
}
function reset() {
  checkpoints.clear();
  fork = null;
  history.replaceState(null, "", location.href.split("#")[0]);
  seek(0);
  $("#proof").textContent = "";
  pause(false);
}
$("#pause").onclick = () => {
  if (tick === end) seek(0);
  pause(!paused);
};
$("#reset").onclick = reset;
slider.oninput = () => {
  pause(true);
  seek(+slider.value);
};
$("#verify").onclick = async () => {
  pause(true);
  const target = tick,
    event = fork,
    expected = live.state().slice();
  $("#verify").disabled = true;
  $("#proof").textContent = "REPLAYING…";
  replay.state().set(initial);
  for (let t = 0; t < target; t++) {
    step(replay, t, event);
    if (t % 30 === 0) await new Promise(requestAnimationFrame);
  }
  const bytes = new Uint8Array(replay.state().buffer, replay.ptr, size * 8);
  const match = new Uint8Array(expected.buffer).every((v, i) => v === bytes[i]);
  $("#proof").textContent =
    event !== fork ? "" : (match ? "BIT-EXACT" : "MISMATCH") + " @ " + target;
  $("#verify").disabled = false;
};
window.onkeydown = (event) => {
  if (event.code === "Space" && event.target.tagName !== "BUTTON") {
    event.preventDefault();
    $("#pause").click();
  }
  if (event.code === "KeyR") reset();
};

const bloom = document.createElement("canvas");
const blur = bloom.getContext("2d");
let w, h, unit, sky;
function resize() {
  const scale = Math.min(devicePixelRatio, 1.5);
  w = canvas.width = innerWidth * scale;
  h = canvas.height = innerHeight * scale;
  unit = Math.min(w / 13, h / 8.6);
  bloom.width = Math.ceil(w / 8);
  bloom.height = Math.ceil(h / 8);
  sky = document.createElement("canvas");
  sky.width = w;
  sky.height = h;
  const c = sky.getContext("2d");
  c.fillStyle = "#040509";
  c.fillRect(0, 0, w, h);
  c.translate(w / 2, h / 2);
  c.rotate(-0.29);
  let seed = 717;
  const random = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  for (let i = 0; i < 180; i++) {
    const x = (random() - 0.5) * w * 1.6,
      y = (random() - 0.5) * h * 0.72;
    const r = unit * (0.45 + random() * 2);
    const g = c.createRadialGradient(x, y, 0, x, y, r);
    g.addColorStop(0, i % 3 ? "#324b8311" : "#bf522418");
    g.addColorStop(1, "transparent");
    c.fillStyle = g;
    c.fillRect(x - r, y - r, 2 * r, 2 * r);
  }
  for (let i = 0; i < 4500; i++) {
    c.fillStyle = "rgba(225,234,255," + random() ** 4 * 0.74 + ")";
    const s = 0.4 + random() ** 6 * 1.6;
    c.fillRect((random() - 0.5) * (w + h), (random() - 0.5) * (w + h), s, s);
  }
}
window.onresize = resize;
resize();
const angle = -0.29,
  cos = Math.cos(angle),
  sin = Math.sin(angle);
canvas.onpointerdown = (ev) => {
  if (tick === end) seek(0);
  // A new experiment always starts from the unperturbed history.
  if (fork && tick > fork.tick) live.state().set(original.state());
  original.state().set(live.state());
  checkpoints.clear();
  const x = ((ev.clientX / innerWidth - 0.5) * w) / unit,
    y = ((ev.clientY / innerHeight - 0.5) * h) / unit;
  fork = { tick, x: x * cos + y * sin, y: (x * sin - y * cos) / 0.92 };
  history.replaceState(null, "", "#split=" + [tick, fork.x, fork.y].join(","));
  $("#proof").textContent = "";
  pause(false);
};

// Round-trip the exact double coordinates. No state buffers travel in the URL.
const saved = location.hash.match(/^#split=([^,]+),([^,]+),([^,]+)$/);
if (saved) {
  const [at, x, y] = saved.slice(1).map(Number);
  if (
    Number.isInteger(at) &&
    at >= 0 &&
    at < end &&
    Math.abs(x) <= 100 &&
    Math.abs(y) <= 100
  ) {
    fork = { tick: at, x, y };
    seek(Math.max(0, at - 45));
  }
}
function glow(radius, color) {
  const g = ctx.createRadialGradient(0, 0, 0, 0, 0, radius);
  g.addColorStop(0, color);
  g.addColorStop(1, "transparent");
  ctx.fillStyle = g;
  ctx.fillRect(-radius, -radius, 2 * radius, 2 * radius);
}
function shards(world, ghost, front) {
  const a = world.state();
  ctx.globalCompositeOperation = "lighter";
  const colors = ghost
    ? ["#27cfff88"]
    : ["#ee491c85", "#ff8a36bb", "#ffcb79ee", "#fff5cd"];
  for (let j = 0; j < colors.length; j++) {
    ctx.beginPath();
    for (let i = j * 6; i < size; i += colors.length * 6) {
      const z = a[i + 2] * 0.92 + a[i + 1] * 0.392;
      if (z > 0 !== front) continue;
      const x = a[i],
        y = a[i + 2] * 0.392 - a[i + 1] * 0.92;
      const trail = 0.025 + (i % 17) * 0.004;
      ctx.moveTo(x, y);
      ctx.lineTo(
        x - a[i + 3] * trail,
        y - (a[i + 5] * 0.392 - a[i + 4] * 0.92) * trail,
      );
    }
    ctx.strokeStyle = colors[j];
    ctx.lineWidth = ghost ? 0.012 : 0.037 - 0.006 * j;
    ctx.stroke();
  }
}
function draw() {
  const split = fork && tick > fork.tick;
  ctx.drawImage(sky, 0, 0);
  ctx.save();
  ctx.translate(w / 2, h / 2);
  ctx.rotate(angle);
  ctx.scale(unit, unit);
  ctx.save();
  ctx.scale(1, 0.4);
  glow(7, "#ff63088c");
  ctx.restore();
  if (split) shards(original, true, false);
  shards(live, false, false);
  ctx.globalCompositeOperation = "source-over";
  glow(2.6, "#ff7024");
  ctx.beginPath();
  ctx.arc(0, 0, 1.08, 0, Math.PI * 2);
  ctx.fillStyle = "#020104";
  ctx.fill();
  ctx.shadowColor = "#ff6c11";
  ctx.shadowBlur = unit * 0.22;
  ctx.strokeStyle = "#ffae52";
  ctx.lineWidth = 0.066;
  ctx.stroke();
  ctx.strokeStyle = "#ffffdb";
  ctx.lineWidth = 0.024;
  ctx.stroke();
  ctx.shadowBlur = 0;
  if (split) {
    shards(original, true, true);
    const age = (tick - fork.tick) / 60;
    if (age < 1) {
      ctx.beginPath();
      ctx.arc(fork.x, -fork.y * 0.92, age * 7, 0, Math.PI * 2);
      ctx.strokeStyle = "rgba(255,230,180," + (1 - age) + ")";
      ctx.lineWidth = 0.028;
      ctx.stroke();
    }
  }
  shards(live, false, true);
  ctx.restore();
  // Gather the brightest trails at low resolution for a soft halo.
  blur.drawImage(canvas, 0, 0, bloom.width, bloom.height);
  ctx.save();
  ctx.globalCompositeOperation = "lighter";
  ctx.globalAlpha = 0.52;
  ctx.drawImage(bloom, 0, 0, w, h);
  ctx.restore();
  slider.value = tick;
  $("#time").textContent = String(tick).padStart(3, "0") + " / " + end;
  $("#mode").textContent = fork ? "SPLIT @ " + fork.tick : "SINGLE TIMELINE";
  $("#hint").innerHTML = fork
    ? "<em>Blue · original</em> &nbsp; / &nbsp; Gold · impulse &nbsp; · &nbsp; Drag to rewind"
    : "Click anywhere in the orbit to split time";
}
let last = performance.now(),
  painted = -1;
function frame(now) {
  if (!paused) {
    carry += Math.min(100, now - last) * 0.06;
    while (carry >= 1) {
      if (tick === end) {
        if (fork) {
          pause(true);
          break;
        }
        seek(0);
      }
      if (tick === fork?.tick) original.state().set(live.state());
      advance();
      carry--;
    }
  }
  if (painted !== tick || paintedSky !== sky || paintedFork !== fork) {
    draw();
    painted = tick;
    paintedSky = sky;
    paintedFork = fork;
  }
  last = now;
  requestAnimationFrame(frame);
}
let paintedSky, paintedFork;
requestAnimationFrame(frame);
