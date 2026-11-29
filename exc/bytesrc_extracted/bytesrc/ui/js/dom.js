/* DOM and formatting helpers shared by every module. No app state lives here. */

export const $  = (s, r = document) => r.querySelector(s);
export const $$ = (s, r = document) => Array.from(r.querySelectorAll(s));

export const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
export const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
export const nextFrame = () => new Promise((r) => requestAnimationFrame(() => r()));

export function icon(name, cls = "") {
  return `<svg class="ic ${cls}" aria-hidden="true"><use href="#i-${name}"/></svg>`;
}

const ESC = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" };
export function escapeHtml(s) {
  return String(s ?? "").replace(/[&<>"']/g, (c) => ESC[c]);
}

/* Case-insensitive substring highlight. Returns escaped HTML. */
export function highlight(text, query) {
  const src = String(text ?? "");
  const q = String(query ?? "").trim().toLowerCase();
  if (!q) return escapeHtml(src);
  const low = src.toLowerCase();
  let out = "";
  let i = 0;
  for (;;) {
    const hit = low.indexOf(q, i);
    if (hit === -1) break;
    out += escapeHtml(src.slice(i, hit)) + "<mark>" + escapeHtml(src.slice(hit, hit + q.length)) + "</mark>";
    i = hit + q.length;
  }
  return out + escapeHtml(src.slice(i));
}

/* Highlight explicit character indices (fuzzy matches). */
export function highlightIndices(text, indices) {
  if (!indices || !indices.length) return escapeHtml(text);
  const set = new Set(indices);
  let out = "";
  let open = false;
  for (let i = 0; i < text.length; i++) {
    const hit = set.has(i);
    if (hit && !open) { out += "<mark>"; open = true; }
    if (!hit && open) { out += "</mark>"; open = false; }
    out += escapeHtml(text[i]);
  }
  return open ? out + "</mark>" : out;
}

export function isTyping(el = document.activeElement) {
  if (!el) return false;
  if (el.isContentEditable) return true;
  const tag = el.tagName;
  if (tag === "TEXTAREA") return true;
  if (tag === "INPUT") {
    const t = (el.type || "text").toLowerCase();
    return !["button", "checkbox", "radio", "range", "submit", "reset", "file", "color"].includes(t);
  }
  return !!el.closest?.(".monaco-editor");
}

export function formatBytes(n) {
  if (!Number.isFinite(n) || n < 0) return "0 B";
  if (n < 1024) return `${n} B`;
  if (n < 1024 * 1024) return `${(n / 1024).toFixed(n < 10240 ? 1 : 0)} KB`;
  return `${(n / (1024 * 1024)).toFixed(2)} MB`;
}

export function formatDuration(ms) {
  const s = Math.max(0, Math.floor(ms / 1000));
  const h = Math.floor(s / 3600);
  const m = Math.floor((s % 3600) / 60);
  const sec = String(s % 60).padStart(2, "0");
  return h ? `${h}:${String(m).padStart(2, "0")}:${sec}` : `${m}:${sec}`;
}

export function timeStamp(d = new Date()) {
  return d.toLocaleTimeString("en-GB", { hour12: false });
}

export function fileStamp(d = new Date()) {
  const p = (n) => String(n).padStart(2, "0");
  return `${d.getFullYear()}${p(d.getMonth() + 1)}${p(d.getDate())}-${p(d.getHours())}${p(d.getMinutes())}${p(d.getSeconds())}`;
}

export function debounce(fn, ms) {
  let t = 0;
  const d = (...args) => { clearTimeout(t); t = setTimeout(() => fn(...args), ms); };
  d.flush = (...args) => { clearTimeout(t); fn(...args); };
  d.cancel = () => clearTimeout(t);
  return d;
}

export function rafThrottle(fn) {
  let queued = false;
  let lastArgs = null;
  return (...args) => {
    lastArgs = args;
    if (queued) return;
    queued = true;
    requestAnimationFrame(() => { queued = false; fn(...lastArgs); });
  };
}

/* Clipboard write with a legacy fallback for runtimes that deny the async API. */
export async function copyText(text) {
  try {
    await navigator.clipboard.writeText(text);
    return true;
  } catch {
    try {
      const ta = document.createElement("textarea");
      ta.value = text;
      ta.setAttribute("readonly", "");
      ta.style.cssText = "position:fixed;opacity:0;pointer-events:none;left:-9999px";
      document.body.appendChild(ta);
      ta.select();
      const ok = document.execCommand("copy");
      ta.remove();
      return ok;
    } catch {
      return false;
    }
  }
}

/* Save text to disk. Prefers the native save dialog; falls back to a download.
   Resolves "saved" | "downloaded" | "cancelled" | "failed". */
export async function saveTextFile(suggestedName, text, { description = "Text file", extensions = [".txt"] } = {}) {
  if (typeof window.showSaveFilePicker === "function") {
    try {
      const handle = await window.showSaveFilePicker({
        suggestedName,
        types: [{ description, accept: { "text/plain": extensions } }]
      });
      const w = await handle.createWritable();
      await w.write(text);
      await w.close();
      return "saved";
    } catch (e) {
      if (e && e.name === "AbortError") return "cancelled";
      // SecurityError / NotAllowedError on locked-down runtimes: use the download path
    }
  }
  try {
    const url = URL.createObjectURL(new Blob([text], { type: "text/plain;charset=utf-8" }));
    const a = document.createElement("a");
    a.href = url;
    a.download = suggestedName;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 4000);
    return "downloaded";
  } catch {
    return "failed";
  }
}

/* Restart a CSS animation class (shake, bump, burst). */
export function restartClass(el, cls, ms) {
  if (!el) return;
  el.classList.remove(cls);
  void el.offsetWidth; // force style flush so re-adding the class restarts the keyframes
  el.classList.add(cls);
  const done = () => el.classList.remove(cls);
  if (ms) setTimeout(done, ms);
  else el.addEventListener("animationend", done, { once: true });
}

export function focusables(root) {
  return $$(
    'button:not([disabled]), [href], input:not([disabled]):not([type="hidden"]), select:not([disabled]), textarea:not([disabled]), [tabindex]:not([tabindex="-1"])',
    root
  ).filter((el) => !el.hidden && el.getClientRects().length > 0 && !el.closest("[hidden], [inert]"));
}
