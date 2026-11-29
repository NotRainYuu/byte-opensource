// Damped-spring physics for UI motion. One shared rAF loop drives every
// active spring and stops itself when everything has settled, so idle UI
// costs nothing.

import { reducedMotion } from "./motion.js";

const active = new Set();
let raf = 0;
let last = 0;

// Presets tuned by feel: `snappy` settles in ~220ms with almost no
// overshoot, `liquid` carries a little momentum, `soft` drifts.
export const SPRINGS = {
  snappy: { stiffness: 520, damping: 42, mass: 1 },
  liquid: { stiffness: 300, damping: 24, mass: 1 },
  soft:   { stiffness: 160, damping: 22, mass: 1 },
};

const REST_V = 0.02;
const REST_X = 0.05;
const MAX_DT = 1 / 30; // never integrate more than one 30fps frame at once

function tick(now) {
  const dt = Math.min(MAX_DT, (now - last) / 1000 || 0);
  last = now;
  for (const s of active) s._step(dt);
  raf = active.size ? requestAnimationFrame(tick) : 0;
}

function wake(s) {
  active.add(s);
  if (!raf) {
    last = performance.now();
    raf = requestAnimationFrame(tick);
  }
}

export class Spring {
  constructor(value = 0, config = SPRINGS.snappy, onUpdate = null) {
    this.x = value;
    this.v = 0;
    this.target = value;
    this.config = config;
    this.onUpdate = onUpdate;
  }

  set(target, config) {
    if (config) this.config = config;
    this.target = target;
    if (reducedMotion()) return this.jump(target);
    wake(this);
  }

  jump(value) {
    this.x = this.target = value;
    this.v = 0;
    active.delete(this);
    this.onUpdate?.(this.x);
  }

  _step(dt) {
    const { stiffness, damping, mass } = this.config;
    // Semi-implicit Euler in 4 substeps: stable at the stiffness we use.
    const h = dt / 4;
    for (let i = 0; i < 4; i++) {
      const a = (-stiffness * (this.x - this.target) - damping * this.v) / mass;
      this.v += a * h;
      this.x += this.v * h;
    }
    if (Math.abs(this.v) < REST_V && Math.abs(this.x - this.target) < REST_X) {
      this.x = this.target;
      this.v = 0;
      active.delete(this);
    }
    this.onUpdate?.(this.x);
  }
}

// Liquid selection pill: the edge moving toward the target uses a stiffer
// spring than the trailing edge, so the pill stretches in the direction of
// travel and then pulls itself together.
export function liquidPill(el, { axis = "y" } = {}) {
  const lead = { ...SPRINGS.snappy, stiffness: 620, damping: 40 };
  const trail = { ...SPRINGS.liquid, stiffness: 260, damping: 26 };
  let a = 0, b = 0, primed = false;
  const prop = axis === "y" ? ["--gy", "--gh"] : ["--gx", "--gw"];
  const paint = () => {
    const lo = Math.min(a, b), hi = Math.max(a, b);
    el.style.setProperty(prop[0], `${lo}px`);
    el.style.setProperty(prop[1], `${Math.max(0, hi - lo)}px`);
  };
  const start = new Spring(0, lead, (x) => { a = x; paint(); });
  const end = new Spring(0, lead, (x) => { b = x; paint(); });

  return function moveTo(target, { instant = false } = {}) {
    if (!target || target.offsetParent === null) return;
    const from = axis === "y" ? target.offsetTop : target.offsetLeft;
    const size = axis === "y" ? target.offsetHeight : target.offsetWidth;
    if (instant || !primed) {
      primed = true;
      start.jump(from);
      end.jump(from + size);
      return;
    }
    const down = from > start.x;
    start.set(from, down ? trail : lead);
    end.set(from + size, down ? lead : trail);
  };
}
