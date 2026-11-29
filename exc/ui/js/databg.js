// Memory backdrop: a faint hex dump behind the panels, the kind of view
// Byte works with. Drawn once into an image (no animation, no per-frame
// cost) and faded toward the centre so it never competes with content.
// A custom background image (customstyle.js, html.user-bg) replaces it.

const ROW_H = 18;
const COL_W = 7.2;           // width of one monospace character at 11px
const BYTES_PER_ROW = 16;
// Base text opacity per Settings > Appearance > Backdrop level.
const LEVEL_ALPHA = { subtle: 0.025, normal: 0.04, strong: 0.065 };

let ALPHA = LEVEL_ALPHA.normal;
let level = "normal";
let layer = null;
let drawnFor = "";

// Called by the theme engine; may run before initDataBackground().
export function setBackdropLevel(next) {
  if (next !== "off" && !(next in LEVEL_ALPHA)) next = "normal";
  if (next === level) return;
  level = next;
  if (next !== "off") ALPHA = LEVEL_ALPHA[next];
  drawnFor = ""; // a new level means a new image
  if (layer) { layer.hidden = next === "off"; draw(); }
}

// Deterministic per launch so a resize redraws the same "memory".
function rng(seed) {
  let s = seed >>> 0;
  return () => ((s = (s * 1664525 + 1013904223) >>> 0) / 4294967296);
}

function hex(n, w) { return n.toString(16).toUpperCase().padStart(w, "0"); }

// Rows look like real memory: zero padding, readable strings, mixed data.
const STRINGS = ["Workspace", "LocalPlayer", "ReplicatedStorage", "RunService", "Humanoid", "CFrame",
  "HttpService", "TweenService", "Players", "Lighting", "StarterGui", "RemoteEvent", "Byte"];

function rowBytes(rand) {
  const kind = rand();
  if (kind < 0.22) {                       // padding: mostly zeros
    return Array.from({ length: BYTES_PER_ROW }, () => (rand() < 0.9 ? 0 : Math.floor(rand() * 256)));
  }
  if (kind < 0.36) {                       // a string, NUL-terminated
    const str = STRINGS[Math.floor(rand() * STRINGS.length)];
    const start = Math.floor(rand() * 4);
    const out = Array.from({ length: BYTES_PER_ROW }, () => 0);
    for (let i = 0; i < str.length && start + i < BYTES_PER_ROW; i++) out[start + i] = str.charCodeAt(i);
    return out;
  }
  return Array.from({ length: BYTES_PER_ROW }, () => Math.floor(rand() * 256));
}

// Shade per byte like a hex editor: zeros recede, a few bytes stand out as
// if they just changed.
function shade(b, rand) {
  if (b === 0) return ALPHA * 0.5;
  return rand() < 0.03 ? ALPHA * 2.6 : ALPHA;
}

function draw() {
  if (level === "off") return;
  const w = Math.ceil(innerWidth), h = Math.ceil(innerHeight);
  const key = `${w}x${h}`;
  if (key === drawnFor) return;
  drawnFor = key;

  const dpr = Math.min(devicePixelRatio || 1, 2);
  const c = document.createElement("canvas");
  c.width = w * dpr; c.height = h * dpr;
  const g = c.getContext("2d");
  g.scale(dpr, dpr);
  g.font = '11px "Cascadia Mono", Consolas, monospace';
  g.textBaseline = "top";

  const rand = rng(0x42797465); // "Byte"
  const rowChars = 10 + BYTES_PER_ROW * 3 + 2 + BYTES_PER_ROW;
  const blockW = rowChars * COL_W + 48;
  const asciiX = (10 + BYTES_PER_ROW * 3 + 2) * COL_W;
  let base = 0x7FF6_8CE2_0000;
  for (let x = 16; x < w; x += blockW) {
    for (let y = 12, row = 0; y < h; y += ROW_H, row++) {
      const addr = base + row * BYTES_PER_ROW;
      const bytes = rowBytes(rand);
      // Address column slightly brighter than the bytes, like a real dump.
      g.fillStyle = `rgba(255,255,255,${ALPHA * 1.4})`;
      g.fillText(hex(addr % 0x1_0000_0000, 8), x, y);
      bytes.forEach((b, i) => {
        g.fillStyle = `rgba(255,255,255,${shade(b, rand)})`;
        g.fillText(hex(b, 2), x + (10 + i * 3) * COL_W, y);
        g.fillText(b > 32 && b < 127 ? String.fromCharCode(b) : ".", x + asciiX + i * COL_W, y);
      });
    }
    base += 0x1000;
  }
  // Fade toward the centre, baked into the image once (a CSS mask here would
  // be re-applied on every repaint of the panels above it).
  g.setTransform(1, 0, 0, 1, 0, 0);
  g.globalCompositeOperation = "destination-in";
  const cx = c.width / 2, cy = c.height * 0.45;
  const fade = g.createRadialGradient(cx, cy, 0, cx, cy, Math.hypot(c.width, c.height) * 0.5);
  fade.addColorStop(0, "rgba(0,0,0,0)");
  fade.addColorStop(0.35, "rgba(0,0,0,0.25)");
  fade.addColorStop(1, "rgba(0,0,0,1)");
  g.fillStyle = fade;
  g.fillRect(0, 0, c.width, c.height);
  layer.style.backgroundImage = `url(${c.toDataURL("image/png")})`;
}

let resizeTimer = 0;
function onResize() {
  clearTimeout(resizeTimer);
  resizeTimer = setTimeout(draw, 250);
}

// Hidden under a custom background image (html.user-bg, see CSS).
export function initDataBackground() {
  layer = document.createElement("div");
  layer.id = "data-bg";
  layer.setAttribute("aria-hidden", "true");
  layer.hidden = level === "off";
  document.body.prepend(layer);
  addEventListener("resize", onResize);
  drawnFor = "";
  draw();
}
