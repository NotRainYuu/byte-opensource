// Byte External launcher UI. Talks to the native host over WebView2's
// postMessage channel: requests are {id, cmd, ...args}, replies come back as
// {type:"reply", id, ...}, and the host pushes {type:"state"} whenever the
// launcher state changes plus {type:"window"} / {type:"progress"} events.
"use strict";

const $  = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => Array.from(r.querySelectorAll(s));
const html = document.documentElement;

// ---------------------------------------------------------------- bridge
const wv = window.chrome && window.chrome.webview;
let seq = 0;
const pending = new Map();
const listeners = { state: [], window: [], progress: [] };

function call(cmd, args = {}) {
  return new Promise((resolve) => {
    if (!wv) { resolve({ ok: false, code: "no_host" }); return; }
    const id = ++seq;
    pending.set(id, resolve);
    wv.postMessage({ id, cmd, ...args });
  });
}
function on(type, fn) { listeners[type].push(fn); }

if (wv) {
  wv.addEventListener("message", (e) => {
    const m = e.data || {};
    if (m.type === "reply") {
      const fn = pending.get(m.id);
      if (fn) { pending.delete(m.id); fn(m); }
      return;
    }
    (listeners[m.type] || []).forEach((fn) => fn(m));
  });
}

// ---------------------------------------------------------------- text
const AUTH_ERRORS = {
  invalid_key: "That key doesn't exist. Double-check it or get one in the Discord.",
  wrong_hwid: "This key is bound to another PC. Ask for an HWID reset in the Discord.",
  expired: "That key has expired. Renew it or get a new one.",
  disabled: "That key was disabled by staff. Open a ticket in the Discord.",
  key_disabled: "That key was disabled by staff. Open a ticket in the Discord.",
  key_refused: "That key is already linked to another account.",
  discord_taken: "That key's Discord already has an account. Sign in instead.",
  invalid_credentials: "Username or password is wrong.",
  account_disabled: "This account is disabled. Open a ticket in the Discord.",
  signed_out: "Your session ended. Sign in again.",
  username_taken: "That username is taken. Pick another one.",
  invalid_username: "Usernames are 3 to 20 characters: letters, numbers and underscores.",
  weak_password: "Use at least 8 characters for your password.",
  rate_limited: "Too many attempts. Wait a minute and try again.",
  network_error: "Can't reach the Byte server. Check your internet and try again.",
  server_error: "The Byte server had a problem. Try again in a moment.",
};
const authError = (r) => r.message || AUTH_ERRORS[r.code] || `Something went wrong (${r.code || "unknown"}). Try again.`;

const LAUNCH_ERRORS = {
  payload_missing: "ByteExternal.exe is missing. Run the installer again.",
  already_running: "Byte External is already running.",
  spawn_failed: "Windows blocked the launch. Check your antivirus, then try again.",
  session_expired: "Your session ended. Sign in again.",
};

const UPDATE_ERRORS = {
  download_failed: "The download failed. Check your internet and try again.",
  sha256_mismatch: "The download was corrupted. Try again in a moment.",
  replace_failed: "Couldn't replace the files. Close Byte External and try again.",
  bad_url: "The update manifest is broken. Try again later.",
  network_error: "Can't reach the update server.",
};

// ---------------------------------------------------------------- helpers
function setStatus(el, text, kind = "") {
  el.textContent = text || "";
  el.className = "signin-status" + (kind ? " " + kind : "");
}
function shake(el) {
  el.classList.remove("is-shake");
  void el.offsetWidth;
  el.classList.add("is-shake");
}
function busy(btn, on) {
  btn.disabled = on;
  btn.classList.toggle("loading", on);
}
function toast(text, kind = "info", ms = 3800) {
  const icon = { ok: "i-ok", warn: "i-warn", err: "i-err", info: "i-info" }[kind] || "i-info";
  const t = document.createElement("div");
  t.className = "toast " + kind;
  t.innerHTML = `<svg class="ic"><use href="#${icon}"/></svg><span class="t-msg"></span>`;
  t.querySelector(".t-msg").textContent = text;
  $("#toasts").appendChild(t);
  setTimeout(() => { t.classList.add("leaving"); setTimeout(() => t.remove(), 200); }, ms);
}
const cleanKey = (v) => v.toUpperCase().replace(/[^A-Z0-9-]/g, "");
const USERNAME_RE = /^[A-Za-z0-9_]{3,20}$/;

function fmtExpiry(iso) {
  if (!iso) return "Lifetime";
  const d = new Date(iso);
  if (isNaN(d)) return iso;
  const ms = d - Date.now();
  if (ms <= 0) return "Expired";
  const h = Math.floor(ms / 3600e3);
  if (h < 48) return `${h}h left`;
  return `${Math.floor(h / 24)}d left`;
}

// "Lifetime" on its own; timed keys read "Monthly · 12d left". The account
// API already reports lifetime keys with tier "lifetime".
function licenseLine(s) {
  const exp = fmtExpiry(s.expiresAt);
  if (exp === "Lifetime" || s.tier === "lifetime") return "Lifetime";
  const tier = (s.tier || "user").replace(/^./, (c) => c.toUpperCase());
  return `${tier} · ${exp}`;
}
const shortBuild = (v) => (v || "").replace(/^version-/, "");

// ---------------------------------------------------------------- window
$("#win-min").addEventListener("click", () => call("win", { action: "min" }));
$("#win-max").addEventListener("click", () => call("win", { action: "max" }));
$("#win-close").addEventListener("click", () => call("win", { action: "close" }));

// Runtimes with non-client region support drag and double-click-maximize the
// titlebar natively (CSS app-region). Only older runtimes need this fallback;
// running it alongside the native handling cancels the drag and undoes the
// double-click, so it stays off unless the host says native is unavailable.
$("#titlebar").addEventListener("mousedown", (e) => {
  if (S.nativeDrag !== false || e.button !== 0 || e.target.closest("button")) return;
  call("win", { action: e.detail === 2 ? "max" : "drag" });
});

on("window", (m) => {
  html.classList.toggle("is-max", !!m.maximized);
  html.classList.toggle("win-inactive", !m.active);
});

// ---------------------------------------------------------------- gate
function showPanel(name) {
  $$(".gate-panel").forEach((p) => { p.hidden = p.dataset.panel !== name; });
  const first = $(`.gate-panel[data-panel="${name}"] input`);
  if (first) setTimeout(() => first.focus(), 30);
}
$$("[data-goto]").forEach((b) => b.addEventListener("click", () => showPanel(b.dataset.goto)));
$$("[data-open]").forEach((b) => b.addEventListener("click", () => call("open", { target: b.dataset.open })));

$$("[data-eye]").forEach((b) => b.addEventListener("click", () => {
  const input = document.getElementById(b.dataset.eye);
  const show = input.type === "password";
  input.type = show ? "text" : "password";
  b.querySelector("use").setAttribute("href", show ? "#i-eye-off" : "#i-eye");
  b.setAttribute("aria-label", show ? "Hide password" : "Show password");
}));

$$(".key-input").forEach((i) => i.addEventListener("input", () => {
  const pos = i.selectionStart;
  const before = i.value.length;
  i.value = cleanKey(i.value);
  const p = Math.max(0, pos - (before - i.value.length));
  i.setSelectionRange(p, p);
}));

function invalid(input, statusEl, msg) {
  const wrap = input.closest(".signin-input-wrap");
  wrap.classList.add("invalid");
  shake(wrap);
  input.focus();
  setStatus(statusEl, msg, "err");
  input.addEventListener("input", () => wrap.classList.remove("invalid"), { once: true });
}

function resetGate() {
  $$("#gate input").forEach((i) => { i.value = ""; if (i.dataset.wasPassword) i.type = "password"; });
  $$("#gate .signin-status").forEach((s) => setStatus(s, ""));
  showPanel("signin");
}

$("#form-signin").addEventListener("submit", async (e) => {
  e.preventDefault();
  const st = $("#st-signin"), btn = e.target.querySelector("button[type=submit]");
  const user = $("#si-user"), pass = $("#si-pass");
  if (!USERNAME_RE.test(user.value.trim())) return invalid(user, st, AUTH_ERRORS.invalid_username);
  if (pass.value.length < 8) return invalid(pass, st, "Passwords are at least 8 characters.");
  busy(btn, true); setStatus(st, "Signing in", "working");
  const r = await call("login", { username: user.value.trim(), password: pass.value });
  busy(btn, false);
  if (r.ok) { setStatus(st, ""); pass.value = ""; return; }
  setStatus(st, authError(r), "err");
});

$("#form-key").addEventListener("submit", async (e) => {
  e.preventDefault();
  const st = $("#st-key"), btn = e.target.querySelector("button[type=submit]");
  const key = $("#k-key");
  if (cleanKey(key.value).length < 3) return invalid(key, st, "Paste your license key.");
  busy(btn, true); setStatus(st, "Checking key", "working");
  const r = await call("redeem", { license: cleanKey(key.value) });
  busy(btn, false);
  if (r.ok) { setStatus(st, ""); key.value = ""; return; }
  setStatus(st, authError(r), "err");
});

$("#form-register").addEventListener("submit", async (e) => {
  e.preventDefault();
  const st = $("#st-register"), btn = e.target.querySelector("button[type=submit]");
  const user = $("#r-user"), pass = $("#r-pass"), confirm = $("#r-confirm"), key = $("#r-key");
  if (!USERNAME_RE.test(user.value.trim())) return invalid(user, st, AUTH_ERRORS.invalid_username);
  if (pass.value.length < 8) return invalid(pass, st, AUTH_ERRORS.weak_password);
  if (pass.value !== confirm.value) return invalid(confirm, st, "Passwords don't match.");
  if (cleanKey(key.value).length < 3) return invalid(key, st, "Add the license key for this account.");
  busy(btn, true); setStatus(st, "Creating account", "working");
  const r = await call("register", { username: user.value.trim(), password: pass.value, license: cleanKey(key.value) });
  busy(btn, false);
  if (r.ok) { setStatus(st, ""); pass.value = confirm.value = ""; return; }
  setStatus(st, authError(r), "err");
});

$$("#gate input[type=password]").forEach((i) => { i.dataset.wasPassword = "1"; });

// ---------------------------------------------------------------- app nav
function showPage(name) {
  $$(".nav-item[data-page]").forEach((b) => b.classList.toggle("active", b.dataset.page === name));
  $$(".page").forEach((p) => p.classList.toggle("active", p.dataset.page === name));
}
$$(".nav-item[data-page]").forEach((b) => b.addEventListener("click", () => showPage(b.dataset.page)));
document.addEventListener("keydown", (e) => {
  if (html.classList.contains("is-gate") || !e.ctrlKey) return;
  if (e.key === "1") { e.preventDefault(); showPage("home"); }
  if (e.key === "2") { e.preventDefault(); showPage("settings"); }
});

async function signOut() {
  await call("logout");
  resetGate();
  showPage("home");
  toast("Signed out.", "info");
}
$("#btn-signout").addEventListener("click", signOut);
$("#btn-signout-2").addEventListener("click", signOut);

$("#btn-copy-hwid").addEventListener("click", async () => {
  if (!S.hwid) return;
  await call("copy", { text: S.hwid });
  const b = $("#btn-copy-hwid");
  b.classList.add("copied");
  setTimeout(() => b.classList.remove("copied"), 1200);
});

$$(".switch[data-setting]").forEach((sw) => sw.addEventListener("click", () => {
  const next = !sw.classList.contains("on");
  sw.classList.toggle("on", next);
  call("setSetting", { name: sw.dataset.setting, value: next });
}));

// ---------------------------------------------------------------- launch
const hint = $("#launch-hint");
function setHint(text, kind = "") { hint.textContent = text || ""; hint.className = "hero-hint" + (kind ? " " + kind : ""); }

$("#btn-launch").addEventListener("click", async () => {
  const btn = $("#btn-launch");
  busy(btn, true);
  setHint("Starting Byte External");
  const r = await call("launch");
  busy(btn, false);
  if (r.ok) {
    setHint("Running. The overlay appears once you're in a game.", "ok");
    if (S.closeOnLaunch) setTimeout(() => call("win", { action: "close" }), 600);
  } else {
    setHint(LAUNCH_ERRORS[r.code] || "Launch failed. Try again.", r.code === "already_running" ? "" : "err");
  }
  render();
});
$("#btn-stop").addEventListener("click", async () => {
  await call("stop");
  setHint("Stopped.");
});

// ---------------------------------------------------------------- controls
// Names match Byte External's own menu (Panel::vkNameShort) so the launcher
// and the in-game Settings tab show the same label for a binding.
const VK_NAMES = {
  0: "None", 4: "M3", 5: "M4", 6: "M5", 8: "Back", 9: "Tab", 13: "Enter",
  16: "Shift", 17: "Ctrl", 18: "Alt", 20: "Caps", 27: "Esc", 32: "Space",
  33: "PgUp", 34: "PgDn", 35: "End", 36: "Home", 37: "Left", 38: "Up", 39: "Right", 40: "Down",
  45: "Ins", 46: "Del", 160: "LShift", 161: "RShift", 162: "LCtrl", 163: "RCtrl", 164: "LAlt", 165: "RAlt",
  186: ";", 187: "=", 188: ",", 189: "-", 190: ".", 191: "/", 192: "`", 219: "[", 220: "\\", 221: "]", 222: "'",
};
function vkName(vk) {
  if (vk in VK_NAMES) return VK_NAMES[vk];
  if ((vk >= 48 && vk <= 57) || (vk >= 65 && vk <= 90)) return String.fromCharCode(vk);
  if (vk >= 96 && vk <= 105) return "Num" + (vk - 96);
  if (vk >= 112 && vk <= 135) return "F" + (vk - 111);
  return "0x" + vk.toString(16).toUpperCase().padStart(2, "0");
}
// Mouse buttons a binding may use; left/right stay for clicking.
const MOUSE_VK = { 1: 4, 3: 5, 4: 6 };

const KEY_ERRORS = {
  payload_running: "Stop Byte External first. It saves its settings when it closes and would undo the change.",
  same_key: "The menu and exit keys have to be different.",
  bad_key: "That key can't be used for this.",
  write_failed: "Couldn't save the key. Check that %APPDATA%\\Byte is writable.",
};

const controlsHint = $("#controls-hint");
function setControlsHint(text, kind = "") { controlsHint.textContent = text || ""; controlsHint.className = "controls-hint" + (kind ? " " + kind : ""); }

let capture = null;  // { which, chip, button, onKey, onMouse }

function endCapture() {
  if (!capture) return;
  document.removeEventListener("keydown", capture.onKey, true);
  document.removeEventListener("mousedown", capture.onMouse, true);
  capture.chip.classList.remove("capturing");
  capture.button.textContent = "Change";
  capture = null;
  render();
}

async function applyKey(which, vk) {
  endCapture();
  const r = await call("setKey", { which, vk });
  if (r.ok) setControlsHint(`${which === "menu" ? "Menu" : "Exit"} key set to ${vkName(vk)}. It applies the next time you launch.`, "ok");
  else setControlsHint(KEY_ERRORS[r.code] || "Couldn't change the key.", "err");
}

$$(".key-change").forEach((b) => b.addEventListener("click", (e) => {
  e.stopPropagation();
  if (capture) { const same = capture.which === b.dataset.key; endCapture(); if (same) return; }
  if (S.payloadRunning) { setControlsHint(KEY_ERRORS.payload_running, "err"); return; }
  const which = b.dataset.key;
  const chip = $(`#kbd-${which}`);
  chip.textContent = "Press a key";
  chip.classList.add("capturing");
  b.textContent = "Cancel";
  setControlsHint("Press the key you want. Esc cancels.");

  const onKey = (ev) => {
    ev.preventDefault(); ev.stopPropagation();
    if (ev.repeat) return;
    if (ev.key === "Escape") { endCapture(); setControlsHint(""); return; }
    // keyCode is the Windows virtual-key code in WebView2, which is exactly
    // what Byte External stores. Left/right modifiers collapse to the
    // generic key, matching Byte External's own Shift default.
    applyKey(which, ev.keyCode);
  };
  const onMouse = (ev) => {
    if (ev.target.closest(".key-change")) return;  // the Cancel button itself
    const vk = MOUSE_VK[ev.button];
    if (!vk) return;
    ev.preventDefault(); ev.stopPropagation();
    applyKey(which, vk);
  };
  capture = { which, chip, button: b, onKey, onMouse };
  document.addEventListener("keydown", onKey, true);
  document.addEventListener("mousedown", onMouse, true);
}));

function renderControls(s) {
  if (capture) return;  // leave the "Press a key" prompt alone
  $("#kbd-menu").textContent = vkName(s.menuKey ?? 16);
  $("#kbd-exit").textContent = s.exitKey ? vkName(s.exitKey) : "None";
  $$(".key-change").forEach((b) => {
    b.disabled = !!s.payloadRunning;
    b.title = s.payloadRunning ? "Stop Byte External to change keys" : "";
  });
}

// ---------------------------------------------------------------- updates
const upd = {
  overlay: $("#update-overlay"), title: $("#upd-title"), phase: $("#upd-phase"),
  bar: $("#upd-bar"), detail: $("#upd-detail"), pct: $("#upd-pct"),
};
let updating = false;

function updateDialog({ title, phase, percent = 0, detail = "", err = false }) {
  upd.overlay.hidden = false;
  upd.overlay.querySelector(".dialog").classList.toggle("err", err);
  if (title !== undefined) upd.title.textContent = title;
  if (phase !== undefined) upd.phase.textContent = phase;
  upd.bar.style.width = Math.max(0, Math.min(100, percent)) + "%";
  upd.pct.textContent = Math.round(percent) + "%";
  upd.detail.textContent = detail;
}
on("progress", (m) => {
  if (!updating) return;
  updateDialog({ phase: m.phase, percent: m.percent, detail: m.detail });
});

async function runUpdate(components) {
  updating = true;
  const what = components.includes("launcher") ? "launcher" : "Byte External";
  updateDialog({ title: `Updating ${what}`, phase: "Starting download", percent: 0 });
  const r = await call("applyUpdate", { components: components.join(",") });
  if (r.ok && r.restart) {
    updateDialog({ title: "Update installed", phase: "Restarting the launcher", percent: 100 });
    setTimeout(() => call("restart"), 900);
    return;
  }
  if (r.ok) {
    updateDialog({ title: "Update installed", phase: "Byte External is up to date.", percent: 100 });
    setTimeout(() => { upd.overlay.hidden = true; updating = false; }, 900);
    toast("Byte External updated.", "ok");
    return;
  }
  updateDialog({ title: "Update failed", phase: UPDATE_ERRORS[r.code] || `Update failed (${r.code}).`, percent: 100, err: true });
  setTimeout(() => { upd.overlay.hidden = true; updating = false; }, 3200);
}

async function checkUpdates(silent) {
  const btn = $("#btn-check");
  if (!silent) busy(btn, true);
  const r = await call("checkUpdate");
  if (!silent) busy(btn, false);
  if (r.error) { if (!silent) toast(UPDATE_ERRORS[r.error] || "Can't reach the update server.", "err"); return; }
  if (r.needsUpdate) { runUpdate(r.components || []); return; }
  if (!silent) toast("You're on the latest build.", "ok");
}
$("#btn-check").addEventListener("click", () => checkUpdates(false));

// ---------------------------------------------------------------- render
let S = {};
let autoChecked = false;

function serviceState(s) {
  if (!s.manifestChecked) return ["unknown", "Checking"];
  if (!s.online) return ["offline", "Offline"];
  if (s.externalStatus === "up") return ["up", "Online"];
  if (s.externalStatus === "down") return ["down", "Patched"];
  return ["unknown", "Unknown"];
}
function setSvc(el, s, long) {
  const [state, label] = serviceState(s);
  el.dataset.state = state;
  const txt = {
    up: long ? "Service online" : label,
    down: long ? "Temporarily patched" : label,
    offline: long ? "Server unreachable" : label,
    unknown: long ? "Checking service" : label,
  }[state];
  el.querySelector(".txt").textContent = txt;
}

let lastGate = null;

function render() {
  const s = S;
  const signedIn = !!s.authed;
  html.classList.toggle("is-gate", !signedIn);
  if (lastGate !== !signedIn) {
    lastGate = !signedIn;
    call("chrome", { gate: lastGate });  // host matches its top resize strip to this
  }

  // Returning users: hold the form back while the saved session is checked.
  const restoring = !signedIn && s.restoring;
  $$(".gate-panel").forEach((p) => p.classList.toggle("restoring", restoring));
  if (restoring) setStatus($("#st-signin"), "Signing you back in", "working");
  else if ($("#st-signin").classList.contains("working") && !$("#form-signin .loading")) setStatus($("#st-signin"), "");

  $("#tb-version").textContent = s.launcherVersion ? "v" + s.launcherVersion : "v-";
  setSvc($("#tb-svc"), s, false);
  setSvc($("#gate-svc"), s, true);
  setSvc($("#st-svc"), s, false);

  // Home
  const patched = s.externalStatus === "down";
  const launch = $("#btn-launch");
  if (!launch.classList.contains("loading")) {
    launch.disabled = patched || !!s.payloadRunning;
    launch.querySelector("span").textContent = s.payloadRunning ? "Running" : "Launch";
  }
  $("#btn-stop").hidden = !s.payloadRunning;
  if (patched && !s.payloadRunning) setHint("Byte External is temporarily patched. Watch the Discord for the fix.", "err");

  $("#st-ver").textContent = s.externalVersion ? "v" + s.externalVersion : "-";
  $("#st-rbx").textContent = shortBuild(s.robloxTarget) || "-";
  $("#st-rbx").title = s.robloxTarget || "";
  $("#st-lic").textContent = signedIn ? licenseLine(s) : "-";

  renderControls(s);

  const hasLog = s.changelog && s.changelog !== "none";
  $("#changelog").hidden = !hasLog;
  if (hasLog) $("#changelog-body").textContent = s.changelog;

  // Sidebar session panel
  const ss = $("#session-state");
  const [svc] = serviceState(s);
  const sess = s.payloadRunning ? ["running", "Running"]
             : svc === "down" ? ["patched", "Patched"]
             : svc === "offline" ? ["offline", "Offline"]
             : ["ready", "Ready"];
  ss.className = "session-state " + sess[0];
  ss.querySelector(".txt").textContent = sess[1];
  $("#session").classList.toggle("running", !!s.payloadRunning);
  $("#ss-ext").textContent = s.externalVersion ? "v" + s.externalVersion : "-";
  $("#ss-rbx").textContent = s.robloxTarget ? shortBuild(s.robloxTarget).slice(0, 8) : "-";
  $("#ss-lic").textContent = signedIn ? fmtExpiry(s.expiresAt) : "-";

  const who = s.account || s.keyMasked || "Signed in";
  $("#id-name").textContent = who;
  $("#id-avatar").textContent = (s.account || "B").slice(0, 1);

  // Settings
  $$(".switch[data-setting]").forEach((sw) => {
    const v = sw.dataset.setting === "update_check" ? s.updateCheck : s.closeOnLaunch;
    sw.classList.toggle("on", !!v);
    sw.setAttribute("aria-checked", v ? "true" : "false");
  });
  $("#upd-desc").textContent = s.externalVersion ? `Latest v${s.externalVersion}` : "Latest -";
  $("#upd-launcher").textContent = s.launcherVersion ? "v" + s.launcherVersion : "-";
  $("#acc-label").textContent = s.account ? `Signed in as ${s.account}` : "Signed in with a license key";
  $("#acc-desc").textContent = signedIn
    ? `${s.keyMasked || "License key"} · ${licenseLine(s)}`
    : "-";
  $("#acc-hwid").textContent = s.hwid ? s.hwid.slice(0, 32) + "..." : "-";

  if (!autoChecked && s.booted && s.updateCheck && s.online) {
    autoChecked = true;
    checkUpdates(true);
  }
}

on("state", (m) => { S = m; render(); });

// First paint, then ask the host for the current state.
render();
call("ready").then((r) => { if (r && r.state) { S = r.state; render(); } });
