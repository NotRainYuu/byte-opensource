import { $, sleep, isTyping } from "./js/dom.js";
import { state } from "./js/state.js";
import { bridgeProbe, bridgeWindow, isStandalone } from "./js/bridge.js";
import { on } from "./js/bus.js";
import { initFx, setWindowActive } from "./js/fx.js";
import { initTooltips, hideTooltip } from "./js/tooltip.js";
import { toast } from "./js/toast.js";
import { isOverlayOpen } from "./js/dialog.js";
import { isMenuOpen } from "./js/menu.js";
import { initConsole, clearConsole, focusConsoleSearch, log } from "./js/console.js";
import { initEditor, newTab, closeTab, cycleTab, openFileDialog, saveActive, currentScript, renameActiveTab, flushPersist, pasteFromClipboard, clearEditor, toggleExplorer } from "./js/editor.js";
import { initLibrary, focusLibrarySearch } from "./js/library.js";
import { initNav, goToPage, toggleConsole, PAGE_IDS } from "./js/nav.js";
import { initActions, runScript, inject, launchSupportedRoblox } from "./js/actions.js";
import { initLicense, checkAuth, checkAuthSteady, showLicenseGate, hideLicenseGate, isGateOpen } from "./js/license.js";
import { initAccount, renderAccount } from "./js/account.js";
import { initVersions } from "./js/versions.js";
import { initMenuBar } from "./js/menubar.js";
import { initHomeAndExplorer } from "./js/home.js";
import { initSettings, loadSettings, applyLocalPrefs } from "./js/settings.js";
import { initUpdate, checkUpdate } from "./js/update.js";
import { initPalette, openPalette, isPaletteOpen } from "./js/palette.js";
import { openShortcuts } from "./js/shortcuts.js";
import { pollStatus, startPolling } from "./js/status.js";
import { store } from "./js/store.js";
import { initCtxMenu } from "./js/ctxmenu.js";
import { initAccounts } from "./js/accounts.js";
import { initAi } from "./js/ai.js";
import { bridgeGet, bridgePost } from "./js/bridge.js";
import { confirmDialog } from "./js/dialog.js";
import { startSetup } from "./js/setup.js";
import { initTheme } from "./js/theme.js";
import { initSound } from "./js/sound.js";
import { initAppearance } from "./js/appearance.js";
import { initDashboard } from "./js/dashboard.js";
import { playWelcome, openWelcome } from "./js/welcome.js";
import { initSmooth } from "./js/smooth.js";
import { initCustomStyle } from "./js/customstyle.js";
import { initClients } from "./js/clients.js";
import { initDataBackground } from "./js/databg.js";

initDataBackground();

function welcomeName() {
  return document.querySelector("#sidebar-identity .name")?.textContent || "";
}

const html = document.documentElement;
const UPDATE_INTERVAL_MS = 30 * 60 * 1000;

applyLocalPrefs();
initTheme();

function safe(name, fn) {
  try { fn(); } catch (e) { console.error(`[byte] ${name} failed to init`, e); }
}

function applyWindowState(s) {
  if (!s || typeof s !== "object") return;
  if ("maximized" in s) {
    html.classList.toggle("is-max", !!s.maximized);
    const b = $("#win-max");
    const label = s.maximized ? "Restore" : "Maximize";
    b.setAttribute("aria-label", label);
  }
  if ("active" in s) setWindowActive(!!s.active);
}

function initWindow() {
  $("#win-min").addEventListener("click", () => bridgeWindow("min"));
  $("#win-max").addEventListener("click", () => bridgeWindow("max"));
  $("#win-close").addEventListener("click", () => { flushPersist(); bridgeWindow("close"); });

  window.chrome?.webview?.addEventListener?.("message", (e) => {
    if (e.data && e.data.type === "window") applyWindowState(e.data);
  });
  bridgeProbe("/window/state").then(applyWindowState);
}

function onKey(e) {
  if (e.defaultPrevented || e.isComposing) return;
  if (state.gateOpen || isPaletteOpen() || isOverlayOpen() || isMenuOpen()) return;

  const mod = e.ctrlKey || e.metaKey;
  const key = e.key.length === 1 ? e.key.toLowerCase() : e.key;
  const inMonaco = !!e.target.closest?.(".monaco-editor");
  const typing = isTyping(e.target);
  const onExec = state.page === "execution";
  let handled = true;

  if (mod && !e.altKey && key === "k" && !inMonaco) openPalette();
  else if (mod && !e.altKey && key === "p") openPalette();
  else if (mod && key === "Enter") {
    if (e.shiftKey) inject();
    else { if (!onExec) goToPage("execution"); runScript(currentScript(), { button: $("#btn-execute") }); }
  }
  else if (mod && !e.shiftKey && !e.altKey && key >= "1" && key <= "4") goToPage(PAGE_IDS[+key - 1]);
  else if (mod && !e.shiftKey && !e.altKey && key === "5") goToPage("settings");
  else if (mod && !e.shiftKey && !e.altKey && key === "6") goToPage("dashboard");
  else if (mod && (key === "`" || key === "~")) toggleConsole();
  else if (mod && e.shiftKey && key === "b") { if (!onExec) goToPage("execution"); toggleExplorer(); }
  else if (mod && !e.shiftKey && key === "t") { if (!onExec) goToPage("execution"); newTab(); }
  else if (mod && !e.shiftKey && key === "w" && onExec) closeTab();
  else if (mod && key === "Tab" && onExec) cycleTab(e.shiftKey ? -1 : 1);
  else if (mod && !e.shiftKey && key === "o") { if (!onExec) goToPage("execution"); openFileDialog(); }
  else if (mod && !e.shiftKey && key === "s" && onExec) saveActive();
  else if (mod && !e.shiftKey && key === "l" && !inMonaco) clearConsole();
  else if (mod && !e.shiftKey && key === "f" && !inMonaco && state.page === "library") focusLibrarySearch();
  else if (mod && !e.shiftKey && key === "f" && !inMonaco && state.page === "console") focusConsoleSearch();
  else if (!mod && key === "F2" && onExec && !typing) renameActiveTab();
  else if (!mod && !e.altKey && e.key === "?" && !typing) openShortcuts();
  else if (!mod && !e.altKey && e.key === "/" && !typing && state.page === "library") focusLibrarySearch();
  else if (e.key === "F5" || (mod && key === "r")) {  }
  else handled = false;

  if (handled) {
    e.preventDefault();
    e.stopPropagation();
    hideTooltip();
  }
}

function hideBoot() {
  const b = $("#app-boot");
  if (!b || b.classList.contains("hide")) return;
  b.classList.add("hide");
  setTimeout(() => b.remove(), 250);
}

function revealApp() {
  html.classList.add("app-enter");
  html.classList.remove("cover-on");
  setTimeout(() => html.classList.remove("app-enter"), 300);
}

async function boot() {
  html.classList.add("cover-on");
  // The welcome is the boot screen: it opens now and greets once the
  // license check answers, so the app is never seen before it.
  const welcome = openWelcome();

  // Safety watchdog: if a network call hangs, leave the splash for the license
  // gate in a "checking" state. Never reveal the app before the verdict.
  let watchdogFired = false;
  const watchdog = setTimeout(() => {
    watchdogFired = true;
    console.warn("[byte] Boot watchdog timer triggered - waiting on license check");
    hideBoot();
    showLicenseGate("Checking your license...");
    welcome.dismiss();
  }, 20000); // only a real hang: the first check waits on the license server,
              // which can take several seconds; the welcome stays up meanwhile


  try {
    const [, auth] = await Promise.all([
      pollStatus().then(() => startPolling()).catch((e) => { console.warn("[byte] pollStatus error:", e); }),
      checkAuthSteady().catch(() => ({ offline: true, authed: false })),
      loadSettings().catch(() => false),
    ]);

    clearTimeout(watchdog);

    hideBoot();

    if (auth && auth.offline) {
      showLicenseGate("Bridge offline. Make sure Byte is running.", "err", { retry: true });
      welcome.dismiss();
    } else if (!auth || !auth.authed) {
      showLicenseGate();
      welcome.dismiss();
    } else {
      if (isGateOpen()) await hideLicenseGate();
      renderAccount();
      revealApp();
      await welcome.greet(welcomeName());
    }
  } catch (bootErr) {
    clearTimeout(watchdog);
    console.error("[byte] Boot error caught:", bootErr);
    hideBoot();
    showLicenseGate("Byte hit an error while starting. Try again.", "err");
    welcome.dismiss();
  }

  if (state.settings.autoUpdate) checkUpdate(false);
  setInterval(() => { if (state.settings.autoUpdate) checkUpdate(false); }, UPDATE_INTERVAL_MS);

  // Re-poll /auth/state every 30s so an admin kill-switch flip and a key
  // expiring mid-session both propagate without a restart. checkAuth() is
  // cheap and the native side already debounces its own backend sync.
  // A key that stops being active mid-session brings the gate back; the native
  // host has already stopped serving Roblox routes by then.
  const recheckAuth = async () => {
    const a = await checkAuth();
    if (a && !a.offline && !a.authed && !isGateOpen()) showLicenseGate("Your license is no longer active.", "err");
  };
  setInterval(recheckAuth, 30 * 1000);
  document.addEventListener("visibilitychange", () => { if (!document.hidden) recheckAuth(); });
  on("license-required", () => { if (!isGateOpen()) showLicenseGate("Your license is no longer active.", "err"); });

  // Non-blocking: compare installed Roblox hashes to the supported one and
  // nudge the user when they're outdated. Runs after reveal so it never
  // delays startup.
  checkRobloxVersion().catch(() => {});
}

/* -------------------------------------------- Roblox client version check */
// On boot, nudge the user when Roblox is on the wrong version. Three paths:
//   1. Supported client isn't installed → offer download (or auto-download if
//      "Force Roblox update" is on).
//   2. Supported is installed, but a running Roblox is on a different version
//      → warn and offer to close & relaunch the supported one.
//   3. Otherwise do nothing.
async function checkRobloxVersion() {
  if (isStandalone) return;
  const [v, s] = await Promise.all([bridgeGet("/versions"), bridgeGet("/status")]);
  if (!v?.ok || !v.supportedHash) return;
  const supported = v.supportedHash;

  const installedEntries = (v.versions || []).filter((e) => e.installed);
  const installed = installedEntries.map((e) => e.hash);
  const hasSupported = installed.includes(supported);
  // Roblox's live client is newer than what Byte supports yet, not "outdated".
  const liveHash = v.liveHash || null;
  const robloxAhead = !!liveHash && liveHash !== supported;
  const outdatedInstalled = installed.filter((h) => h !== supported && h !== liveHash);

  // Does the supported client have Byte's files in place? "needsSetup" is
  // true when the version folder is there but RobloxPlayerBeta.dll is still
  // stock-sized or Module.dll is missing — the native /versions endpoint
  // computes this for us.
  const supportedEntry = installedEntries.find((e) => e.hash === supported);
  const supportedNeedsSetup = !!supportedEntry?.needsSetup;

  const runningHashes = (s?.robloxHashes || []).filter(Boolean);
  const runningSupported = runningHashes.length > 0 && runningHashes.every((h) => h === supported);
  const runningOutdated  = runningHashes.length > 0 && !runningSupported;

  const openInstaller = async () => {
    const r = await bridgePost("/download-version", { hash: supported });
    if (r?.ok) {
      toast("Roblox installer opened in your browser.", "ok", 3000);
      log(`Downloading Roblox ${supported}`, "info");
    } else {
      toast(`Could not open installer: ${r?.error || "unknown"}`, "err", 3500);
    }
  };

  const closeRunningRoblox = async () => {
    const r = await bridgePost("/kill-roblox");
    if (!r?.ok) toast("Could not close Roblox.", "err");
    return !!r?.ok;
  };

  const launchSupported = async () => {
    const r = await bridgePost("/launch-roblox", { hash: supported });
    if (r?.ok) {
      toast("Launching supported Roblox…", "info", 2500);
      log(`Launched supported Roblox ${supported}`, "info");
    } else {
      toast(`Launch failed: ${r?.error || "unable to launch"}`, "err", 3500);
    }
    return !!r?.ok;
  };

  const runSetup = async () => {
    // If Roblox is running on *any* hash, close it first — the version
    // folder's RobloxPlayerBeta.dll is locked while it's loaded.
    if (runningHashes.length > 0) {
      await closeRunningRoblox();
    }
    const r = await startSetup(supported);
    if (r.ok) {
      log(`Roblox ${supported} is now set up for Byte.`, "ok");
    }
    return r;
  };

  // Case A: supported client is installed but missing Byte's files (stock
  // RobloxPlayerBeta.dll, or no Module.dll). Highest priority — this is the
  // "just installed Roblox, now set it up" path.
  if (hasSupported && supportedNeedsSetup) {
    log(`Roblox ${supported} is installed but needs Byte setup (patched DLL + Module.dll).`, "warn");
    if (state.settings.forceUpdate) {
      log(`Force Roblox update is on — running auto-setup immediately.`, "info");
      await runSetup();
      return;
    }
    const choice = await confirmDialog({
      title: "Finish Roblox setup for Byte?",
      message: `Byte is built for \`${supported}\` and the client is installed, but the Byte files aren't in place yet. I'll download the patched RobloxPlayerBeta.dll (~27 MB) and copy Byte's module into your Roblox install so Byte can attach.`,
      confirmLabel: "Set up now",
      cancelLabel: "Skip",
      iconName: "download",
    });
    if (choice === true) await runSetup();
    return;
  }

  if (robloxAhead) {
    log(`Roblox released ${liveHash}; Byte supports ${supported} until the next Byte update.`, "warn");
  }

  // Force Update on: for the remaining outdated cases, skip every dialog
  // and immediately open the installer URL in the browser.
  if (state.settings.forceUpdate && (!hasSupported || runningOutdated)) {
    log(`Force Roblox update is on — opening installer for ${supported} immediately.`, "warn");
    toast("Downloading supported Roblox…", "info", 2500);
    openInstaller();
    return;
  }

  // Case 1: supported client not installed anywhere.
  if (!hasSupported) {
    log(`Supported Roblox is ${supported}; you don't have it installed.`, "warn");
    const choice = await confirmDialog({
      title: "Download the latest Roblox?",
      message: robloxAhead
        ? `Roblox just updated to \`${liveHash}\`, but Byte supports \`${supported}\` until its next update. Download \`${supported}\` so Byte can attach?`
        : `Byte is built for \`${supported}\`. Your installed Roblox client is older — scripts won't run on it. Open Roblox's installer now?`,
      confirmLabel: "Download",
      cancelLabel: "Skip",
      iconName: "download",
    });
    if (choice === true) openInstaller();
    return;
  }

  // Case 2: supported installed, but a running Roblox process is a different version.
  if (runningOutdated) {
    const wrong = runningHashes.filter((h) => h !== supported).join(", ");
    log(`Roblox is running on ${wrong}; Byte needs ${supported}.`, "warn");
    const choice = await confirmDialog({
      title: "You're running the wrong Roblox",
      message: `Byte is built for \`${supported}\`, but Roblox is open on \`${wrong}\`. Scripts won't run until you launch the supported client. I can close your current Roblox and launch the right one for you — or download a fresh installer if you'd rather reinstall.`,
      confirmLabel: "Switch Roblox",
      altLabel: "Download fresh",
      cancelLabel: "Skip",
      iconName: "warn",
    });
    if (choice === true) {
      await closeRunningRoblox();
      await launchSupported();
    } else if (choice === "alt") {
      openInstaller();
    }
    return;
  }

  // Case 3: supported client installed and nothing wrong is running. Old
  // client folders left on disk are harmless (Byte launches the supported
  // one by hash), so just note them instead of prompting every boot.
  if (outdatedInstalled.length > 0) {
    log(`Old Roblox client(s) on disk: ${outdatedInstalled.join(", ")}. Byte launches ${supported}.`, "info");
  }
}

safe("fx", initFx);
safe("sound", initSound);
safe("tooltips", initTooltips);
safe("ctxmenu", initCtxMenu);
safe("console", initConsole);
safe("editor", initEditor);
safe("nav", initNav);
safe("actions", initActions);
safe("library", initLibrary);
safe("versions", initVersions);
safe("menubar", initMenuBar);
safe("home", initHomeAndExplorer);
safe("account", initAccount);
safe("accounts-page", initAccounts);
safe("ai-page", initAi);
safe("license", initLicense);
safe("settings", initSettings);
safe("appearance", initAppearance);
safe("dashboard", initDashboard);
safe("smooth", initSmooth);
safe("customstyle", initCustomStyle);
safe("clients", initClients);
safe("update", initUpdate);
safe("palette", initPalette);
safe("window", initWindow);

$("#btn-execute")?.addEventListener("click", (e) => runScript(currentScript(), { button: e.currentTarget }));
$("#btn-inject")?.addEventListener("click", () => inject());
$("#btn-clipboard")?.addEventListener("click", pasteFromClipboard);
$("#btn-clear")?.addEventListener("click", clearEditor);
$("#btn-mini-expand")?.addEventListener("click", () => goToPage("console"));
$("#ws-launch")?.addEventListener("click", (e) => launchSupportedRoblox(e.currentTarget));
$("#sb-shortcuts")?.addEventListener("click", openShortcuts);
window.addEventListener("keydown", onKey, true);

on("app-reveal", async () => { revealApp(); await playWelcome(welcomeName()); });

window.addEventListener("error", (e) => {
  const where = e.filename ? ` @ ${String(e.filename).split("/").pop()}:${e.lineno}:${e.colno}` : "";
  log(`UI error: ${e.message}${where}`, "err");
  if (e.error?.stack) console.error("[byte] UI error", e.error.stack);
});
window.addEventListener("unhandledrejection", (e) => {
  const r = e.reason;
  const stack = r?.stack ? ` | ${String(r.stack).split("\n").slice(0, 3).join(" <- ")}` : "";
  log(`UI error: ${r?.message || r}${stack}`, "err");
  if (r?.stack) console.error("[byte] UI rejection", r.stack);
});

boot().catch((e) => {
  console.error("[byte] boot failed", e);
  hideBoot();
  showLicenseGate("Something went wrong while starting. Restart Byte.", "err");
});
