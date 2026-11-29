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

let selectedPath = "C:\\Users\\DG\\AppData\\Local\\Byte";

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