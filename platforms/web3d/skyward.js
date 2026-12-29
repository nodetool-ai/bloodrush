import { renderer } from "./renderer.js";
const $ = (id) => document.getElementById(id);
async function boot() {
  const bytes = await fetch("skyward.wasm").then((r) => r.arrayBuffer());
  const e = (await WebAssembly.instantiate(bytes)).instance.exports;
  e.__wasm_call_ctors?.();
  const cap = 1048576,
    p = e.blood_alloc(cap * 4, 16),
    view = () => new Float32Array(e.memory.buffer, p, cap);
  const h = e.web3d_new(p, cap);
  if (!h) throw Error("Scene initialization failed");
  const canvas = document.querySelector("canvas"),
    render = renderer(canvas, view().subarray(1, 1 + view()[0]));
  let keys = 0,
    edge = 0,
    paused = false,
    ac,
    next = 0,
    muted = false;
  // Touch browsers may grant audio activation only on release.
  function unlock(ev) {
    if (muted || paused || ac?.state === "running") return;
    if (ev.target === $("mute") || ev.code === "KeyM") return;
    sound();
  }
  for (const event of ["pointerdown", "pointerup", "touchend", "keydown"])
    window.addEventListener(event, unlock, { capture: true, passive: true });
  function sound() {
    if (muted || paused) ac?.suspend();
    else {
      ac ??= new AudioContext();
      ac.resume();
    }
    $("mute").textContent = muted ? "Sound off" : "Sound on";
  }
  function play(samples) {
    if (muted || paused || ac?.state !== "running") return;
    if (next > ac.currentTime + 0.12) return;
    const b = ac.createBuffer(2, 800, 48000);
    for (let c = 0; c < 2; c++) {
      let a = b.getChannelData(c);
      for (let i = 0; i < 800; i++) a[i] = samples[2 * i + c];
    }
    const node = ac.createBufferSource();
    node.buffer = b;
    node.connect(ac.destination);
    next = Math.max(ac.currentTime + 0.025, next);
    node.start(next);
    next += 1 / 60;
  }
  function pause(value) {
    paused = value;
    keys = edge = 0;
    clearTouch();
    $("pause").textContent = paused ? "Resume" : "Pause";
    sound();
  }
  function reset(auto) {
    pause(false);
    edge = auto ? 3 : 2;
  }
  $("watch").onclick = () => reset(true);
  $("reset").onclick = () => reset(false);
  $("pause").onclick = () => pause(!paused);
  $("mute").onclick = () => {
    muted = !muted;
    sound();
  };
  const map = {
    KeyA: 64,
    KeyD: 128,
    KeyW: 16384,
    KeyS: 256,
    ArrowLeft: 4,
    ArrowRight: 8,
    ArrowUp: 16384,
    ArrowDown: 16,
    Space: 32,
    KeyQ: 32768,
    KeyE: 65536,
  };
  function press(bit) {
    if (bit === 32) edge |= bit;
    else keys |= bit;
  }
  window.onkeydown = (ev) => {
    if (ev.metaKey || ev.ctrlKey) return;
    if (map[ev.code]) ev.preventDefault();
    if (ev.repeat) return;
    if (ev.code === "KeyR") reset(false);
    if (ev.code === "KeyP") pause(!paused);
    if (ev.code === "KeyM") $("mute").click();
    press(map[ev.code] || 0);
  };
  window.onkeyup = (ev) => (keys &= ~map[ev.code]);
  window.onblur = () => pause(true);

  const stick = $("stick"),
    knob = stick.firstElementChild;
  const held = new Map();
  let movement = 0;
  function clearTouch() {
    for (const btn of held.keys()) btn.classList.remove("active");
    held.clear();
    movement = 0;
    knob.style.transform = "";
  }
  window.addEventListener("resize", clearTouch);
  function touchKeys() {
    let bits = movement;
    for (const btn of held.keys()) bits |= (+btn.dataset.key || 0) & ~32;
    return bits;
  }
  function steer(ev) {
    if (held.get(stick) !== ev.pointerId) return;
    const rect = stick.getBoundingClientRect();
    const x = ev.clientX - rect.left - rect.width / 2,
      y = ev.clientY - rect.top - rect.height / 2;
    const distance = Math.hypot(x, y),
      scale = Math.min(1, (rect.width * 0.27) / (distance || 1));
    knob.style.transform = "translate(" + x * scale + "px," + y * scale + "px)";
    // Match the eight camera-relative directions supported by WASD.
    movement =
      distance < rect.width * 0.11
        ? 0
        : (Math.abs(x) > distance * 0.383 ? (x < 0 ? 64 : 128) : 0) |
          (Math.abs(y) > distance * 0.383 ? (y < 0 ? 16384 : 256) : 0);
  }
  stick.onpointermove = steer;
  for (const btn of document.querySelectorAll("aside button")) {
    btn.oncontextmenu = (ev) => ev.preventDefault();
    btn.onpointerdown = (ev) => {
      if (paused || held.has(btn)) return;
      btn.setPointerCapture(ev.pointerId);
      held.set(btn, ev.pointerId);
      btn.classList.add("active");
      if (btn === stick) steer(ev);
      if (btn === $("jump")) edge |= 32;
    };
    btn.onpointerup =
      btn.onpointercancel =
      btn.onlostpointercapture =
        (ev) => {
          if (held.get(btn) !== ev.pointerId) return;
          held.delete(btn);
          btn.classList.remove("active");
          if (btn === stick) {
            movement = 0;
            knob.style.transform = "";
          }
        };
  }
  let last = 0,
    dt = 0,
    wasPaused = false;
  function frame(now) {
    dt += Math.min(100, now - last);
    last = now;
    if (paused && wasPaused) {
      dt = 0;
      requestAnimationFrame(frame);
      return;
    }
    if (dt >= 1000 / 60) {
      while (dt >= 1000 / 60) {
        dt -= 1000 / 60;
        if (
          !e.web3d_step(
            h,
            keys | touchKeys() | edge | (paused ? 2048 : 0),
            p,
            cap,
          )
        )
          throw Error("Simulation failed");
        edge = 0;
        play(view());
      }
      canvas.dataset.tick = view()[1600];
      canvas.dataset.score = view()[1601];
      canvas.dataset.won = view()[1603];
      const n = e.web3d_frame(h, paused, p, cap);
      if (!n) throw Error("Frame buffer overflow");
      render(view().subarray(0, 44), view().subarray(44, 44 + n));
      wasPaused = paused;
    }
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
}
boot().catch((err) => {
  document.querySelector("footer").textContent = err.message;
  console.error(err);
});
