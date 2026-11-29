// Theme engine. One object in localStorage drives every visual knob; it is
// applied as CSS custom properties on <html>, plus the sound module. Changing anything is live: no reload, no flash.

import { store } from "./store.js";
import { bridgePost } from "./bridge.js";
import { emit } from "./bus.js";
import { setSound } from "./sound.js";
import { setBackdropLevel } from "./databg.js";

const KEY = "theme";
const html = document.documentElement;

// hue/chroma feed oklch() everywhere; light is the accent's lightness.
// White and Mono drop chroma to zero, which turns the interface neutral;
// White is the default.
export const PRESETS = [
  { id: "white",  name: "White",  hue: 285, chroma: 0,    light: 0.96 },
  { id: "byte",   name: "Byte",   hue: 285, chroma: 0.17, light: 0.70 },
  { id: "abyss",  name: "Abyss",  hue: 255, chroma: 0.15, light: 0.70 },
  { id: "lagoon", name: "Lagoon", hue: 200, chroma: 0.13, light: 0.70 },
  { id: "mint",   name: "Mint",   hue: 162, chroma: 0.14, light: 0.70 },
  { id: "ember",  name: "Ember",  hue: 45,  chroma: 0.16, light: 0.70 },
  { id: "rose",   name: "Rose",   hue: 355, chroma: 0.16, light: 0.70 },
  { id: "mono",   name: "Mono",   hue: 285, chroma: 0,    light: 0.70 },
];
const COLOUR_LIGHT = 0.70;
const BRIGHT = 0.9; // above this the accent is near-white: hover darkens

export const DEFAULTS = {
  preset: "white",
  hue: 285,
  chroma: 0,
  light: 0.96,
  glass: 0.7,       // 0 = solid panels, 1 = most see-through
  backdrop: "normal", // memory backdrop strength: off | subtle | normal | strong
  corners: "squircle", // squircle | round | sharp
  sound: true,
  volume: 0.5,
  // per-category sound switches, applied on top of the master switch
  sounds: { clicks: true, navigation: true, switches: true, notifications: true, menus: true },
  scale: 1,           // interface size
  refresh: "normal",  // dashboard polling: live | normal | saver
  welcome: true,      // opening greeting on launch
  welcomeKeys: "typewriter", // typing sound: typewriter | soft | glass | off
};

let theme = { ...DEFAULTS };

const clamp01 = (n) => Math.max(0, Math.min(1, Number(n)));

// Interface size goes through Byte's WebView zoom, which reflows the layout
// at the new size; only sent when it changes.
let appliedScale = null;
function applyScale(scale) {
  if (scale === appliedScale) return;
  appliedScale = scale;
  bridgePost("/window/zoom", { factor: String(scale) });
}

function apply() {
  const s = html.style;
  s.setProperty("--hue", String(theme.hue));
  s.setProperty("--chroma", String(theme.chroma));
  s.setProperty("--ac-l", String(theme.light));
  s.setProperty("--ac-bright", theme.light > BRIGHT ? "1" : "0");
  s.setProperty("--glass", String(theme.glass));
  html.dataset.corners = theme.corners;
  setBackdropLevel(theme.backdrop);
  setSound({ on: theme.sound, vol: theme.volume, categories: theme.sounds });
  applyScale(theme.scale);
}

export function getTheme() {
  return { ...theme };
}

export function setTheme(patch) {
  const next = { ...theme, ...patch };
  if (patch.preset) {
    const p = PRESETS.find((x) => x.id === patch.preset);
    if (p) Object.assign(next, { hue: p.hue, chroma: p.chroma, light: p.light });
  } else if ("hue" in patch || "chroma" in patch) {
    next.preset = "custom";
    // Moving the hue from a neutral accent should show colour, not nothing.
    if ("hue" in patch && !("chroma" in patch) && Number(next.chroma) === 0) Object.assign(next, { chroma: 0.15, light: COLOUR_LIGHT });
  }
  next.hue = ((Number(next.hue) % 360) + 360) % 360;
  next.chroma = Math.max(0, Math.min(0.3, Number(next.chroma)));
  next.light = Number.isFinite(Number(next.light)) ? Math.max(0.5, Math.min(0.98, Number(next.light))) : COLOUR_LIGHT;
  next.glass = clamp01(next.glass);
  next.volume = clamp01(next.volume);
  if (!["squircle", "round", "sharp"].includes(next.corners)) next.corners = DEFAULTS.corners;
  if (!["off", "subtle", "normal", "strong"].includes(next.backdrop)) next.backdrop = DEFAULTS.backdrop;
  next.sounds = { ...DEFAULTS.sounds, ...(next.sounds || {}) };
  next.scale = [0.9, 1, 1.1, 1.25].includes(Number(next.scale)) ? Number(next.scale) : 1;
  if (!["live", "normal", "saver"].includes(next.refresh)) next.refresh = "normal";
  next.welcome = next.welcome !== false;
  if (!["typewriter", "soft", "glass", "off"].includes(next.welcomeKeys)) next.welcomeKeys = "typewriter";
  theme = next;
  store.set(KEY, theme);
  apply();
  emit("theme", getTheme());
}

export function resetTheme() {
  theme = { ...DEFAULTS };
  store.set(KEY, theme);
  apply();
  emit("theme", getTheme());
}

export function initTheme() {
  const saved = store.get(KEY, null);
  if (saved && typeof saved === "object") {
    theme = { ...DEFAULTS, ...saved, sounds: { ...DEFAULTS.sounds, ...(saved.sounds || {}) } };
    // Themes saved before accent lightness existed were all colour accents.
    if (!Number.isFinite(Number(saved.light))) theme.light = PRESETS.find((p) => p.id === saved.preset)?.light ?? COLOUR_LIGHT;
  }
  apply();
}
