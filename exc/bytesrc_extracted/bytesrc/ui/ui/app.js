"use strict";
/* =============================================================================
   Byte — launcher UI logic
   Talks to the native bridge over loopback HTTP (127.0.0.1:8734). The endpoint
   contract, payloads, and JSON field names match ByteUI.cpp / ByteUIExtras.cpp
   exactly — this file only drives presentation and user interaction.
   ========================================================================== */

const BRIDGE = "http://127.0.0.1:8734";
const ASSET_VER = "20261002";

const $  = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => Array.from(r.querySelectorAll(s));

const state = {
  pids: [],
  robloxPids: [],
  injectorAvailable: false,
  activePid: null,
  outputCursor: 0,
  tabs: [{ id: 1, name: "untitled.lua", model: null, value: "", dirty: false }],
  activeTabId: 1,
  nextTabId: 2,
  editor: null,
  fallback: false,
  authed: false,
  tier: null,
  hwid: null,
  discord: null,
  licenseKey: null,
  keyRevealed: false,
  version: "0.0.0",
  latestVersion: null,
  bridgeOnline: false,
  settings: { autoInject: false, autoUpdate: true, tabSize: 4, wordWrap: false }
};

/* ------------------------------------------------------------------ icons */
const ICONS = {
  info: `<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.5"><circle cx="8" cy="8" r="6.5"/><path d="M8 7.3v4M8 4.8h.01"/></svg>`,
  ok:   `<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.6"><circle cx="8" cy="8" r="6.5"/><path d="M5.2 8.2l1.9 1.9 3.7-4"/></svg>`,
  warn: `<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.5"><path d="M8 2.3l6 10.4H2z" stroke-linejoin="round"/><path d="M8 6.6v3M8 11.2h.01"/></svg>`,
  err:  `<svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.6"><circle cx="8" cy="8" r="6.5"/><path d="M8 5v3.4M8 10.8h.01"/></svg>`,
};

/* ------------------------------------------------------------- toast + log */
function toast(msg, kind = "info", ms = 2600) {
  const el = document.createElement("div");
  el.className = "toast " + kind;
  el.innerHTML = `<span class="t-ic">${ICONS[kind] || ICONS.info}</span><span class="t-msg"></span>`;
  el.querySelector(".t-msg").textContent = msg;
  $("#toasts").appendChild(el);
  setTimeout(() => el.classList.add("leaving"), ms - 300);
  setTimeout(() => el.remove(), ms);
}

const LOG_TARGETS = ["#console", "#console-full"];
function log(text, kind = "info") {
  const time = new Date().toLocaleTimeString("en-GB", { hour12: false });
  for (const id of LOG_TARGETS) {
    const c = $(id);
    if (!c) continue;
    const emptyEl = c.querySelector(".console-empty");
    if (emptyEl) emptyEl.remove();
    const line = document.createElement("div");
    line.className = "line " + kind;
    line.innerHTML = `<span class="ts">${time}</span><span class="lvl">${kind === "ok" ? "✓" : kind === "warn" ? "!" : kind === "err" ? "✕" : "›"}</span><span class="msg"></span>`;
    line.querySelector(".msg").textContent = text;
    c.appendChild(line);
    c.scrollTop = c.scrollHeight;
    while (c.children.length > 500) c.removeChild(c.firstChild);
  }
}

function renderConsoleEmpty() {
  for (const id of LOG_TARGETS) {
    const c = $(id);
    if (!c || c.children.length) continue;
    c.innerHTML = `<div class="console-empty">
      <svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.3"><rect x="2" y="3" width="12" height="10" rx="1.5"/><path d="M4.5 6.5L6.5 8l-2 1.5M8 9.5h3.5"/></svg>
      <span>No output yet. Run a script to see logs here.</span>
    </div>`;
  }
}

/* ------------------------------------------------------------- bridge calls */
async function bridgeGet(path) {
  try {
    const r = await fetch(BRIDGE + path, { cache: "no-store" });
    state.bridgeOnline = r.ok;
    return r.ok ? await r.json() : null;
  } catch { state.bridgeOnline = false; return null; }
}
async function bridgePost(path, body) {
  try {
    const r = await fetch(BRIDGE + path, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: body ? JSON.stringify(body) : undefined
    });
    try { return await r.json(); } catch { return { ok: r.ok }; }
  } catch (e) { return { ok: false, error: String(e) }; }
}
async function bridgePostRaw(path, text) {
  try {
    const r = await fetch(BRIDGE + path, {
      method: "POST",
      headers: { "content-type": "text/plain; charset=utf-8" },
      body: text
    });
    try { return await r.json(); } catch { return { ok: r.ok }; }
  } catch (e) { return { ok: false, error: String(e) }; }
}
async function bridgePut(path, body) {
  try {
    const r = await fetch(BRIDGE + path, {
      method: "PUT",
      headers: { "content-type": "application/json" },
      body: JSON.stringify(body)
    });
    try { return await r.json(); } catch { return { ok: r.ok }; }
  } catch (e) { return { ok: false, error: String(e) }; }
}
async function bridgeWindow(action) {
  try { await fetch(BRIDGE + "/window/" + action, { method: "POST" }); } catch {}
}

/* ----------------------------------------------------------------- navigation */
function goToPage(p) {
  $$(".nav-item").forEach(x => {
    const on = x.dataset.page === p;
    x.classList.toggle("active", on);
    if (on) x.setAttribute("aria-current", "page");
    else x.removeAttribute("aria-current");
  });
  $$(".page").forEach(x => x.classList.toggle("active", x.dataset.page === p));
  try { history.replaceState(null, "", "#" + p); } catch {}
  if (p === "execution" && state.editor && !state.fallback) {
    setTimeout(() => state.editor.layout(), 60);
  }
}
const PAGE_IDS = ["execution", "library", "console", "account", "settings"];

$$(".nav-item").forEach(n => n.addEventListener("click", async () => {
  if (n.classList.contains("external")) {
    const url = n.dataset.url;
    if (url) {
      await bridgePost("/open-url", { url });
      try { window.open(url, "_blank"); } catch {}
    }
    return;
  }
  const p = n.dataset.page;
  if (p) goToPage(p);
}));

/* ----------------------------------------------------------- window controls */
$("#win-min").addEventListener("click",   () => bridgeWindow("min"));
$("#win-max").addEventListener("click",   () => bridgeWindow("max"));
$("#win-close").addEventListener("click", () => bridgeWindow("close"));

/* ----------------------------------------------------------------- boot gate */
function hideBoot() {
  const b = $("#app-boot");
  if (!b || b.classList.contains("hide")) return;
  b.classList.add("hide");
  setTimeout(() => b.remove(), 400);
}
function setBootMsg(m) { const el = $(".boot-msg"); if (el) el.textContent = m; }

/* --------------------------------------------------------------- license flow */
async function checkAuth() {
  const s = await bridgeGet("/auth/state");
  if (!s) { hideBoot(); showLicenseGate("Bridge offline. Make sure Byte.exe is running."); return; }
  state.authed = !!s.authed;
  state.tier   = s.tier   || null;
  state.hwid   = s.hwid   || null;
  state.discord = s.discord || null;
  state.licenseKey = s.license_key || null;

  if (!state.authed) {
    hideBoot();
    showLicenseGate("Waiting for input.");
  } else {
    hideLicenseGate();
    hideBoot();
    renderAccount();
  }
}
function showLicenseGate(msg) {
  $("#license-scrim").classList.add("show");
  if (msg) setLicenseStatus(msg, "");
  setTimeout(() => $("#license-input").focus(), 60);
}
function hideLicenseGate() { $("#license-scrim").classList.remove("show"); }
function setLicenseStatus(text, kind = "") {
  const el = $("#license-status");
  el.className = "status-line " + kind;
  el.textContent = text;
}

$("#license-submit").addEventListener("click", submitLicense);
$("#license-input").addEventListener("keydown", e => { if (e.key === "Enter") submitLicense(); });

async function submitLicense() {
  const key = $("#license-input").value.trim().toUpperCase();
  if (!/^BYTE(-[A-Z0-9]+)+$/.test(key)) {
    setLicenseStatus("That does not look like a Byte key.", "err");
    return;
  }
  const btn = $("#license-submit");
  btn.classList.add("loading"); btn.disabled = true;
  setLicenseStatus("Contacting license server…", "working");
  const r = await bridgePost("/auth/license", { key });
  btn.classList.remove("loading"); btn.disabled = false;
  if (r?.ok) {
    setLicenseStatus("Authenticated. Loading your workspace…", "ok");
    setTimeout(checkAuth, 420);
  } else {
    setLicenseStatus("Rejected: " + (r?.status || r?.error || "unknown"), "err");
  }
}

/* ------------------------------------------------------- work.ink free-key flow */
// Native phases (bxu::WorkinkPhase): 0 idle, 1 waiting, 2 verifying, 3 ok, 4 failed
let workinkPollTimer = null;
function setGetKeyHint(msg, kind = "") {
  const wrap = $("#license-getkey-hint");
  wrap.className = "license-hint " + kind;
  wrap.querySelector("span:last-child").textContent = msg;
}
$("#license-getkey").addEventListener("click", async () => {
  const btn = $("#license-getkey");
  btn.classList.add("loading"); btn.disabled = true;
  setGetKeyHint("Opening work.ink in your browser…", "working");
  const r = await bridgePost("/workink/start");
  btn.classList.remove("loading");
  if (!r?.ok) {
    btn.disabled = false;
    setGetKeyHint("Could not open browser: " + (r?.error || "unknown"), "err");
    return;
  }
  setGetKeyHint("Complete one checkpoint in your browser. This screen unlocks automatically.", "working");
  startWorkinkPoll();
});

function startWorkinkPoll() {
  if (workinkPollTimer) clearInterval(workinkPollTimer);
  const deadline = Date.now() + 10 * 60 * 1000;
  workinkPollTimer = setInterval(async () => {
    if (Date.now() > deadline) {
      stopWorkinkPoll();
      $("#license-getkey").disabled = false;
      setGetKeyHint("Timed out. Click again to retry.", "err");
      return;
    }
    const s = await bridgeGet("/workink/state");
    if (!s) return;
    if (s.phase === 3) {
      stopWorkinkPoll();
      setGetKeyHint("Key received. Activating…", "ok");
      setTimeout(checkAuth, 220);
    } else if (s.phase === 4) {
      stopWorkinkPoll();
      $("#license-getkey").disabled = false;
      setGetKeyHint(s.error || "Redemption failed. Click again to retry.", "err");
    }
  }, 1500);
}
function stopWorkinkPoll() {
  if (workinkPollTimer) { clearInterval(workinkPollTimer); workinkPollTimer = null; }
}

/* ------------------------------------------------------------------- account */
function maskKey(k) {
  if (!k) return "not activated";
  if (k.length <= 8) return "•".repeat(k.length);
  return k.slice(0, 5) + "•".repeat(Math.max(4, k.length - 9)) + k.slice(-4);
}
function initialFor() {
  if (state.discord?.username) return state.discord.username[0].toUpperCase();
  if (state.tier) return state.tier[0].toUpperCase();
  return "B";
}
function renderAccount() {
  const keyEl = $("#account-key");
  keyEl.textContent = state.keyRevealed ? (state.licenseKey || "not activated") : maskKey(state.licenseKey);
  keyEl.classList.toggle("masked", !state.keyRevealed);

  $("#account-tier").textContent = state.tier || "Free";
  $("#account-hwid").textContent = state.hwid || "unbound";

  const dName = state.discord?.username || null;
  $("#account-discord").textContent = dName ? ("Linked: " + dName) : "Discord not linked";
  $("#account-name").textContent = dName || "Byte Member";
  $("#account-avatar").textContent = initialFor();

  const dBtn = $("#btn-discord-label");
  if (dBtn) dBtn.textContent = dName ? "Reconnect Discord" : "Connect Discord";

  // sidebar footer + statusbar
  $("#sidebar-avatar").textContent = initialFor();
  $("#sidebar-name").textContent = dName || (state.authed ? "Licensed" : "Not signed in");
  $("#sidebar-tier").textContent = state.tier || "Free";
  $("#sb-tier").textContent = state.tier || "—";
}

$("#btn-key-reveal").addEventListener("click", () => {
  state.keyRevealed = !state.keyRevealed;
  renderAccount();
});
$("#btn-copy-key").addEventListener("click", async () => {
  if (!state.licenseKey) { toast("No key to copy.", "warn"); return; }
  try { await navigator.clipboard.writeText(state.licenseKey); toast("License key copied.", "ok"); }
  catch { toast("Clipboard access denied.", "err"); }
});
$("#btn-signout").addEventListener("click", async () => {
  if (!confirm("Sign out and delete the local license file from this machine?")) return;
  await bridgePost("/auth/signout");
  state.authed = false;
  state.keyRevealed = false;
  showLicenseGate("Signed out.");
});
$("#btn-discord-link").addEventListener("click", async () => {
  const r = await bridgePost("/discord/link");
  if (r?.ok) toast("Opened Discord in your browser. Authorize, then come back.", "ok", 4200);
  else toast("Could not open browser: " + (r?.error || "unknown"), "err");
});

/* ------------------------------------------------------------- status polling */
let lastAttachedPid = null;
function setChip(kind, text) {
  const c = $("#chip-status");
  c.className = "status-chip " + (kind || "");
  $("#chip-status-text").textContent = text;
  const dot = $("#chip-dot");
  dot.className = "dot-pulse " + (kind || "");
  // mirror into the executor target badge
  const tb = $("#exec-target");
  const dotClass = kind === "ok" ? "ok" : kind === "warn" ? "warn" : kind === "err" ? "err" : "";
  tb.className = "badge" + (dotClass === "ok" ? " ok" : dotClass === "warn" ? " warn" : "");
  tb.querySelector(".dot").style.background = "currentColor";
  $("#exec-target-text").textContent =
    kind === "ok" ? text.replace(/^Attached /, "") : kind === "warn" ? "Roblox ready" : "No target";
}
function setBridgeBadge(online) {
  const b = $("#bridge-badge");
  if (!b) return;
  b.className = "badge " + (online ? "ok" : "warn");
  $("#bridge-badge-text").textContent = online ? "Connected" : "Offline";
}

async function pollStatus() {
  const s = await bridgeGet("/status");
  setBridgeBadge(state.bridgeOnline);
  if (!s) {
    setChip("err", "Bridge offline");
    $("#sb-pid").querySelector(".v").textContent = "No process";
    return;
  }
  state.pids       = s.pids || [];
  state.robloxPids = s.robloxPids || [];
  state.injectorAvailable = !!s.injectorAvailable;

  const inj = $("#btn-inject");
  const canInject = state.robloxPids.length > 0 && state.pids.length === 0 && state.injectorAvailable;
  inj.toggleAttribute("disabled", !canInject);

  const currentPid = state.pids[0] || null;
  const sbPid = $("#sb-pid").querySelector(".v");

  if (state.pids.length === 0) {
    if (state.robloxPids.length > 0) {
      setChip("warn", "Roblox detected");
      sbPid.textContent = `Roblox ${state.robloxPids[0]}`;
    } else {
      setChip("", "Waiting for Roblox");
      sbPid.textContent = "No process";
    }
    state.activePid = null;
  } else {
    state.activePid = currentPid;
    setChip("ok", `Attached PID ${currentPid}`);
    sbPid.textContent = `PID ${currentPid}`;
  }

  if (currentPid && currentPid !== lastAttachedPid) {
    toast(`Byte attached to Roblox (PID ${currentPid}).`, "ok", 3500);
    log(`Attached to Roblox PID ${currentPid}. Ready to execute.`, "ok");
  } else if (!currentPid && lastAttachedPid) {
    toast("Byte detached from Roblox.", "warn", 3000);
    log(`Detached from PID ${lastAttachedPid}.`, "warn");
  }
  lastAttachedPid = currentPid;
}
setInterval(pollStatus, 1500);

/* ----------------------------------------------------------------- output tail */
async function tailOutput() {
  try {
    const r = await fetch(BRIDGE + "/output?since=" + (state.outputCursor | 0), { cache: "no-store" });
    if (!r.ok) return;
    const j = await r.json();
    if (j.since === 0 && state.outputCursor > 0) state.outputCursor = 0;
    state.outputCursor = j.size || 0;
    if (!j.content) return;
    for (const line of j.content.split("\n")) {
      if (!line) continue;
      const bar = line.indexOf("|");
      const lvl = bar > 0 ? line.slice(0, bar) : "info";
      const msg = bar > 0 ? line.slice(bar + 1) : line;
      const ui  = lvl === "error" ? "err" : lvl === "warn" ? "warn" : "ok";
      log(msg, ui);
    }
  } catch {}
}
setInterval(tailOutput, 400);

/* ----------------------------------------------------------------- Monaco edit */
function makeFallback() {
  state.fallback = true;
  const fb = $("#fallback-editor");
  fb.style.display = "block";
  fb.style.tabSize = String(state.settings.tabSize);
  fb.style.whiteSpace = state.settings.wordWrap ? "pre-wrap" : "pre";
  $("#monaco-host").style.display = "none";
  const cur = state.tabs.find(t => t.id === state.activeTabId);
  if (cur) fb.value = cur.value || "";
}
function loadMonaco() {
  const script = document.createElement("script");
  script.src = "https://cdn.jsdelivr.net/npm/monaco-editor@0.52.0/min/vs/loader.js";
  script.onload = () => {
    require.config({ paths: { vs: "https://cdn.jsdelivr.net/npm/monaco-editor@0.52.0/min/vs" } });
    require(["vs/editor/editor.main"], () => {
      monaco.editor.defineTheme("byte", {
        base: "vs-dark",
        inherit: true,
        rules: [
          { token: "comment", foreground: "5a5570", fontStyle: "italic" },
          { token: "keyword", foreground: "9b82ff" },
          { token: "string",  foreground: "c4b8ff" },
          { token: "number",  foreground: "34d399" },
        ],
        colors: {
          "editor.background":              "#0a0718",
          "editor.foreground":              "#e8e6f2",
          "editorLineNumber.foreground":    "#453f5e",
          "editorLineNumber.activeForeground": "#9b82ff",
          "editorCursor.foreground":        "#9b82ff",
          "editor.lineHighlightBackground": "#0f0b1e",
          "editor.selectionBackground":     "#2c1f57",
          "editor.inactiveSelectionBackground": "#1d1740",
          "editorGutter.background":        "#0a0718",
          "editorWidget.background":        "#0f0b1e",
          "editorWidget.border":            "#1a1436",
          "editorSuggestWidget.background":  "#0f0b1e",
          "editorSuggestWidget.selectedBackground": "#2c1f57",
          "scrollbarSlider.background":     "#ffffff14",
          "scrollbarSlider.hoverBackground":"#ffffff22",
        }
      });
      for (const t of state.tabs) {
        if (!t.model) t.model = monaco.editor.createModel(t.value || "", "lua");
      }
      const first = state.tabs.find(t => t.id === state.activeTabId) || state.tabs[0];
      state.editor = monaco.editor.create($("#monaco-host"), {
        model: first.model,
        language: "lua",
        theme: "byte",
        fontFamily: '"Geist Mono Variable", ui-monospace, Consolas, monospace',
        fontLigatures: true,
        fontSize: 13,
        lineHeight: 20,
        minimap: { enabled: false },
        automaticLayout: true,
        scrollBeyondLastLine: false,
        lineNumbers: "on",
        renderLineHighlight: "all",
        roundedSelection: true,
        padding: { top: 12, bottom: 12 },
        folding: true,
        tabSize: state.settings.tabSize,
        wordWrap: state.settings.wordWrap ? "on" : "off",
        cursorBlinking: "smooth",
        cursorSmoothCaretAnimation: "on",
        smoothScrolling: true,
        scrollbar: { verticalScrollbarSize: 11, horizontalScrollbarSize: 11 }
      });
      // dirty tracking
      state.editor.onDidChangeModelContent(() => {
        const t = state.tabs.find(x => x.id === state.activeTabId);
        if (t && !t.dirty) { t.dirty = true; markTabDirty(t.id, true); }
      });
      $("#fallback-editor").style.display = "none";
    });
  };
  script.onerror = makeFallback;
  document.head.appendChild(script);
}
loadMonaco();
setTimeout(() => { if (!state.editor) makeFallback(); }, 4000);

function applyEditorOptions() {
  if (state.editor && !state.fallback) {
    state.editor.updateOptions({
      tabSize: state.settings.tabSize,
      wordWrap: state.settings.wordWrap ? "on" : "off"
    });
    state.editor.getModel()?.updateOptions({ tabSize: state.settings.tabSize });
  } else {
    const fb = $("#fallback-editor");
    fb.style.tabSize = String(state.settings.tabSize);
    fb.style.whiteSpace = state.settings.wordWrap ? "pre-wrap" : "pre";
  }
}

/* -------------------------------------------------------------------- tabs */
function markTabDirty(id, dirty) {
  const el = $(`.editor-tab[data-tabid="${id}"]`);
  if (el) el.classList.toggle("dirty", !!dirty);
}
function renderTabs() {
  const bar = $("#editor-tabs");
  const addBtn = $("#tab-add");
  Array.from(bar.querySelectorAll(".editor-tab:not(.add)")).forEach(t => t.remove());

  for (const t of state.tabs) {
    const el = document.createElement("button");
    el.className = "editor-tab" + (t.id === state.activeTabId ? " active" : "") + (t.dirty ? " dirty" : "");
    el.dataset.tabid = t.id;
    el.setAttribute("role", "tab");
    el.setAttribute("aria-selected", t.id === state.activeTabId ? "true" : "false");
    el.innerHTML = `<span class="tab-dot"></span><span class="tab-name"></span>
      <span class="close" title="Close tab" aria-label="Close tab">
        <svg viewBox="0 0 12 12" fill="none" stroke="currentColor" stroke-width="1.6"><path d="M3 3l6 6M9 3l-6 6"/></svg>
      </span>`;
    el.querySelector(".tab-name").textContent = t.name;
    el.addEventListener("click", (e) => {
      if (e.target.closest(".close")) { closeTab(t.id); return; }
      switchTab(t.id);
    });
    bar.insertBefore(el, addBtn);
  }
  bar.classList.toggle("multi", state.tabs.length > 1);
}
function switchTab(id) {
  if (state.activeTabId === id) return;
  const next = state.tabs.find(t => t.id === id);
  if (!next) return;
  if (state.fallback) {
    const cur = state.tabs.find(t => t.id === state.activeTabId);
    if (cur) cur.value = $("#fallback-editor").value;
  }
  state.activeTabId = id;
  if (state.editor && !state.fallback) {
    if (!next.model) next.model = monaco.editor.createModel(next.value || "", "lua");
    state.editor.setModel(next.model);
    state.editor.focus();
  } else {
    $("#fallback-editor").value = next.value || "";
  }
  renderTabs();
}
function newTab() {
  const id = state.nextTabId++;
  const n = state.tabs.length + 1;
  const tab = { id, name: `untitled${n}.lua`, value: "", model: null, dirty: false };
  if (state.editor && !state.fallback) tab.model = monaco.editor.createModel("", "lua");
  state.tabs.push(tab);
  state.activeTabId = id;
  if (state.editor && !state.fallback) { state.editor.setModel(tab.model); state.editor.focus(); }
  else $("#fallback-editor").value = "";
  renderTabs();
}
function closeTab(id) {
  if (state.tabs.length <= 1) { toast("At least one tab has to stay open.", "warn"); return; }
  const idx = state.tabs.findIndex(t => t.id === id);
  if (idx === -1) return;
  const t = state.tabs[idx];
  if (t.model && typeof t.model.dispose === "function") { try { t.model.dispose(); } catch {} }
  state.tabs.splice(idx, 1);
  if (state.activeTabId === id) {
    const next = state.tabs[Math.max(0, idx - 1)];
    state.activeTabId = next.id;
    if (state.editor && !state.fallback) {
      if (!next.model) next.model = monaco.editor.createModel(next.value || "", "lua");
      state.editor.setModel(next.model);
    } else {
      $("#fallback-editor").value = next.value || "";
    }
  }
  renderTabs();
}
$("#tab-add").addEventListener("click", newTab);
renderTabs();

/* -------------------------------------------------------------------- execute */
function currentScript() {
  return state.editor && !state.fallback ? state.editor.getValue() : $("#fallback-editor").value;
}
function setRunHint(html) { $("#run-hint").innerHTML = html; }

async function doExecute() {
  const src = currentScript();
  if (!src.trim()) { toast("Nothing to execute.", "warn"); return; }
  if (!state.activePid) { toast("No Roblox attached.", "err"); return; }
  const btn = $("#btn-execute");
  btn.classList.add("loading"); btn.disabled = true;
  log(`Executing ${src.length} bytes to PID ${state.activePid}`, "info");
  const r = await bridgePostRaw("/execute", src);
  btn.classList.remove("loading"); btn.disabled = false;
  if (r?.ok) {
    toast("Script executed.", "ok", 1600);
    log("Executed.", "ok");
    const t = state.tabs.find(x => x.id === state.activeTabId);
    if (t) { t.dirty = false; markTabDirty(t.id, false); }
  } else {
    toast("Execution failed.", "err");
    log("Error: " + (r?.error || "unknown"), "err");
  }
}
$("#btn-execute").addEventListener("click", doExecute);

$("#btn-inject").addEventListener("click", async () => {
  const btn = $("#btn-inject");
  btn.classList.add("loading"); btn.setAttribute("disabled", "");
  log("Injecting Byte into Roblox…", "info");
  toast("Injecting…", "info", 1600);
  const r = await bridgePost("/inject");
  btn.classList.remove("loading");
  if (r?.ok) {
    log("Injector spawned. Waiting for attach.", "ok");
  } else if (r?.tooEarly) {
    toast(r.error || "Roblox is still starting up.", "warn", 3400);
    log(r.error || "Too early.", "warn");
    btn.removeAttribute("disabled");
  } else {
    toast("Inject failed: " + (r?.error || "unknown"), "err");
    log("Error: " + (r?.error || "unknown"), "err");
    btn.removeAttribute("disabled");
  }
});

$("#btn-clipboard").addEventListener("click", async () => {
  try {
    const t = await navigator.clipboard.readText();
    if (!t) { toast("Clipboard empty.", "warn"); return; }
    if (state.editor && !state.fallback) state.editor.setValue(t);
    else $("#fallback-editor").value = t;
    toast("Loaded from clipboard.", "ok", 1500);
  } catch { toast("Clipboard access denied.", "err"); }
});

$("#btn-clear").addEventListener("click", () => {
  if (state.editor && !state.fallback) state.editor.setValue("");
  else $("#fallback-editor").value = "";
});

/* ----------------------------------------------------------------- console clear */
async function clearConsole() {
  $("#console").innerHTML = "";
  $("#console-full").innerHTML = "";
  state.outputCursor = 0;
  await bridgePost("/output/clear");
  renderConsoleEmpty();
}
$("#btn-console-clear").addEventListener("click", clearConsole);

/* --------------------------------------------------------------------- library */
const LIBRARY = [
  { name: "Infinite Yield", icon: "IY", desc: "Admin command suite — prefix commands with ;",
    code: `loadstring(game:HttpGet("https://raw.githubusercontent.com/edgeiy/infiniteyield/master/source", true))()` },
  { name: "Byte Universal", icon: "BU", desc: "Universal script for most games",
    code: `loadstring(game:HttpGet("https://raw.githubusercontent.com/user9127/byte-public/refs/heads/main/Byte-universal.lua", true))()` },
  { name: "Byte Da Hood", icon: "DH", desc: "Da Hood loader",
    code: `loadstring(game:HttpGet("https://raw.githubusercontent.com/user9127/byte-public/refs/heads/main/Byte-dahood.lua", true))()` },
  { name: "Byte Hypershot", icon: "HS", desc: "Hypershot loader",
    code: `loadstring(game:HttpGet("https://raw.githubusercontent.com/user9127/byte-public/refs/heads/main/Byte-hypershot.lua", true))()` },
  { name: "Byte Rivals", icon: "RV", desc: "Rivals loader",
    code: `loadstring(game:HttpGet("https://raw.githubusercontent.com/user9127/byte-public/refs/heads/main/Byte-rivals.lua", true))()` },
  { name: "Dex Explorer", icon: "DX", desc: "Live game explorer and property editor",
    code: `loadstring(game:HttpGet("https://raw.githubusercontent.com/peyton2465/Dex/master/out.lua"))()` },
  { name: "UNC Test", icon: "UT", desc: "Report which executor APIs are supported",
    code: `loadstring(game:HttpGet("https://raw.githubusercontent.com/unified-naming-convention/NamingStandard/refs/heads/main/UNCCheckEnv.lua", true))()` },
  { name: "Print Env", icon: "PE", desc: "Dump the contents of getgenv()",
    code: `for k,v in pairs(getgenv()) do print(k, "=", tostring(v)) end` }
];

async function runLibraryScript(s) {
  if (!state.activePid) { toast("No Roblox attached.", "err"); return; }
  const r = await bridgePostRaw("/execute", s.code);
  if (r?.ok) { toast(`Executed ${s.name}.`, "ok"); log(`${s.name} executed.`, "ok"); }
  else        { toast("Execution failed.", "err"); log(`Error running ${s.name}: ${r?.error || "unknown"}`, "err"); }
}

function renderLibrary(filter = "") {
  const g = $("#library-grid");
  g.innerHTML = "";
  const q = filter.trim().toLowerCase();
  const list = q ? LIBRARY.filter(s => (s.name + " " + s.desc).toLowerCase().includes(q)) : LIBRARY;

  if (!list.length) {
    g.innerHTML = `<div class="empty" style="grid-column:1/-1;">
      <div class="glyph"><svg viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.3"><circle cx="7" cy="7" r="4.5"/><path d="M10.5 10.5L14 14"/></svg></div>
      <h3>No matching scripts</h3>
      <p>Nothing matches “${q.replace(/[<>&]/g, "")}”. Try a different search.</p>
    </div>`;
    $("#library-count").textContent = `0 of ${LIBRARY.length} scripts`;
    return;
  }

  list.forEach((s, i) => {
    // A div (not <button>) so stacked content sizes correctly — Chromium
    // under-measures a multi-row flex-column <button>, clipping the card.
    const c = document.createElement("div");
    c.className = "script-card spotlight";
    c.setAttribute("role", "button");
    c.setAttribute("tabindex", "0");
    c.setAttribute("aria-label", `Run ${s.name}`);
    c.style.animationDelay = (i * 28) + "ms";
    c.innerHTML = `
      <div class="top">
        <span class="icon">${s.icon}</span>
        <span class="run-chip">Run
          <svg viewBox="0 0 16 16" width="11" height="11" fill="none" stroke="currentColor" stroke-width="1.6"><path d="M5 3l6 5-6 5" stroke-linejoin="round"/></svg>
        </span>
      </div>
      <h3></h3><p></p>`;
    c.querySelector("h3").textContent = s.name;
    c.querySelector("p").textContent  = s.desc;
    c.addEventListener("click", () => runLibraryScript(s));
    c.addEventListener("keydown", (e) => {
      if (e.key === "Enter" || e.key === " ") { e.preventDefault(); runLibraryScript(s); }
    });
    c.addEventListener("pointermove", (e) => {
      const r = c.getBoundingClientRect();
      c.style.setProperty("--mx", `${e.clientX - r.left}px`);
      c.style.setProperty("--my", `${e.clientY - r.top}px`);
    });
    g.appendChild(c);
  });

  $("#library-count").textContent = q
    ? `${list.length} of ${LIBRARY.length} scripts`
    : `${LIBRARY.length} scripts`;
}
renderLibrary();
$("#library-search").addEventListener("input", (e) => renderLibrary(e.target.value));

/* --------------------------------------------------------------------- settings */
function syncSwitch(id, on) {
  const el = $(id);
  if (!el) return;
  el.classList.toggle("on", !!on);
  el.setAttribute("aria-checked", on ? "true" : "false");
}
async function loadSettings() {
  const s = await bridgeGet("/settings");
  if (!s) return;
  state.settings.autoInject = !!s.autoInject;
  state.settings.autoUpdate = s.autoUpdate !== false;
  if (typeof s.tabSize === "number" && s.tabSize > 0) state.settings.tabSize = s.tabSize;

  // word wrap is editor-local; persisted in the WebView's own storage
  try { state.settings.wordWrap = localStorage.getItem("byte.wordWrap") === "1"; } catch {}

  syncSwitch("#switch-autoinject", state.settings.autoInject);
  syncSwitch("#switch-autoupdate", state.settings.autoUpdate);
  syncSwitch("#switch-wordwrap", state.settings.wordWrap);
  $("#select-tabsize").value = String(state.settings.tabSize);

  if (s.version) {
    state.version = s.version;
    $("#settings-version").textContent = s.version;
    $("#sb-version").textContent = s.version;
    $("#sidebar-version").textContent = s.version;
  }
  applyEditorOptions();
}

$("#switch-autoinject").addEventListener("click", async () => {
  state.settings.autoInject = !state.settings.autoInject;
  syncSwitch("#switch-autoinject", state.settings.autoInject);
  await bridgePut("/settings", { autoInject: state.settings.autoInject });
});
$("#switch-autoupdate").addEventListener("click", async () => {
  state.settings.autoUpdate = !state.settings.autoUpdate;
  syncSwitch("#switch-autoupdate", state.settings.autoUpdate);
  await bridgePut("/settings", { autoUpdate: state.settings.autoUpdate });
});
$("#switch-wordwrap").addEventListener("click", () => {
  state.settings.wordWrap = !state.settings.wordWrap;
  syncSwitch("#switch-wordwrap", state.settings.wordWrap);
  try { localStorage.setItem("byte.wordWrap", state.settings.wordWrap ? "1" : "0"); } catch {}
  applyEditorOptions();
});
$("#select-tabsize").addEventListener("change", async (e) => {
  const v = parseInt(e.target.value, 10) || 4;
  state.settings.tabSize = v;
  applyEditorOptions();
  await bridgePut("/settings", { tabSize: v });
});
$("#btn-kill-roblox").addEventListener("click", async () => {
  if (!confirm("Force-close every running Roblox process?")) return;
  const r = await bridgePost("/kill-roblox");
  if (r?.ok) {
    const n = r.killed | 0;
    toast(n ? `Closed ${n} Roblox process${n > 1 ? "es" : ""}.` : "No Roblox process was running.", n ? "ok" : "warn");
    log(`Force-closed ${n} Roblox process(es).`, "warn");
  } else {
    toast("Could not close Roblox.", "err");
  }
});

/* --------------------------------------------------------------------- update */
async function checkUpdate(userInitiated = false) {
  if (userInitiated) {
    const b = $("#btn-check-update");
    b.classList.add("loading"); b.disabled = true;
  }
  const r = await bridgeGet("/update/check");
  if (userInitiated) {
    const b = $("#btn-check-update");
    b.classList.remove("loading"); b.disabled = false;
  }
  if (!r) { if (userInitiated) toast("Update check failed.", "err"); return; }
  $("#settings-latest").textContent = r.latest || "?";
  state.latestVersion = r.latest;
  if (r.updateAvailable) {
    $("#update-version").textContent = r.latest;
    $("#update-desc").textContent = r.notes || "A new build is available.";
    $("#update-banner").classList.add("show");
    $("#sb-update").style.display = "";
    if (userInitiated) toast(`Update ${r.latest} available.`, "ok");
  } else {
    $("#update-banner").classList.remove("show");
    $("#sb-update").style.display = "none";
    if (userInitiated) toast("You are on the latest version.", "ok");
  }
}
$("#btn-check-update").addEventListener("click", () => checkUpdate(true));
$("#update-dismiss").addEventListener("click", () => $("#update-banner").classList.remove("show"));
$("#update-apply").addEventListener("click", async () => {
  const btn = $("#update-apply");
  btn.classList.add("loading"); btn.disabled = true;
  const r = await bridgePost("/update/apply");
  btn.classList.remove("loading");
  if (r?.ok) {
    toast("Downloaded. Restart to apply.", "ok", 4000);
    btn.textContent = "Restart now";
    btn.disabled = false;
    btn.onclick = async () => { await bridgePost("/update/restart"); };
  } else {
    btn.textContent = "Retry";
    btn.disabled = false;
    toast("Update failed: " + (r?.error || "unknown"), "err");
  }
});
$("#sb-update").addEventListener("click", () => goToPage("settings"));

/* --------------------------------------------------------------- global keys */
document.addEventListener("keydown", e => {
  // run
  if ((e.ctrlKey || e.metaKey) && e.key === "Enter") { e.preventDefault(); doExecute(); return; }
  // new tab
  if ((e.ctrlKey || e.metaKey) && (e.key === "t" || e.key === "T")) {
    if ($(".page[data-page='execution']").classList.contains("active")) { e.preventDefault(); newTab(); }
    return;
  }
  // clear console
  if ((e.ctrlKey || e.metaKey) && (e.key === "l" || e.key === "L")) { e.preventDefault(); clearConsole(); return; }
  // page nav Ctrl+1..5
  if ((e.ctrlKey || e.metaKey) && e.key >= "1" && e.key <= "5") {
    const idx = parseInt(e.key, 10) - 1;
    if (PAGE_IDS[idx]) { e.preventDefault(); goToPage(PAGE_IDS[idx]); }
  }
});

/* ---------------------------------------------------------------------- startup */
(async () => {
  renderConsoleEmpty();
  // deep-link: open the page named in the URL hash (falls back to Executor)
  const initial = (location.hash || "").replace(/^#/, "");
  if (PAGE_IDS.includes(initial)) goToPage(initial);
  setBootMsg("Checking license…");
  await checkAuth();
  setBootMsg("Loading settings…");
  await loadSettings();
  await pollStatus();
  if (state.settings.autoUpdate) await checkUpdate(false);
  setInterval(() => state.settings.autoUpdate && checkUpdate(false), 30 * 60 * 1000);
})();
