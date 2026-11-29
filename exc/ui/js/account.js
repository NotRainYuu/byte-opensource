import { $, copyText } from "./dom.js";
import { state } from "./state.js";
import { bridgePost } from "./bridge.js";
import { toast } from "./toast.js";
import { flashCopied } from "./fx.js";
import { confirmDialog } from "./dialog.js";
import { emit, on } from "./bus.js";
import { openMenu } from "./menu.js";

const WORKINK_TIMEOUT_MS = 10 * 60 * 1000;

// Same host the launcher's native code activates keys against. Answers
// /v1/license/info only for this key on this HWID; text/plain keeps the call
// a CORS "simple request" (no preflight).
const LICENSE_API = "https://byte-license.bitofbyte.workers.dev";
const LICENSE_INFO_TTL_MS = 60 * 1000;
const EXPIRING_SOON_MS = 24 * 60 * 60 * 1000;

let licenseInfo = null; // { key, at, data } from /v1/license/info
let licenseInfoBusy = false;
let licenseTicker = 0;

let revealed = false;
// Set while the user is linking Discord on projectbyte.cc: { before, deadline }.
let linkWatch = null;
const LINK_WATCH_MS = 10 * 60 * 1000;

function maskKey(k) {
  if (!k) return "not activated";
  if (k.length <= 8) return "•".repeat(k.length);
  return k.slice(0, 5) + "•".repeat(Math.max(4, k.length - 9)) + k.slice(-4);
}


// Discord profile picture when the account has one (validated natively to
// cdn.discordapp.com); the initial letter stays underneath as the fallback
// and shows again if the image fails to load.
// Account picture: the Discord profile picture when there is a real one.
// Otherwise (no Discord linked, or Discord's stock default avatar) a quiet
// skeleton silhouette; the skeleton also shows while the picture loads and
// stays if it fails. The URL is validated natively to cdn.discordapp.com.
const DISCORD_CDN = "https://cdn.discordapp.com/";
const SKELETON = '<svg class="av-skel" viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="9" r="4"/><path d="M4.5 21a7.5 7.5 0 0 1 15 0z"/></svg>';

function customPicture() {
  const url = state.discord?.avatar || "";
  return url.startsWith(DISCORD_CDN) && !url.includes("/embed/avatars/") ? url : "";
}

function paintAvatar(el) {
  if (!el) return;
  const url = customPicture();
  const img = el.querySelector("img");
  if (url && img && img.getAttribute("src") === url) return; // already showing
  el.innerHTML = SKELETON;
  el.classList.toggle("has-picture", false);
  if (!url) return;
  const pic = document.createElement("img");
  pic.alt = "";
  pic.decoding = "async";
  pic.referrerPolicy = "no-referrer";
  pic.addEventListener("load", () => el.classList.add("has-picture"), { once: true });
  pic.addEventListener("error", () => pic.remove(), { once: true });
  pic.src = url;
  el.append(pic);
}

export function renderAccount() {
  const keyEl = $("#account-key");
  if (keyEl) {
    const keyText = revealed ? (state.licenseKey || "not activated") : maskKey(state.licenseKey);
    keyEl.textContent = keyText;
    keyEl.classList.toggle("masked", !revealed);
  }
  const btnKey = $("#btn-key-reveal");
  if (btnKey) {
    btnKey.setAttribute("aria-pressed", String(revealed));
    btnKey.setAttribute("aria-label", revealed ? "Hide key" : "Show key");
  }

  const tier = state.tier || "Free";
  const acTier = $("#account-tier");
  if (acTier) acTier.textContent = tier;
  const acTierDesc = $("#account-tier-desc");
  if (acTierDesc) acTierDesc.textContent = state.authed ? `${tier} license` : "No active license";
  const acHwid = $("#account-hwid");
  if (acHwid) acHwid.textContent = state.hwid || "unbound";

  const dName = state.discord?.username || null;
  const dState = $("#account-discord");
  if (dState) {
    dState.classList.toggle("linked", !!dName);
    const span = dState.querySelector("span");
    if (span) span.textContent = dName ? `Linked as ${dName}` : "Discord not linked";
  }
  const acName = $("#account-name");
  if (acName) acName.textContent = dName || (state.authed ? "Byte Member" : "Not signed in");
  const acAv = $("#account-avatar");
  paintAvatar(acAv);
  const dLabel = $("#btn-discord-label");
  if (dLabel) dLabel.textContent = dName ? "Reconnect Discord" : "Connect Discord";

  const sbAv = $("#sidebar-avatar");
  paintAvatar(sbAv);
  const sbName = $("#sidebar-name");
  if (sbName) sbName.textContent = dName || (state.authed ? "Licensed" : "Not signed in");
  const sTier = $("#sidebar-tier");
  if (sTier) sTier.textContent = tier;
  const sbTier = $("#sb-tier");
  if (sbTier) sbTier.textContent = state.tier || "Free";

  renderLicenseTime();
}

// --- License time ("ACCOUNT TIME" on Home) -----------------------------------
// Mirrors projectbyte.cc's license card: "12d 4h left", "Lifetime", "Expired".
// The worker is the source of truth; the bridge's expires_at (filled by the
// account sync) covers the gap while offline.

function formatRemaining(ms) {
  const s = Math.floor(ms / 1000);
  const d = Math.floor(s / 86400);
  const h = Math.floor((s % 86400) / 3600);
  const m = Math.floor((s % 3600) / 60);
  if (d > 0) return `${d}d ${h}h`;
  if (h > 0) return `${h}h ${m}m`;
  if (m > 0) return `${m}m ${s % 60}s`;
  return `${s}s`;
}

function durationText(days) {
  if (days % 365 === 0) return `${days / 365} year${days === 365 ? "" : "s"}`;
  if (days % 30 === 0) return `${days / 30} month${days === 30 ? "" : "s"}`;
  if (days % 7 === 0) return `${days / 7} week${days === 7 ? "" : "s"}`;
  return `${days} day${days === 1 ? "" : "s"}`;
}

function licenseTime() {
  if (!state.authed || !state.licenseKey) return { kind: "none" };
  const info = licenseInfo?.key === state.licenseKey ? licenseInfo.data : null;
  if (info?.lifetime) return { kind: "lifetime" };
  if (info?.starts_on_activation) return { kind: "pending", days: info.duration_days };
  const expires = info ? info.expires_at : state.licenseExpires;
  if (expires) {
    const at = Date.parse(expires);
    const ms = at - Date.now();
    return ms > 0 ? { kind: "left", ms, at } : { kind: "expired", at };
  }
  // No expiry anywhere: an account sync reports lifetime keys exactly like
  // this, while a bare key can't be told apart until the worker answers.
  if (info || state.hasAccount) return { kind: "lifetime" };
  return { kind: "unknown" };
}

function renderLicenseTime() {
  const el = $("#hab-time");
  if (!el) return;
  const t = licenseTime();
  let text = "Active";
  let title = "";
  if (t.kind === "none") text = "No active key";
  else if (t.kind === "lifetime") { text = "Lifetime"; title = "Lifetime key, never expires"; }
  else if (t.kind === "pending") { text = `${durationText(t.days)}, not started`; title = "The timer starts the first time this key is activated."; }
  else if (t.kind === "left") { text = `${formatRemaining(t.ms)} left`; title = `Expires ${new Date(t.at).toLocaleString()}`; }
  else if (t.kind === "expired") { text = "Expired"; title = `Ended ${new Date(t.at).toLocaleString()}`; }
  else if (t.kind === "unknown") text = "Checking…";
  if (el.textContent !== text) el.textContent = text;
  el.title = title;
  el.classList.toggle("soon", t.kind === "left" && t.ms < EXPIRING_SOON_MS);
  el.classList.toggle("ended", t.kind === "expired" || t.kind === "none");
}

async function refreshLicenseInfo(force = false) {
  const key = state.licenseKey;
  const hwid = state.hwid;
  if (!state.authed || !key || !hwid) { licenseInfo = null; renderLicenseTime(); return; }
  const fresh = licenseInfo?.key === key && Date.now() - licenseInfo.at < LICENSE_INFO_TTL_MS;
  if ((fresh && !force) || licenseInfoBusy) return;
  licenseInfoBusy = true;
  try {
    const r = await fetch(`${LICENSE_API}/v1/license/info`, {
      method: "POST",
      headers: { "content-type": "text/plain" },
      body: JSON.stringify({ key, hwid_hash: hwid }),
      cache: "no-store"
    });
    const d = await r.json();
    licenseInfo = { key, at: Date.now(), data: d?.status === "ok" ? d : null };
  } catch {
    // Offline or blocked: keep the previous answer and the bridge fallback.
  } finally {
    licenseInfoBusy = false;
  }
  renderLicenseTime();
}

function applyAuthState(s) {
  state.authed = !!s.authed;
  state.tier = s.tier || null;
  state.hwid = s.hwid || null;
  state.discord = s.discord || null;
  state.licenseKey = s.license_key || null;
  state.licenseExpires = s.expires_at || null;
  state.licenseStatus = s.license_status || null;
  state.hasAccount = !!s.account;
  state.accountName = s.account?.username || null;
  state.subscriptionLabel = s.subscription_label || null;
  // The kill-switch rides on every /auth/state response. Flip the overlay
  // based on whatever the server last reported; "up" (or missing) hides it,
  // anything else blocks the entire UI with the admin's message.
  applyServiceState(s.service);
}

/* Full-screen overlay that lands above the gate AND the app. Shown whenever
   the server says Byte is anything but 'up'. The launcher's native code polls
   /v1/service/status every 30s even without an account, and bundles the state
   into /auth/state, so a flip in the admin dashboard propagates automatically. */
function applyServiceState(svc) {
  const el = document.getElementById("service-overlay");
  if (!el) return;
  const status = svc?.status || "up";
  const message = svc?.message || "";
  state.serviceStatus = status;
  state.serviceMessage = message;
  const down = status !== "up";
  el.hidden = !down;
  if (down) {
    const sub = document.getElementById("service-overlay-message");
    if (sub) {
      sub.textContent = message && message.trim().length > 0
        ? message
        : "We're performing maintenance. Byte will come back automatically once it's back online.";
    }
    document.documentElement.classList.add("service-down");
  } else {
    document.documentElement.classList.remove("service-down");
  }
}

// No polling of its own: the app's 30s auth poll emits "auth", and coming back
// to the window (from the browser) asks the host for a fresh account sync.
function checkDiscordLinked() {
  if (!linkWatch) return;
  if (Date.now() > linkWatch.deadline) { linkWatch = null; return; }
  const id = state.discord?.id || null;
  if (!id || id === linkWatch.before) return;
  linkWatch = null;
  toast(`Discord linked as ${state.discord.username}.`, "ok", 4000);
}

async function syncOnReturn() {
  if (!linkWatch || document.hidden) return;
  const s = await bridgePost("/auth/sync");
  if (!s || typeof s.authed !== "boolean") return;
  applyAuthState(s);
  emit("auth"); // renders, then checkDiscordLinked()
}

export async function signOut() {
    const ok = await confirmDialog({
      title: "Sign out of Byte?",
      message: "You will need to sign in again to use Byte on this PC.",
      confirmLabel: "Sign out",
      danger: true,
      iconName: "logout"
    });
    if (!ok) return;
    await bridgePost("/auth/signout");
    state.authed = false;
    state.licenseKey = null;
    state.licenseExpires = null;
    state.tier = null;
    state.discord = null;
    state.hasAccount = false;
    state.accountName = null;
    state.subscriptionLabel = null;
    licenseInfo = null;
    revealed = false;
    linkWatch = null;
    renderAccount();
    emit("signed-out");
}

// Account menu (the avatar in the title bar): who is signed in, Discord,
// sign out. Linking Discord happens on the account page at projectbyte.cc,
// which links it to the account itself; the launcher's regular account sync
// then brings it in, and watchDiscordLink() confirms it here.
const ACCOUNT_PAGE = "https://projectbyte.cc/account";

async function linkDiscord() {
  const r = await bridgePost("/open-url", { url: ACCOUNT_PAGE });
  if (!r?.ok) { toast("Could not open the browser.", "err"); return; }
  if (!state.hasAccount) {
    // A key-only session has no account for the website's link to land on.
    toast("Link Discord to your Byte account on projectbyte.cc, then sign in to Byte with that account.", "info", 8000);
    return;
  }
  toast("Sign in on projectbyte.cc and choose Link Discord. Byte picks it up when you come back.", "info", 6000);
  linkWatch = { before: state.discord?.id || null, deadline: Date.now() + LINK_WATCH_MS };
}

export function openAccountMenu(anchor, { focusFirst = false } = {}) {
  const linked = Boolean(state.discord?.id);
  const name = state.accountName || state.discord?.username || "Licensed key";
  const tier = state.subscriptionLabel || state.tier;
  const sub = [tier, linked ? "Discord linked" : "Discord not linked"].filter(Boolean).join(" · ");
  const avatar = anchor.querySelector(".avatar")?.outerHTML || "";
  const r = anchor.getBoundingClientRect();
  openMenu(r.right, r.bottom + 6, [
    { header: { title: name, sub, avatar } },
    "sep",
    linked
      ? { label: `Discord: ${state.discord.username}`, icon: "discord", disabled: true }
      : { label: "Link Discord", icon: "discord", run: linkDiscord },
    "sep",
    { label: "Sign out", icon: "logout", danger: true, run: signOut },
  ], { focusFirst });
}

export function initAccount() {
  $("#btn-key-reveal")?.addEventListener("click", () => {
    revealed = !revealed;
    renderAccount();
  });

  $("#btn-copy-key")?.addEventListener("click", async (e) => {
    const btn = e.currentTarget;
    if (!state.licenseKey) { toast("No key to copy.", "warn"); return; }
    if (await copyText(state.licenseKey)) { flashCopied(btn); toast("License key copied.", "ok", 1800); }
    else toast("Clipboard access denied.", "err");
  });

  $("#btn-copy-hwid")?.addEventListener("click", async (e) => {
    const btn = e.currentTarget;
    if (!state.hwid) { toast("No hardware ID bound yet.", "warn"); return; }
    if (await copyText(state.hwid)) { flashCopied(btn); toast("Hardware ID copied.", "ok", 1800); }
    else toast("Clipboard access denied.", "err");
  });



  on("auth", () => { renderAccount(); refreshLicenseInfo(); checkDiscordLinked(); });
  window.addEventListener("focus", syncOnReturn);
  document.addEventListener("visibilitychange", syncOnReturn);
  renderAccount();
  refreshLicenseInfo(true);

  // Countdown: re-render every second (cheap, text only changes when it
  // should) and re-ask the worker at most once a minute via the auth poll.
  clearInterval(licenseTicker);
  licenseTicker = setInterval(renderLicenseTime, 1000);
}

export { applyAuthState };
