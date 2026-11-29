import { $ } from "./dom.js";
import { liquidPill } from "./spring.js";
import { reducedMotion } from "./motion.js";
import { state } from "./state.js";
import { store, PREF_KEYS } from "./store.js";
import { bridgeGet, bridgePost, bridgePut } from "./bridge.js";
import { initSeg, setSeg } from "./seg.js";
import { applyEditorOptions, SCROLL_STYLES } from "./editor.js";
import { killRoblox, openDiscord } from "./actions.js";
import { openShortcuts } from "./shortcuts.js";
import { confirmDialog } from "./dialog.js";
import { toast } from "./toast.js";
import { emit, on } from "./bus.js";

const html = document.documentElement;
const FONT_MIN = 11;
const FONT_MAX = 20;

export function applyLocalPrefs() {
  const motion = store.get("motion", "system");
  html.dataset.motion = ["system", "reduced", "full"].includes(motion) ? motion : "system";
  state.settings.wordWrap = !!store.get("wordWrap", false);
  // The old on/off minimap switch maps onto the "minimap" style.
  const style = store.get("scrollStyle", store.get("minimap", false) ? "minimap" : "slim");
  state.settings.scrollStyle = SCROLL_STYLES.includes(style) ? style : "slim";
  const fs = Number(store.get("fontSize", 13));
  state.settings.fontSize = Number.isFinite(fs) ? Math.min(FONT_MAX, Math.max(FONT_MIN, Math.round(fs))) : 13;
}

function syncSwitch(sel, on) {
  const el = $(sel);
  if (!el) return;
  el.classList.toggle("on", !!on);
  el.setAttribute("aria-checked", on ? "true" : "false");
}

function syncSlider() {
  const r = $("#range-fontsize");
  r.value = String(state.settings.fontSize);
  r.style.setProperty("--p", `${((state.settings.fontSize - FONT_MIN) / (FONT_MAX - FONT_MIN)) * 100}%`);
  $("#fontsize-val").textContent = String(state.settings.fontSize);
}

// A UI update can land on a Byte.exe older than 1.0.14, which drops unknown
// keys from PUT /settings but still answers 200 — the switch would look on
// while nothing is saved. The key's presence in GET /settings is the only tell.
let raknetSupported = true;

function syncRaknetSupport() {
  const sw = $("#switch-raknet");
  const desc = $("#desc-raknet");
  if (!sw || !desc) return;
  sw.disabled = !raknetSupported;
  if (!raknetSupported) desc.textContent = "Needs Byte 1.0.14 or newer. Restart Byte to finish updating.";
}

function syncAll() {
  syncSwitch("#switch-autoupdate", state.settings.autoUpdate);
  syncSwitch("#switch-forceupdate", state.settings.forceUpdate);
  syncSwitch("#switch-raknet", state.settings.raknet);
  syncRaknetSupport();
  syncSwitch("#switch-wordwrap", state.settings.wordWrap);
  setSeg($("#seg-scroll"), state.settings.scrollStyle);
  setSeg($("#seg-motion"), html.dataset.motion);
  syncSlider();
}

function renderVersion() {
  for (const id of ["#settings-version", "#sb-version", "#sidebar-version"]) {
    const el = $(id);
    if (el) el.textContent = state.version;
  }
}

export async function loadSettings() {
  const s = await bridgeGet("/settings");
  if (!s) { syncAll(); return false; }
  // Auto-attach is no longer optional: it is how Byte works. Turn it back on
  // for anyone who switched it off in an older build.
  state.settings.autoInject = true;
  if (!s.autoInject) putSetting({ autoInject: true }, () => {});
  state.settings.autoUpdate = s.autoUpdate !== false;
  state.settings.forceUpdate = !!s.forceUpdate;
  raknetSupported = "raknet" in s;
  state.settings.raknet = !!s.raknet;
  if (typeof s.tabSize === "number" && s.tabSize > 0) state.settings.tabSize = s.tabSize;
  if (s.version) { state.version = s.version; renderVersion(); }
  syncAll();
  applyEditorOptions();
  emit("settings");
  return true;
}

async function putSetting(patch, revert) {
  const r = await bridgePut("/settings", patch);
  if (r && r.ok === false) {
    revert();
    syncAll();
    toast("Could not save that setting. Is Byte.exe still running?", "err");
  }
}

function bindToggle(sel, fn) {
  $(sel).addEventListener("click", fn);
}

async function resetInterface() {
  const ok = await confirmDialog({
    title: "Reset the interface?",
    message: "Layout, appearance and editor display settings go back to their defaults. Open scripts and favorites are kept.",
    confirmLabel: "Reset",
    iconName: "reset"
  });
  if (!ok) return;
  PREF_KEYS.forEach((k) => store.remove(k));
  applyLocalPrefs();
  emit("motion");
  emit("prefs-reset");
  applyEditorOptions();
  syncAll();
  toast("Interface reset to defaults.", "ok");
}

// Settings sections: one category at a time, picked from the list on the
// left; the last one opened is remembered.
const SECTION_KEY = "settings.section";
let movePill = null;
let current = null;

// Same feel as the top nav, scaled down: the highlight springs to the item
// and the panel slides in from the direction you moved (up or down).
export function openSettingsSection(id, { instant = false } = {}) {
  const nav = $(".settings-nav");
  if (!nav) return;
  const target = $(`.settings-sec[data-sec="${id}"]`) ? id : "general";
  const items = [...nav.querySelectorAll(".sn-item")];
  const from = items.findIndex((b) => b.dataset.sec === current);
  const to = items.findIndex((b) => b.dataset.sec === target);
  let activeItem = null;
  for (const b of items) {
    const on = b.dataset.sec === target;
    b.classList.toggle("active", on);
    b.setAttribute("aria-selected", String(on));
    b.tabIndex = on ? 0 : -1;
    if (on) activeItem = b;
  }
  const ind = nav.querySelector(".sn-indicator");
  if (ind && activeItem) {
    movePill ??= liquidPill(ind, { axis: "y" });
    movePill(activeItem, { instant });
  }
  const animate = !instant && !reducedMotion() && target !== current && from !== -1;
  for (const sec of document.querySelectorAll(".settings-sec")) {
    const on = sec.dataset.sec === target;
    sec.hidden = !on;
    sec.classList.toggle("active", on);
    sec.classList.remove("entering");
    if (on && animate) {
      sec.style.setProperty("--ss-y", `${to > from ? 10 : -10}px`);
      void sec.offsetWidth;
      sec.classList.add("entering");
    }
  }
  current = target;
  store.set(SECTION_KEY, target);
}

function initSections() {
  const nav = $(".settings-nav");
  if (!nav) return;
  nav.addEventListener("click", (e) => {
    const b = e.target.closest(".sn-item");
    if (b) openSettingsSection(b.dataset.sec);
  });
  nav.addEventListener("keydown", (e) => {
    if (e.key !== "ArrowDown" && e.key !== "ArrowUp") return;
    const items = [...nav.querySelectorAll(".sn-item")];
    const i = items.findIndex((b) => b.classList.contains("active"));
    const next = items[(i + (e.key === "ArrowDown" ? 1 : -1) + items.length) % items.length];
    e.preventDefault();
    openSettingsSection(next.dataset.sec);
    next.focus();
  });
  openSettingsSection(store.get(SECTION_KEY, "general"), { instant: true });
  // The pill needs layout: place it again once Settings is first shown.
  on("page", ({ to }) => {
    if (to === "settings") requestAnimationFrame(() => openSettingsSection(current || "general", { instant: true }));
  });
}

export function initSettings() {
  initSections();
  bindToggle("#switch-autoupdate", () => {
    state.settings.autoUpdate = !state.settings.autoUpdate;
    syncSwitch("#switch-autoupdate", state.settings.autoUpdate);
    putSetting({ autoUpdate: state.settings.autoUpdate }, () => { state.settings.autoUpdate = !state.settings.autoUpdate; });
  });
  // When "force update" is on, the boot flow silently kicks off the Roblox
  // installer the moment it detects the user isn't on the supported version
  // (no prompt). Off = ask every boot with a confirmDialog.
  $("#switch-forceupdate")?.addEventListener("click", () => {
    state.settings.forceUpdate = !state.settings.forceUpdate;
    syncSwitch("#switch-forceupdate", state.settings.forceUpdate);
    putSetting({ forceUpdate: state.settings.forceUpdate }, () => { state.settings.forceUpdate = !state.settings.forceUpdate; });
  });
  bindToggle("#switch-raknet", () => {
    if (!raknetSupported) return;
    state.settings.raknet = !state.settings.raknet;
    syncSwitch("#switch-raknet", state.settings.raknet);
    putSetting({ raknet: state.settings.raknet }, () => { state.settings.raknet = !state.settings.raknet; });
  });
  bindToggle("#switch-wordwrap", () => {
    state.settings.wordWrap = !state.settings.wordWrap;
    store.set("wordWrap", state.settings.wordWrap);
    syncSwitch("#switch-wordwrap", state.settings.wordWrap);
    applyEditorOptions();
  });
  initSeg($("#seg-scroll"), state.settings.scrollStyle, (v) => {
    state.settings.scrollStyle = v;
    store.set("scrollStyle", v);
    store.remove("minimap");
    applyEditorOptions();
  });

  initSeg($("#seg-motion"), html.dataset.motion, (v) => {
    html.dataset.motion = v;
    store.set("motion", v);
    emit("motion");
  });

  const range = $("#range-fontsize");
  range.addEventListener("input", () => {
    state.settings.fontSize = parseInt(range.value, 10) || 13;
    syncSlider();
    applyEditorOptions();
  });
  range.addEventListener("change", () => store.set("fontSize", state.settings.fontSize));

  $("#btn-kill-roblox").addEventListener("click", killRoblox);
  $("#btn-show-shortcuts").addEventListener("click", openShortcuts);
  $("#btn-settings-discord").addEventListener("click", openDiscord);
  $("#btn-reset-ui").addEventListener("click", resetInterface);
  $("#btn-fix-files")?.addEventListener("click", runFixFiles);

  syncAll();
  renderVersion();
}

// Fix Files: posts /fix-files, host re-verifies every artifact and re-pulls
// anything missing or hash-mismatched. Shows a toast with the counts and a
// badge on the Maintenance card.
async function runFixFiles() {
  const btn = $("#btn-fix-files");
  const badge = $("#fix-files-badge");
  const badgeText = $("#fix-files-badge-text");
  const lastEl = $("#fix-files-last");
  if (!btn || btn.classList.contains("loading")) return;

  btn.classList.add("loading");
  btn.disabled = true;
  if (badge) badge.hidden = true;
  toast("Verifying Byte files…", "info", 2000);

  const r = await bridgePost("/fix-files", {}, { timeout: 120000 });

  btn.classList.remove("loading");
  btn.disabled = false;
  const now = new Date().toLocaleTimeString();
  if (lastEl) lastEl.textContent = now;

  if (r?.ok) {
    const fixed = r.fixed || 0;
    const kind = fixed === 0 ? "ok" : "ok";
    if (badge) {
      badge.hidden = false;
      badge.className = "badge ok";
    }
    if (badgeText) badgeText.textContent = fixed === 0 ? "All good" : `${fixed} fixed`;
    toast(fixed === 0 ? "All files are in place." : `Fixed ${fixed} file${fixed === 1 ? "" : "s"}.`, kind, 3000);
  } else {
    if (badge) {
      badge.hidden = false;
      badge.className = "badge err";
    }
    if (badgeText) badgeText.textContent = "Failed";
    toast(r?.error || "Could not fix files. Check your connection.", "err", 3500);
  }
}
