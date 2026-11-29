// Settings > Appearance: binds the card's controls to the theme engine.

import { $ } from "./dom.js";
import { initSeg, setSeg } from "./seg.js";
import { on } from "./bus.js";
import { getTheme, setTheme, resetTheme } from "./theme.js";
import { play, playKey } from "./sound.js";

function setSlider(id, value, max) {
  const r = $(`#${id}`);
  if (!r) return;
  r.value = String(Math.round(value));
  r.style.setProperty("--p", `${(value / max) * 100}%`);
  const out = $(`#${id}-val`);
  if (out) out.textContent = String(Math.round(value));
}

function sync(t = getTheme()) {
  setSlider("range-glass", t.glass * 100, 100);
  setSlider("range-volume", t.volume * 100, 100);
  setSeg($("#seg-corners"), t.corners);
  setSeg($("#seg-backdrop"), t.backdrop);
  const sw = $("#switch-sound");
  if (sw) {
    sw.classList.toggle("on", t.sound);
    sw.setAttribute("aria-checked", String(t.sound));
  }
  $("#range-volume")?.toggleAttribute("disabled", !t.sound);
  for (const [cat, on] of Object.entries(t.sounds || {})) {
    const s = $(`#snd-${cat}`);
    if (!s) continue;
    s.classList.toggle("on", on);
    s.setAttribute("aria-checked", String(on));
    s.disabled = !t.sound;
  }
  setSeg($("#seg-scale"), String(t.scale));
  setSeg($("#seg-refresh"), t.refresh);
  const wl = $("#switch-welcome");
  if (wl) { wl.classList.toggle("on", t.welcome); wl.setAttribute("aria-checked", String(t.welcome)); }
  setSeg($("#seg-welcome-keys"), t.welcomeKeys);
}

function bindRange(id, toTheme) {
  const r = $(`#${id}`);
  if (!r) return;
  r.addEventListener("input", () => setTheme(toTheme(Number(r.value))));
  // A soft tick when the drag is released, not on every step.
  r.addEventListener("change", () => play("tick"));
}

export function initAppearance() {
  const t = getTheme();
  initSeg($("#seg-corners"), t.corners, (v) => setTheme({ corners: v }));
  initSeg($("#seg-backdrop"), t.backdrop, (v) => setTheme({ backdrop: v }));
  bindRange("range-glass", (v) => ({ glass: v / 100 }));
  bindRange("range-volume", (v) => ({ volume: v / 100 }));
  $("#switch-sound")?.addEventListener("click", () => setTheme({ sound: !getTheme().sound }));
  $("#btn-theme-reset")?.addEventListener("click", () => resetTheme());
  for (const cat of ["clicks", "navigation", "switches", "notifications", "menus"]) {
    $(`#snd-${cat}`)?.addEventListener("click", () => {
      const cur = getTheme().sounds;
      setTheme({ sounds: { ...cur, [cat]: !cur[cat] } });
    });
  }
  initSeg($("#seg-scale"), String(t.scale), (v) => setTheme({ scale: Number(v) }));
  initSeg($("#seg-refresh"), t.refresh, (v) => setTheme({ refresh: v }));
  $("#switch-welcome")?.addEventListener("click", () => setTheme({ welcome: !getTheme().welcome }));
  initSeg($("#seg-welcome-keys"), t.welcomeKeys, (v) => {
    setTheme({ welcomeKeys: v });
    // Preview the choice: a short burst of keystrokes.
    if (v !== "off") for (let i = 0; i < 4; i++) setTimeout(() => playKey(v), i * 90);
  });
  on("theme", sync);
  sync(t);
}
