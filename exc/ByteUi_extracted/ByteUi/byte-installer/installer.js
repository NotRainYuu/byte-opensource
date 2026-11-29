function animateDecryptedText({
  element,
  text,
  speed = 50,
  sequential = true,
  characters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!@#$%^&*()_+",
  onProgress = () => {}
}) {
  return new Promise((resolve) => {
    if (!element) return resolve();
    const len = text.length;
    let revealed = new Set();

    const interval = setInterval(() => {
      if (revealed.size < len) {
        revealed.add(revealed.size);
        const scrambled = text
          .split("")
          .map((ch, idx) => {
            if (ch === " ") return " ";
            if (revealed.has(idx)) return text[idx];
            return characters[Math.floor(Math.random() * characters.length)];
          })
          .join("");

        element.textContent = scrambled;
        onProgress(revealed.size / len);
      } else {
        clearInterval(interval);
        element.textContent = text;
        onProgress(1.0);
        resolve();
      }
    }, speed);
  });
}

function sleep(ms) {
  return new Promise((res) => setTimeout(res, ms));
}

let selectedPath = "";

const $ = (sel) => document.querySelector(sel);
const stepConfig = $("#step-config");
const stepInstalling = $("#step-installing");
const inputTargetDir = $("#input-target-dir");
const btnBrowse = $("#btn-browse");
const btnInstall = $("#btn-install");
const btnCancel = $("#btn-cancel");
const decryptEl = $("#install-decrypt-text");
const progressFill = $("#install-progress-fill");
const subLogEl = $("#install-sublog");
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

function switchStep(fromEl, toEl) {
  fromEl.classList.remove("active");
  toEl.classList.add("active");
}

async function runInstallation() {
  switchStep(stepConfig, stepInstalling);
  setProgress(0.05, "Preparing installation...");

  const targetDir = inputTargetDir.value.trim();

  await animateDecryptedText({
    element: decryptEl,
    text: "Initializing Installer",
    speed: 55,
    onProgress: (p) => setProgress(0.05 + p * 0.15, "Validating installation environment...")
  });
  await sleep(300);

  await animateDecryptedText({
    element: decryptEl,
    text: "Creating Directory Tree",
    speed: 50,
    onProgress: (p) => setProgress(0.20 + p * 0.20, "Creating workspace, script, autoexc folders...")
  });

  try {
    await window.electronApi?.install({
      targetDir,
      createDesktopShortcut: true,
      createStartMenuShortcut: true
    });
  } catch (err) {
    console.warn("Backend install call:", err);
  }

  await sleep(400);

  await animateDecryptedText({
    element: decryptEl,
    text: "Deploying Byte.exe Core",
    speed: 50,
    onProgress: (p) => setProgress(0.40 + p * 0.30, "Copying executable and runtime components...")
  });
  await sleep(400);

  await animateDecryptedText({
    element: decryptEl,
    text: "Installing UI & Shortcuts",
    speed: 45,
    onProgress: (p) => setProgress(0.70 + p * 0.25, "Registering system shortcuts and shell links...")
  });
  await sleep(350);

  await animateDecryptedText({
    element: decryptEl,
    text: "Finalizing Byte Setup",
    speed: 40,
    onProgress: (p) => setProgress(0.95 + p * 0.05, "Launching Byte...")
  });
  setProgress(1.0, "Launching Byte...");
  await sleep(400);

  window.electronApi?.launchByte?.(targetDir);
  setTimeout(() => {
    window.electronApi?.close?.() || window.close();
  }, 400);
}

document.addEventListener("DOMContentLoaded", async () => {
  const defaultDir = await window.electronApi?.getDefaultDir?.() || "C:\\Users\\DG\\AppData\\Local\\Byte";
  inputTargetDir.value = defaultDir;
  selectedPath = defaultDir;

  btnBrowse?.addEventListener("click", async () => {
    const chosen = await window.electronApi?.chooseDirectory?.(inputTargetDir.value);
    if (chosen) {
      inputTargetDir.value = chosen;
      selectedPath = chosen;
    }
  });

  btnInstall?.addEventListener("click", () => {
    if (!inputTargetDir.value.trim()) {
      inputTargetDir.focus();
      return;
    }
    runInstallation();
  });

  btnCancel?.addEventListener("click", () => {
    window.electronApi?.close?.() || window.close();
  });

  $("#btn-min")?.addEventListener("click", () => window.electronApi?.minimize?.());
  $("#btn-close")?.addEventListener("click", () => window.electronApi?.close?.() || window.close());
});
