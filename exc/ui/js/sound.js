// Synthesized interface sounds. Nothing is loaded from disk: every sound is
// built from a couple of oscillators and a noise burst at play time, so the
// first click is as instant as the hundredth.

let ctx = null;
let master = null;
let noiseBuf = null;
let enabled = true;
let categories = {};
const CATEGORY = { tick: "clicks", tock: "navigation", on: "switches", off: "switches",
                   success: "notifications", error: "notifications", open: "menus", close: "menus",
                   welcome: "notifications", focus: "clicks" };
let volume = 0.5;
let lastAt = 0;

function audio() {
  if (ctx) return ctx;
  const AC = window.AudioContext || window.webkitAudioContext;
  if (!AC) return null;
  ctx = new AC({ latencyHint: "interactive" });
  master = ctx.createGain();
  master.gain.value = volume;
  // Gentle low-pass keeps every sound soft at the top end.
  const tone = ctx.createBiquadFilter();
  tone.type = "lowpass";
  tone.frequency.value = 7000;
  master.connect(tone).connect(ctx.destination);
  noiseBuf = ctx.createBuffer(1, Math.floor(ctx.sampleRate * 0.2), ctx.sampleRate);
  const d = noiseBuf.getChannelData(0);
  for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
  return ctx;
}

function env(gain, t, peak, attack, decay) {
  gain.gain.setValueAtTime(0.0001, t);
  gain.gain.exponentialRampToValueAtTime(peak, t + attack);
  gain.gain.exponentialRampToValueAtTime(0.0001, t + attack + decay);
}

function tone(t, { type = "sine", from, to = from, peak, attack = 0.002, decay, at = 0 }) {
  const o = ctx.createOscillator();
  const g = ctx.createGain();
  o.type = type;
  o.frequency.setValueAtTime(from, t + at);
  if (to !== from) o.frequency.exponentialRampToValueAtTime(to, t + at + attack + decay);
  env(g, t + at, peak, attack, decay);
  o.connect(g).connect(master);
  o.start(t + at);
  o.stop(t + at + attack + decay + 0.02);
}

function noise(t, { freq, q = 1, peak, attack = 0.001, decay, sweepTo }) {
  const s = ctx.createBufferSource();
  s.buffer = noiseBuf;
  const f = ctx.createBiquadFilter();
  f.type = "bandpass";
  f.frequency.setValueAtTime(freq, t);
  if (sweepTo) f.frequency.exponentialRampToValueAtTime(sweepTo, t + attack + decay);
  f.Q.value = q;
  const g = ctx.createGain();
  env(g, t, peak, attack, decay);
  s.connect(f).connect(g).connect(master);
  s.start(t);
  s.stop(t + attack + decay + 0.02);
}

const SOUNDS = {
  // Glassy tick: a fast-falling sine with a faint upper partial and a
  // short airy transient.
  tick(t) {
    tone(t, { from: 1850, to: 1250, peak: 0.07, decay: 0.035 });
    tone(t, { from: 3700, to: 2900, peak: 0.018, decay: 0.022 });
    noise(t, { freq: 5200, q: 0.8, peak: 0.025, decay: 0.012 });
  },
  // Rounder, lower tock for moving between pages.
  tock(t) {
    tone(t, { type: "triangle", from: 640, to: 430, peak: 0.09, attack: 0.003, decay: 0.07 });
    noise(t, { freq: 1800, q: 1.2, peak: 0.02, decay: 0.02 });
  },
  on(t) {
    tone(t, { from: 880, to: 900, peak: 0.05, decay: 0.05 });
    tone(t, { from: 1320, to: 1340, peak: 0.05, decay: 0.07, at: 0.045 });
  },
  off(t) {
    tone(t, { from: 1180, to: 1150, peak: 0.045, decay: 0.05 });
    tone(t, { from: 790, to: 760, peak: 0.045, decay: 0.07, at: 0.045 });
  },
  success(t) {
    tone(t, { from: 1046, peak: 0.05, attack: 0.004, decay: 0.12 });
    tone(t, { from: 1568, peak: 0.045, attack: 0.004, decay: 0.2, at: 0.075 });
  },
  error(t) {
    tone(t, { type: "triangle", from: 260, to: 220, peak: 0.08, attack: 0.004, decay: 0.12 });
    tone(t, { type: "triangle", from: 200, to: 170, peak: 0.07, attack: 0.004, decay: 0.14, at: 0.07 });
  },
  open(t) {
    noise(t, { freq: 700, sweepTo: 2600, q: 0.9, peak: 0.03, attack: 0.03, decay: 0.09 });
    tone(t, { from: 520, to: 780, peak: 0.025, attack: 0.02, decay: 0.08 });
  },
  // Welcome: two soft bell partials with a long tail.
  welcome(t) {
    tone(t, { from: 523, peak: 0.045, attack: 0.02, decay: 0.9 });
    tone(t, { from: 784, peak: 0.035, attack: 0.02, decay: 1.1, at: 0.16 });
    tone(t, { from: 1568, peak: 0.012, attack: 0.02, decay: 0.8, at: 0.16 });
  },
  // Focus: a quieter, rounder cousin of tick for text fields.
  focus(t) {
    tone(t, { from: 1400, to: 1100, peak: 0.035, decay: 0.03 });
  },
  close(t) {
    noise(t, { freq: 2400, sweepTo: 700, q: 0.9, peak: 0.025, attack: 0.01, decay: 0.08 });
  },
};

// Keystrokes for the welcome greeting. Each call varies pitch and level a
// little so a run of characters never sounds like a loop.
const KEYS = {
  typewriter(t, v) {
    noise(t, { freq: 2600 * v, q: 1.4, peak: 0.05, decay: 0.022 });
    tone(t, { type: "triangle", from: 190 * v, to: 120, peak: 0.05, attack: 0.002, decay: 0.045 });
  },
  soft(t, v) {
    tone(t, { from: 820 * v, to: 600 * v, peak: 0.04, attack: 0.003, decay: 0.035 });
    noise(t, { freq: 1500, q: 0.8, peak: 0.012, decay: 0.015 });
  },
  glass(t, v) {
    tone(t, { from: 2400 * v, to: 2100 * v, peak: 0.025, decay: 0.03 });
  },
};

export function playKey(style) {
  const fn = KEYS[style];
  if (!fn || !enabled || volume <= 0 || !audio()) return;
  if (ctx.state === "suspended") ctx.resume();
  try { fn(ctx.currentTime + 0.001, 0.92 + Math.random() * 0.16); } catch { }
}

export function play(name) {
  if (!enabled || volume <= 0) return;
  if (categories[CATEGORY[name]] === false) return;
  const fn = SOUNDS[name];
  if (!fn || !audio()) return;
  if (ctx.state === "suspended") ctx.resume();
  // Rapid repeats (key auto-repeat, double clicks) shouldn't stack.
  const now = performance.now();
  if (name === "tick" && now - lastAt < 35) return;
  lastAt = now;
  try { fn(ctx.currentTime + 0.001); } catch { }
}

export function setSound({ on, vol, categories: cats } = {}) {
  if (typeof on === "boolean") enabled = on;
  if (cats && typeof cats === "object") categories = { ...cats };
  if (Number.isFinite(vol)) {
    volume = Math.max(0, Math.min(1, vol));
    if (master) master.gain.setTargetAtTime(volume, ctx.currentTime, 0.02);
  }
}

// Which sound an element makes when pressed. Switches are handled on click,
// once their new state is known.
function soundFor(el) {
  if (el.closest(".nav-item, .sn-item")) return "tock";
  if (el.closest(".switch")) return null;
  return "tick";
}

const PRESSABLE = "button, [role=button], [role=tab], [role=radio], a[href], .nav-item, .tile, .home-card, summary";

export function initSound() {
  document.addEventListener("pointerdown", (e) => {
    if (e.button !== 0) return;
    const el = e.target.closest(PRESSABLE);
    if (!el || el.disabled || el.getAttribute("aria-disabled") === "true") return;
    const s = soundFor(el);
    if (s) play(s);
  }, true);

  document.addEventListener("click", (e) => {
    const sw = e.target.closest(".switch");
    if (!sw || sw.disabled) return;
    // Let the switch's own handler flip it first.
    queueMicrotask(() => play(sw.classList.contains("on") ? "on" : "off"));
  });

  document.addEventListener("focusin", (e) => {
    const t = e.target;
    if (t.matches?.('input[type="text"], input[type="search"], input[type="password"], input[type="number"], textarea') && !t.closest(".monaco-editor")) play("focus");
  });

  document.addEventListener("keydown", (e) => {
    if ((e.key === "Enter" || e.key === " ") && e.target.matches?.("button, [role=button]") && !e.repeat) play("tick");
  });
}
