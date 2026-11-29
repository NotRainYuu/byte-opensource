// Custom look: user-supplied CSS and background image, layered over Byte's
// own styles. Deliberately CSS + images only, never JavaScript: the UI holds
// the bridge key that can run code in Roblox and use the account vault, so a
// shared "theme" must not be able to execute anything.
//
// Ctrl+Alt+Backspace turns the custom style off if it ever breaks the UI.

import { $ } from "./dom.js";
import { store } from "./store.js";
import { toast } from "./toast.js";

const MAX_CSS = 512 * 1024;
const MAX_IMAGE = 3 * 1024 * 1024;  // base64 grows it to ~4 MB of the ~10 MB storage
const K = { css: "custom.css", name: "custom.cssName", on: "custom.on", bg: "custom.bg", bgOn: "custom.bgOn", dim: "custom.bgDim" };

// Strip what could pull in remote code or script URLs; everything else in
// CSS is fair game for restyling.
function sanitize(css) {
  return String(css)
    .replace(/@import[^;]*;?/gi, "/* @import removed */")
    .replace(/javascript:/gi, "")
    .replace(/expression\s*\(/gi, "(");
}

// Monaco and other late styles append to <head> after us; move the user
// style back to the end so it keeps winning.
let headWatch = null;
function keepLast() {
  if (headWatch) return;
  headWatch = new MutationObserver(() => {
    const el = document.getElementById("user-style");
    if (!el) { headWatch.disconnect(); headWatch = null; return; }
    if (document.head.lastElementChild !== el) document.head.append(el);
  });
  headWatch.observe(document.head, { childList: true });
}

function apply() {
  let el = document.getElementById("user-style");
  const on = store.get(K.on, false);
  const css = store.get(K.css, "");
  if (on && css) {
    if (!el) {
      el = document.createElement("style");
      el.id = "user-style";
      document.head.append(el);  // last, so it wins over Byte's styles
    }
    el.textContent = sanitize(css);
    keepLast();
  } else if (el) {
    el.remove();
  }

  const html = document.documentElement;
  const bg = store.get(K.bg, "");
  const bgOn = !!(store.get(K.bgOn, false) && bg);
  html.classList.toggle("user-bg", bgOn);
  html.style.setProperty("--user-bg", bgOn ? `url("${bg}")` : "none");
  html.style.setProperty("--user-bg-dim", String(store.get(K.dim, 40) / 100));
  sync();
}

function sync() {
  const set = (id, on) => {
    const s = $(id);
    if (!s) return;
    s.classList.toggle("on", !!on);
    s.setAttribute("aria-checked", String(!!on));
  };
  const name = store.get(K.name, "");
  const css = store.get(K.css, "");
  const label = $("#cs-file-name");
  if (label) label.textContent = css ? `${name || "custom.css"}, ${(css.length / 1024).toFixed(1)} KB` : "No style loaded";
  set("#switch-cs", store.get(K.on, false) && css);
  $("#switch-cs")?.toggleAttribute("disabled", !css);
  $("#btn-cs-remove")?.toggleAttribute("disabled", !css);

  const bg = store.get(K.bg, "");
  const bgLabel = $("#cs-bg-name");
  if (bgLabel) bgLabel.textContent = bg ? "Image loaded" : "No image";
  set("#switch-cs-bg", store.get(K.bgOn, false) && bg);
  $("#switch-cs-bg")?.toggleAttribute("disabled", !bg);
  $("#btn-cs-bg-remove")?.toggleAttribute("disabled", !bg);
  const dim = $("#range-cs-dim");
  if (dim) {
    dim.disabled = !bg;
    const v = store.get(K.dim, 40);
    dim.value = String(v);
    dim.style.setProperty("--p", `${(v / 80) * 100}%`);
    const out = $("#range-cs-dim-val");
    if (out) out.textContent = `${v}%`;
  }
}

function pickFile(accept) {
  return new Promise((resolve) => {
    const input = document.createElement("input");
    input.type = "file";
    input.accept = accept;
    input.addEventListener("change", () => resolve(input.files?.[0] || null), { once: true });
    input.click();
  });
}

async function loadCss() {
  const f = await pickFile(".css,text/css");
  if (!f) return;
  if (f.size > MAX_CSS) { toast("That style is larger than 512 KB.", "err"); return; }
  const text = await f.text();
  if (!store.set(K.css, text)) { toast("Could not save the style (storage full).", "err"); return; }
  store.set(K.name, f.name.slice(0, 60));
  store.set(K.on, true);
  apply();
  toast(`Loaded ${f.name}. Ctrl+Alt+Backspace turns it off if anything breaks.`, "ok", 4500);
}

async function loadBg() {
  const f = await pickFile("image/png,image/jpeg,image/webp,image/gif");
  if (!f) return;
  if (!/^image\/(png|jpeg|webp|gif)$/.test(f.type)) { toast("Use a PNG, JPG, WebP or GIF image.", "err"); return; }
  if (f.size > MAX_IMAGE) { toast("That image is larger than 3 MB.", "err"); return; }
  const url = await new Promise((resolve, reject) => {
    const r = new FileReader();
    r.onload = () => resolve(r.result);
    r.onerror = reject;
    r.readAsDataURL(f);
  });
  if (!store.set(K.bg, url)) { toast("Could not save the image (storage full). Try a smaller one.", "err"); return; }
  store.set(K.bgOn, true);
  apply();
  toast("Background set.", "ok");
}

const TEMPLATE = `/* Byte custom style
   Loaded after Byte's own CSS, so anything here wins. Load it from
   Settings > Custom look; Ctrl+Alt+Backspace turns it off.

   Nothing below is active yet: loading this file unchanged changes
   nothing. Uncomment a line and edit its value to try it. */

:root {
  /* Colour and glass normally follow Settings > Appearance.
     !important pins them regardless of the sliders. */
  /* --hue: 285 !important; */      /* 0-360 */
  /* --chroma: 0.17 !important; */  /* 0 greyscale to 0.3 vivid */
  /* --glass: 0.7 !important; */    /* 0 solid panels, 1 most see-through */

  /* Surfaces, darkest to lightest, and text, brightest to dimmest */
  /* --bg-0: oklch(0.11 0.017 285); */
  /* --bg-2: oklch(0.17 0.017 285); */
  /* --tx-1: oklch(0.97 0.005 285); */
  /* --tx-3: oklch(0.63 0.014 285); */

  /* Accent used by primary buttons and selections */
  /* --ac: oklch(0.70 0.17 285); */

  /* Corner radii, small to large (Settings > Corners also sets these) */
  /* --r-1: 9px; --r-2: 14px; --r-3: 20px; --r-4: 28px; */

  /* Fonts */
  /* --font-sans: "Segoe UI Variable", system-ui, sans-serif; */
  /* --font-mono: "Cascadia Code", Consolas, monospace; */

  /* Sidebar width */
  /* --sb-w: 196px; */
}

/* Targeting elements directly:

#btn-execute { border-radius: 4px; }
.sidebar { background: oklch(0.08 0 0 / 0.9); }
.home-title { font-family: Georgia, serif; font-weight: 400; }
*/
`;

function downloadTemplate() {
  const a = document.createElement("a");
  a.href = URL.createObjectURL(new Blob([TEMPLATE], { type: "text/css" }));
  a.download = "byte-style-template.css";
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 2000);
}

export function initCustomStyle() {
  $("#btn-cs-load")?.addEventListener("click", loadCss);
  $("#btn-cs-template")?.addEventListener("click", downloadTemplate);
  $("#btn-cs-remove")?.addEventListener("click", () => { store.remove(K.css); store.remove(K.name); store.set(K.on, false); apply(); });
  $("#switch-cs")?.addEventListener("click", () => { store.set(K.on, !store.get(K.on, false)); apply(); });
  $("#btn-cs-bg")?.addEventListener("click", loadBg);
  $("#btn-cs-bg-remove")?.addEventListener("click", () => { store.remove(K.bg); store.set(K.bgOn, false); apply(); });
  $("#switch-cs-bg")?.addEventListener("click", () => { store.set(K.bgOn, !store.get(K.bgOn, false)); apply(); });
  $("#range-cs-dim")?.addEventListener("input", (e) => { store.set(K.dim, Number(e.target.value)); apply(); });

  addEventListener("keydown", (e) => {
    if (e.ctrlKey && e.altKey && e.key === "Backspace") {
      store.set(K.on, false);
      store.set(K.bgOn, false);
      apply();
      toast("Custom look turned off.", "info");
    }
  });
  apply();
}
