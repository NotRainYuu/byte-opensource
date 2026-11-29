import os
import base64

project_root = r"C:\Users\DG\bytesrc"
installer_dir = os.path.join(project_root, "Installer")
byte_ui_dir = os.path.join(project_root, "ByteUI", "byte-installer")
assets_dir = os.path.join(byte_ui_dir, "assets")

logo_path = os.path.join(assets_dir, "byte-logo.png")
with open(logo_path, "rb") as f:
    logo_b64 = base64.b64encode(f.read()).decode("ascii")

data_logo_png = f"data:image/png;base64,{logo_b64}"

css_content = """
:root {
  --bg-app: #09090c;
  --bg-card: #111116;
  --bg-sub: #16161e;
  --bg-input: #14141c;
  --border: #22222e;
  --border-focus: #3b3b4f;
  --accent: #a855f7;
  --accent-glow: rgba(168, 85, 247, 0.35);
  --text-main: #f4f4f6;
  --text-sub: #a1a1aa;
  --text-muted: #71717a;
  --font-sans: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif;
  --font-mono: "Cascadia Code", Consolas, "Courier New", monospace;
}

* {
  box-sizing: border-box;
  margin: 0;
  padding: 0;
  user-select: none;
}

body {
  font-family: var(--font-sans);
  background: var(--bg-app);
  color: var(--text-main);
  height: 100vh;
  overflow: hidden;
  display: flex;
  flex-direction: column;
}

.window-frame {
  display: flex;
  flex-direction: column;
  height: 100%;
  border: 1px solid var(--border);
  background: var(--bg-app);
}

.titlebar {
  height: 38px;
  background: #0d0d12;
  border-bottom: 1px solid var(--border);
  display: flex;
  align-items: center;
  justify-content: space-between;
  padding: 0 12px;
  -webkit-app-region: drag;
  app-region: drag;
}

.tb-brand {
  display: flex;
  align-items: center;
  gap: 8px;
}

.tb-logo {
  width: 18px;
  height: 18px;
  object-fit: contain;
}

.tb-title {
  font-size: 12px;
  font-weight: 600;
  color: var(--text-sub);
  letter-spacing: 0.02em;
}

.tb-controls {
  display: flex;
  align-items: center;
  -webkit-app-region: no-drag;
  app-region: no-drag;
}

.tb-btn {
  width: 32px;
  height: 28px;
  background: transparent;
  border: none;
  color: var(--text-muted);
  display: grid;
  place-items: center;
  cursor: pointer;
  border-radius: 4px;
  transition: all 0.15s ease;
}

.tb-btn:hover {
  background: rgba(255, 255, 255, 0.08);
  color: var(--text-main);
}

.tb-btn.tb-close:hover {
  background: #ef4444;
  color: #ffffff;
}

.installer-content {
  flex: 1;
  display: flex;
  flex-direction: column;
  position: relative;
  overflow: hidden;
}

.step-card {
  position: absolute;
  inset: 0;
  display: none;
  flex-direction: column;
  padding: 22px 30px;
}

.step-card.active {
  display: flex;
}

.brand-hero {
  text-align: center;
  margin-bottom: 14px;
}

.hero-logo-wrap {
  width: 50px;
  height: 50px;
  margin: 0 auto 8px;
  position: relative;
  display: grid;
  place-items: center;
}

.hero-logo {
  width: 42px;
  height: 42px;
  object-fit: contain;
  position: relative;
  z-index: 2;
}

.hero-glow {
  position: absolute;
  inset: 0;
  border-radius: 50%;
  background: var(--accent-glow);
  filter: blur(16px);
  z-index: 1;
}

.hero-logo-wrap.pulse .hero-glow {
  animation: glowPulse 2s infinite alternate ease-in-out;
}

.hero-glow.success-glow {
  background: rgba(34, 197, 94, 0.45);
}

.hero-glow.error-glow {
  background: rgba(239, 68, 68, 0.45);
}

@keyframes glowPulse {
  0% { transform: scale(0.8); opacity: 0.5; }
  100% { transform: scale(1.3); opacity: 0.9; }
}

.hero-title {
  font-size: 20px;
  font-weight: 700;
  color: var(--text-main);
  letter-spacing: -0.01em;
}

.hero-sub {
  font-size: 12.5px;
  color: var(--text-sub);
  margin-top: 4px;
}

.config-section {
  margin-bottom: 14px;
}

.field-label {
  display: block;
  font-size: 11px;
  font-weight: 600;
  text-transform: uppercase;
  letter-spacing: 0.05em;
  color: var(--text-muted);
  margin-bottom: 6px;
}

.path-row {
  display: flex;
  gap: 8px;
}

.path-input {
  flex: 1;
  background: var(--bg-input);
  border: 1px solid var(--border);
  border-radius: 6px;
  padding: 8px 12px;
  font-family: var(--font-mono);
  font-size: 12px;
  color: var(--text-main);
  outline: none;
  transition: border-color 0.15s;
}

.path-input:focus {
  border-color: #55556a;
}

.mandatory-box {
  background: var(--bg-card);
  border: 1px solid var(--border);
  border-radius: 8px;
  padding: 14px 16px;
  margin-bottom: 14px;
}

.features-header {
  display: flex;
  align-items: center;
  justify-content: space-between;
  margin-bottom: 10px;
}

.features-title {
  font-size: 12px;
  font-weight: 600;
  color: var(--text-sub);
  letter-spacing: 0.02em;
}

.pkg-tree {
  display: flex;
  flex-direction: column;
  gap: 6px;
  background: rgba(0, 0, 0, 0.25);
  border: 1px solid rgba(255, 255, 255, 0.04);
  border-radius: 6px;
  padding: 10px 14px;
}

.pkg-root {
  display: flex;
  align-items: center;
  gap: 8px;
  font-family: var(--font-mono);
  font-size: 12px;
  color: var(--text-main);
  padding-bottom: 6px;
  border-bottom: 1px solid rgba(255, 255, 255, 0.05);
}

.pkg-folder-icon {
  color: #d4d4d8;
  display: flex;
  align-items: center;
}

.pkg-root-name {
  font-weight: 700;
  color: #f4f4f6;
}

.pkg-root-sub {
  font-family: var(--font-sans);
  font-size: 11px;
  color: var(--text-muted);
  margin-left: auto;
}

.pkg-list {
  display: flex;
  flex-direction: column;
  gap: 6px;
  margin-top: 4px;
}

.pkg-item {
  display: flex;
  align-items: center;
  gap: 8px;
}

.pkg-line {
  font-family: var(--font-mono);
  font-size: 11px;
  color: #52525b;
}

.pkg-item-icon {
  width: 18px;
  height: 18px;
  border-radius: 4px;
  display: grid;
  place-items: center;
  flex-shrink: 0;
}

.pkg-item-icon.exe {
  color: #ffffff;
  background: rgba(255, 255, 255, 0.1);
}

.pkg-item-icon.dir {
  color: #e4e4e7;
  background: rgba(255, 255, 255, 0.08);
}

.pkg-item-text {
  display: flex;
  align-items: baseline;
  gap: 8px;
  flex: 1;
  min-width: 0;
}

.pkg-name {
  font-family: var(--font-mono);
  font-size: 12px;
  font-weight: 600;
  color: var(--text-main);
}

.pkg-desc {
  font-size: 11px;
  color: var(--text-muted);
  white-space: nowrap;
  overflow: hidden;
  text-overflow: ellipsis;
}

.pkg-tag {
  font-size: 9.5px;
  font-weight: 600;
  padding: 1px 6px;
  border-radius: 3px;
  background: rgba(255, 255, 255, 0.06);
  color: #d4d4d8;
  border: 1px solid rgba(255, 255, 255, 0.08);
}

.summary-box {
  display: flex;
  flex-direction: column;
  gap: 12px;
}

.summary-line {
  display: flex;
  align-items: center;
  gap: 8px;
  font-size: 12px;
}

.summary-label {
  color: var(--text-muted);
  font-weight: 500;
  white-space: nowrap;
}

.summary-val {
  color: var(--text-main);
  font-family: var(--font-mono);
  font-size: 11.5px;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}

.summary-badges {
  display: flex;
  gap: 8px;
  flex-wrap: wrap;
}

.error-box {
  background: rgba(239, 68, 68, 0.08);
  border-color: rgba(239, 68, 68, 0.25);
}

.error-detail-text {
  font-size: 12px;
  color: #fca5a5;
  line-height: 1.4;
}

.actions-bar {
  margin-top: auto;
  display: flex;
  align-items: center;
  justify-content: flex-end;
  gap: 10px;
}

.btn {
  padding: 8px 18px;
  border-radius: 6px;
  font-size: 12.5px;
  font-weight: 600;
  cursor: pointer;
  border: none;
  transition: all 0.15s ease;
  font-family: inherit;
}

.btn-primary {
  background: #ffffff;
  color: #000000;
  box-shadow: 0 2px 8px rgba(255, 255, 255, 0.12);
}

.btn-primary:hover {
  background: #e6e6e8;
  transform: translateY(-1px);
  box-shadow: 0 4px 12px rgba(255, 255, 255, 0.2);
}

.btn-primary:active {
  transform: scale(0.98);
}

.btn-ghost {
  background: transparent;
  color: var(--text-muted);
}

.btn-ghost:hover {
  background: rgba(255, 255, 255, 0.06);
  color: var(--text-main);
}

.btn-browse {
  background: #1a1a22;
  border: 1px solid var(--border);
  color: var(--text-main);
}

.btn-browse:hover {
  background: #252530;
  border-color: #3f3f50;
}

.installing-hero {
  margin: auto auto 20px auto;
  text-align: center;
}

.decrypt-status-wrap {
  margin-top: 16px;
}

.decrypt-text {
  font-family: var(--font-mono);
  font-size: 14px;
  font-weight: 600;
  color: #ffffff;
  letter-spacing: 0.02em;
}

.progress-wrap {
  margin-bottom: 12px;
}

.segments {
  display: flex;
  gap: 4px;
  margin-bottom: 6px;
}

.seg {
  flex: 1;
  height: 2px;
  background: #1c1c24;
  border-radius: 1px;
  transition: background 0.3s;
}

.seg.active {
  background: #ffffff;
}

.progress-bar-bg {
  width: 100%;
  height: 5px;
  background: #181820;
  border-radius: 3px;
  overflow: hidden;
}

.progress-bar-fill {
  height: 100%;
  background: #ffffff;
  border-radius: 3px;
  transition: width 0.15s ease;
}

.sub-log {
  font-size: 11px;
  color: var(--text-muted);
  text-align: center;
  margin-bottom: auto;
}
"""

js_content = """
function animateDecryptedText({
  element,
  text,
  speed = 35,
  characters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*()_+",
  onProgress = () => {}
}) {
  return new Promise((resolve) => {
    if (!element) return resolve();
    if (element._animInterval) clearInterval(element._animInterval);
    const len = text.length;
    let revealed = 0;
    element._animInterval = setInterval(() => {
      if (revealed < len) {
        revealed++;
        const scrambled = text
          .split("")
          .map((ch, idx) => {
            if (ch === " ") return " ";
            if (idx < revealed) return text[idx];
            return characters[Math.floor(Math.random() * characters.length)];
          })
          .join("");
        element.textContent = scrambled;
        onProgress(revealed / len);
      } else {
        clearInterval(element._animInterval);
        element._animInterval = null;
        element.textContent = text;
        onProgress(1.0);
        resolve();
      }
    }, speed);
  });
}

let selectedPath = "C:\\\\Users\\\\DG\\\\AppData\\\\Local\\\\Byte";

const $ = (sel) => document.querySelector(sel);
const stepConfig = $("#step-config");
const stepInstalling = $("#step-installing");
const stepComplete = $("#step-complete");
const stepError = $("#step-error");
const inputTargetDir = $("#input-target-dir");
const btnBrowse = $("#btn-browse");
const btnInstall = $("#btn-install");
const btnCancel = $("#btn-cancel");
const btnLaunch = $("#btn-launch");
const btnOpenFolder = $("#btn-open-folder");
const btnFinish = $("#btn-finish");
const btnErrClose = $("#btn-err-close");
const btnErrRetry = $("#btn-err-retry");
const decryptEl = $("#install-decrypt-text");
const progressFill = $("#install-progress-fill");
const subLogEl = $("#install-sublog");
const completePathEl = $("#complete-path");
const errorMsgEl = $("#error-message-text");
const errorDetailEl = $("#error-detail");
const segments = document.querySelectorAll("#install-segments .seg");

function setProgress(ratio, sublog = "") {
  if (progressFill) {
    progressFill.style.width = `${Math.min(100, Math.max(5, ratio * 100))}%`;
  }
  if (subLogEl && sublog) {
    subLogEl.textContent = sublog;
  }
  const activeCount = Math.min(4, Math.ceil(ratio * 4));
  segments.forEach((seg, i) => {
    seg.classList.toggle("active", i < activeCount);
  });
}

function switchStep(toEl) {
  [stepConfig, stepInstalling, stepComplete, stepError].forEach((el) => {
    if (el) el.classList.remove("active");
  });
  if (toEl) toEl.classList.add("active");
}

const bridge = {
  isWebView: typeof window.chrome !== "undefined" && typeof window.chrome.webview !== "undefined",
  isElectron: typeof window.electronApi !== "undefined",
  post(cmd, data = {}) {
    if (this.isWebView) {
      try {
        window.chrome.webview.postMessage(JSON.stringify({ cmd, ...data }));
      } catch (e) {
        console.error("WebView post error:", e);
      }
    } else if (this.isElectron) {
      switch (cmd) {
        case "minimize":
          window.electronApi.minimize?.();
          break;
        case "close":
          window.electronApi.close?.();
          break;
        case "launch":
          window.electronApi.launchByte?.(selectedPath);
          setTimeout(() => window.electronApi.close?.(), 400);
          break;
        case "open-folder":
          window.electronApi.openFolder?.(selectedPath);
          break;
      }
    }
  }
};

function handleHostMessage(msg) {
  if (!msg || !msg.type) return;
  if (msg.type === "default-dir" || msg.type === "directory-chosen") {
    if (inputTargetDir && msg.dir) {
      inputTargetDir.value = msg.dir;
      selectedPath = msg.dir;
    }
  } else if (msg.type === "phase") {
    switchStep(stepInstalling);
    animateDecryptedText({
      element: decryptEl,
      text: msg.label || "Processing..."
    });
    if (typeof msg.pct === "number") {
      setProgress(msg.pct / 100, msg.label);
    }
  } else if (msg.type === "progress") {
    if (typeof msg.pct === "number") {
      setProgress(msg.pct / 100);
    }
  } else if (msg.type === "log") {
    if (subLogEl && msg.msg) {
      subLogEl.textContent = msg.msg;
    }
  } else if (msg.type === "done") {
    setProgress(1.0, "Installation complete!");
    setTimeout(() => {
      if (completePathEl) {
        completePathEl.textContent = msg.targetDir || inputTargetDir.value || selectedPath;
      }
      switchStep(stepComplete);
    }, 400);
  } else if (msg.type === "error") {
    if (errorMsgEl) {
      errorMsgEl.textContent = msg.msg || "Installation error";
    }
    if (errorDetailEl) {
      errorDetailEl.textContent = msg.msg || "Check installer log for more details.";
    }
    switchStep(stepError);
  } else if (msg.type === "launching") {
    if (decryptEl) decryptEl.textContent = "Launching Byte...";
    if (subLogEl) subLogEl.textContent = "Starting Byte launcher process...";
  }
}

if (bridge.isWebView) {
  window.chrome.webview.addEventListener("message", (ev) => {
    try {
      const data = typeof ev.data === "string" ? JSON.parse(ev.data) : ev.data;
      handleHostMessage(data);
    } catch (e) {
      console.warn("Error parsing host message:", e);
    }
  });
}

async function runInstallation() {
  switchStep(stepInstalling);
  setProgress(0.05, "Preparing installation...");

  const targetDir = inputTargetDir.value.trim() || selectedPath;
  selectedPath = targetDir;

  if (bridge.isWebView) {
    bridge.post("start", {
      targetDir: targetDir,
      createDesktopShortcut: true,
      createStartMenuShortcut: true
    });
  } else if (bridge.isElectron) {
    try {
      await animateDecryptedText({
        element: decryptEl,
        text: "Initializing Installer",
        speed: 40,
        onProgress: (p) => setProgress(0.05 + p * 0.15, "Validating installation environment...")
      });
      await window.electronApi.install({
        targetDir,
        createDesktopShortcut: true,
        createStartMenuShortcut: true
      });
      setProgress(1.0, "Installation complete!");
      if (completePathEl) completePathEl.textContent = targetDir;
      switchStep(stepComplete);
    } catch (err) {
      if (errorMsgEl) errorMsgEl.textContent = err.message || "Failed to install Byte";
      switchStep(stepError);
    }
  }
}

document.addEventListener("DOMContentLoaded", async () => {
  if (bridge.isWebView) {
    bridge.post("get-default-dir");
  } else if (bridge.isElectron) {
    try {
      const defaultDir = await window.electronApi.getDefaultDir();
      if (defaultDir) {
        inputTargetDir.value = defaultDir;
        selectedPath = defaultDir;
      }
    } catch {}
  }

  btnBrowse?.addEventListener("click", async () => {
    if (bridge.isWebView) {
      bridge.post("choose-directory", { current: inputTargetDir.value });
    } else if (bridge.isElectron) {
      const chosen = await window.electronApi.chooseDirectory(inputTargetDir.value);
      if (chosen) {
        inputTargetDir.value = chosen;
        selectedPath = chosen;
      }
    }
  });

  btnInstall?.addEventListener("click", () => {
    if (!inputTargetDir.value.trim()) {
      inputTargetDir.focus();
      return;
    }
    runInstallation();
  });

  btnCancel?.addEventListener("click", () => bridge.post("close"));
  btnFinish?.addEventListener("click", () => bridge.post("close"));
  btnErrClose?.addEventListener("click", () => bridge.post("close"));
  btnErrRetry?.addEventListener("click", () => switchStep(stepConfig));
  btnLaunch?.addEventListener("click", () => bridge.post("launch"));
  btnOpenFolder?.addEventListener("click", () => bridge.post("open-folder", { dir: selectedPath }));

  $("#btn-min")?.addEventListener("click", () => bridge.post("minimize"));
  $("#btn-close")?.addEventListener("click", () => bridge.post("close"));
});
"""

def generate_html(logo_src, inline_css=False, inline_js=False):
    css_tag = f"<style>{css_content}</style>" if inline_css else '<link rel="stylesheet" href="installer.css" />'
    js_tag = f"<script>{js_content}</script>" if inline_js else '<script src="installer.js"></script>'
    
    return f"""<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>Byte Installer</title>
  {css_tag}
</head>
<body>
  <div class="window-frame">
    <header class="titlebar" id="titlebar">
      <div class="tb-brand">
        <img src="{logo_src}" alt="Byte" class="tb-logo" />
        <span class="tb-title">Byte Installer</span>
      </div>
      <div class="tb-controls">
        <button type="button" class="tb-btn" id="btn-min" aria-label="Minimize">
          <svg viewBox="0 0 12 12" width="10" height="10"><path d="M2 6h8" stroke="currentColor" stroke-width="1.2" stroke-linecap="round"/></svg>
        </button>
        <button type="button" class="tb-btn tb-close" id="btn-close" aria-label="Close">
          <svg viewBox="0 0 12 12" width="10" height="10"><path d="M2.5 2.5l7 7M9.5 2.5l-7 7" stroke="currentColor" stroke-width="1.2" stroke-linecap="round"/></svg>
        </button>
      </div>
    </header>

    <main class="installer-content">
      <section class="step-card active" id="step-config">
        <div class="brand-hero">
          <div class="hero-logo-wrap">
            <img src="{logo_src}" alt="Byte Logo" class="hero-logo" />
            <div class="hero-glow"></div>
          </div>
          <h1 class="hero-title">Install Byte</h1>
          <p class="hero-sub">The modern, dark-themed Luau executor & launcher.</p>
        </div>

        <div class="config-section">
          <label class="field-label" for="input-target-dir">Destination Folder</label>
          <div class="path-row">
            <input type="text" id="input-target-dir" class="path-input" spellcheck="false" value="C:\\Users\\DG\\AppData\\Local\\Byte" />
            <button type="button" class="btn btn-browse" id="btn-browse">Browse…</button>
          </div>
        </div>

        <div class="features-box mandatory-box">
          <div class="features-header">
            <span class="features-title">Byte Directory Structure</span>
          </div>

          <div class="pkg-tree">
            <div class="pkg-root">
              <span class="pkg-folder-icon">
                <svg viewBox="0 0 16 16" width="14" height="14" fill="none" stroke="currentColor" stroke-width="1.3"><path d="M2 4.4c0-.6.4-1 1-1h3.1l1.5 1.5H13c.6 0 1 .4 1 1v6.6c0 .6-.4 1-1 1H3c-.6 0-1-.4-1-1z"/></svg>
              </span>
              <span class="pkg-root-name">Byte\\</span>
              <span class="pkg-root-sub">Target Installation Directory</span>
            </div>

            <div class="pkg-list">
              <div class="pkg-item">
                <span class="pkg-line">├─</span>
                <span class="pkg-item-icon exe">
                  <svg viewBox="0 0 16 16" width="13" height="13" fill="none" stroke="currentColor" stroke-width="1.3"><path d="M3.5 2.5h6l3.5 3.5v7.5c0 .6-.4 1-1 1h-8.5c-.6 0-1-.4-1-1v-10c0-.6.4-1 1-1z"/><path d="M9.5 2.5v3.5h3.5"/></svg>
                </span>
                <div class="pkg-item-text">
                  <span class="pkg-name">Byte.exe</span>
                  <span class="pkg-desc">Core launcher executable</span>
                </div>
                <span class="pkg-tag">Required</span>
              </div>

              <div class="pkg-item">
                <span class="pkg-line">├─</span>
                <span class="pkg-item-icon dir">
                  <svg viewBox="0 0 16 16" width="13" height="13" fill="none" stroke="currentColor" stroke-width="1.3"><path d="M2 4.4c0-.6.4-1 1-1h3.1l1.5 1.5H13c.6 0 1 .4 1 1v6.6c0 .6-.4 1-1 1H3c-.6 0-1-.4-1-1z"/></svg>
                </span>
                <div class="pkg-item-text">
                  <span class="pkg-name">workspace\\</span>
                  <span class="pkg-desc">Script storage & file operations</span>
                </div>
                <span class="pkg-tag">Required</span>
              </div>

              <div class="pkg-item">
                <span class="pkg-line">├─</span>
                <span class="pkg-item-icon dir">
                  <svg viewBox="0 0 16 16" width="13" height="13" fill="none" stroke="currentColor" stroke-width="1.3"><path d="M2 4.4c0-.6.4-1 1-1h3.1l1.5 1.5H13c.6 0 1 .4 1 1v6.6c0 .6-.4 1-1 1H3c-.6 0-1-.4-1-1z"/></svg>
                </span>
                <div class="pkg-item-text">
                  <span class="pkg-name">script\\</span>
                  <span class="pkg-desc">Local Luau scripts library</span>
                </div>
                <span class="pkg-tag">Required</span>
              </div>

              <div class="pkg-item">
                <span class="pkg-line">└─</span>
                <span class="pkg-item-icon dir">
                  <svg viewBox="0 0 16 16" width="13" height="13" fill="none" stroke="currentColor" stroke-width="1.3"><path d="M2 4.4c0-.6.4-1 1-1h3.1l1.5 1.5H13c.6 0 1 .4 1 1v6.6c0 .6-.4 1-1 1H3c-.6 0-1-.4-1-1z"/></svg>
                </span>
                <div class="pkg-item-text">
                  <span class="pkg-name">autoexc\\</span>
                  <span class="pkg-desc">Auto-execute scripts on attach</span>
                </div>
                <span class="pkg-tag">Required</span>
              </div>
            </div>
          </div>
        </div>

        <div class="actions-bar">
          <button type="button" class="btn btn-ghost" id="btn-cancel">Cancel</button>
          <button type="button" class="btn btn-primary" id="btn-install">Install Byte</button>
        </div>
      </section>

      <section class="step-card" id="step-installing">
        <div class="installing-hero">
          <div class="hero-logo-wrap pulse">
            <img src="{logo_src}" alt="Byte Logo" class="hero-logo" />
            <div class="hero-glow"></div>
          </div>
          <div class="decrypt-status-wrap">
            <span class="decrypt-text" id="install-decrypt-text">Initializing installer</span>
          </div>
        </div>

        <div class="progress-wrap">
          <div class="segments" id="install-segments">
            <span class="seg active"></span>
            <span class="seg"></span>
            <span class="seg"></span>
            <span class="seg"></span>
          </div>
          <div class="progress-bar-bg">
            <div class="progress-bar-fill" id="install-progress-fill" style="width: 5%;"></div>
          </div>
        </div>

        <div class="sub-log" id="install-sublog">Preparing directories...</div>
      </section>

      <section class="step-card" id="step-complete">
        <div class="brand-hero">
          <div class="hero-logo-wrap">
            <img src="{logo_src}" alt="Byte Logo" class="hero-logo" />
            <div class="hero-glow success-glow"></div>
          </div>
          <h1 class="hero-title">Installation Complete</h1>
          <p class="hero-sub">Byte has been successfully installed and configured on your system.</p>
        </div>

        <div class="mandatory-box summary-box">
          <div class="summary-line">
            <span class="summary-label">Target Folder:</span>
            <span class="summary-val" id="complete-path">C:\\Users\\DG\\AppData\\Local\\Byte</span>
          </div>
          <div class="summary-badges">
            <span class="pkg-tag">Core Ready</span>
            <span class="pkg-tag">Shortcuts Created</span>
            <span class="pkg-tag">AV Exclusions Configured</span>
          </div>
        </div>

        <div class="actions-bar">
          <button type="button" class="btn btn-browse" id="btn-open-folder">Open Folder</button>
          <button type="button" class="btn btn-ghost" id="btn-finish">Finish</button>
          <button type="button" class="btn btn-primary" id="btn-launch">Launch Byte</button>
        </div>
      </section>

      <section class="step-card" id="step-error">
        <div class="brand-hero">
          <div class="hero-logo-wrap">
            <img src="{logo_src}" alt="Byte Logo" class="hero-logo" />
            <div class="hero-glow error-glow"></div>
          </div>
          <h1 class="hero-title">Installation Interrupted</h1>
          <p class="hero-sub" id="error-message-text">Something went wrong during setup.</p>
        </div>

        <div class="mandatory-box error-box">
          <div class="error-detail-text" id="error-detail">Please verify network connectivity and ensure anti-virus allows installation.</div>
        </div>

        <div class="actions-bar">
          <button type="button" class="btn btn-ghost" id="btn-err-close">Close</button>
          <button type="button" class="btn btn-primary" id="btn-err-retry">Retry Installation</button>
        </div>
      </section>
    </main>
  </div>

  {js_tag}
</body>
</html>
"""

# 1. Write the self-contained ui.html for the C++ native installer
ui_html_path = os.path.join(installer_dir, "res", "ui.html")
with open(ui_html_path, "w", encoding="utf-8") as f:
    f.write(generate_html(data_logo_png, inline_css=True, inline_js=True))
print("Wrote C++ native installer embedded UI to:", ui_html_path)

# 2. Write the modular files for ByteUI/byte-installer
with open(os.path.join(byte_ui_dir, "installer.css"), "w", encoding="utf-8") as f:
    f.write(css_content.strip())
print("Wrote ByteUI/byte-installer/installer.css")

with open(os.path.join(byte_ui_dir, "installer.js"), "w", encoding="utf-8") as f:
    f.write(js_content.strip())
print("Wrote ByteUI/byte-installer/installer.js")

with open(os.path.join(byte_ui_dir, "installer.html"), "w", encoding="utf-8") as f:
    f.write(generate_html("assets/byte-logo.png", inline_css=False, inline_js=False))
print("Wrote ByteUI/byte-installer/installer.html")

print("All UI assets successfully generated!")
