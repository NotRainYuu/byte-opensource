/* Accounts page: a full account manager over the native /accounts/* routes.
   The cookie never crosses this boundary: it is DPAPI-encrypted in the
   launcher's data dir. The UI only sees {id, userId, username, displayName,
   avatarUrl, note, running, pid}. Favourites, launch history and saved
   places are UI preferences and live in localStorage. */

import { $, $$, escapeHtml } from "./dom.js";
import { bridgeGet, bridgePost } from "./bridge.js";
import { toast } from "./toast.js";
import { confirmDialog, formDialog } from "./dialog.js";
import { store } from "./store.js";
import { initSeg } from "./seg.js";
import { play } from "./sound.js";

const PLACE_RE = /roblox\.com\/(?:[a-z]{2}\/)?(?:games|game-pass|share)\/(\d+)/i;
const BARE_ID_RE = /^\d{3,}$/;
// A real .ROBLOSECURITY value starts with Roblox's warning banner.
const COOKIE_RE = /^_\|WARNING:-DO-NOT-SHARE-THIS\./;

const state = {
  rows: [],
  selected: new Set(),
  multi: false,
  query: "",
  sort: store.get("acc.sort", "fav"),
  pollTimer: 0,
};

const prefs = {
  favs: () => new Set(store.get("acc.favs", [])),
  setFavs: (s) => store.set("acc.favs", [...s]),
  launched: () => store.get("acc.launched", {}),
  markLaunched: (ids) => {
    const m = store.get("acc.launched", {});
    const now = Date.now();
    for (const id of ids) m[id] = now;
    store.set("acc.launched", m);
  },
  places: () => store.get("acc.places", []),
  setPlaces: (p) => store.set("acc.places", p.slice(0, 12)),
};

function parsePlace(input) {
  const s = (input || "").trim();
  if (!s) return 0;
  const m = s.match(PLACE_RE);
  if (m) return Number(m[1]);
  if (BARE_ID_RE.test(s)) return Number(s);
  return 0;
}

// Accepts the bare value or a pasted ".ROBLOSECURITY=..." / quoted form.
function cleanCookie(raw) {
  let v = (raw || "").trim().replace(/^\.ROBLOSECURITY\s*=\s*/i, "").replace(/^["']|["';]$/g, "").trim();
  return v;
}

function ago(ts) {
  if (!ts) return "Never launched";
  const s = Math.round((Date.now() - ts) / 1000);
  if (s < 60) return "Launched just now";
  const m = Math.round(s / 60);
  if (m < 60) return `Launched ${m}m ago`;
  const h = Math.round(m / 60);
  if (h < 48) return `Launched ${h}h ago`;
  return `Launched ${Math.round(h / 24)}d ago`;
}

function visibleRows() {
  const favs = prefs.favs();
  const launched = prefs.launched();
  const q = state.query.toLowerCase();
  const rows = state.rows.filter((a) => !q ||
    [a.displayName, a.username, String(a.userId), a.note].some((v) => String(v || "").toLowerCase().includes(q)));
  const name = (a) => (a.displayName || a.username || "").toLowerCase();
  rows.sort((a, b) => {
    if (state.sort === "recent") return (launched[b.id] || 0) - (launched[a.id] || 0) || name(a).localeCompare(name(b));
    if (state.sort === "name") return name(a).localeCompare(name(b));
    return (favs.has(b.id) - favs.has(a.id)) || (b.running - a.running) || name(a).localeCompare(name(b));
  });
  return rows;
}

function avatar(a) {
  if (a.avatarUrl && /^https:\/\//.test(a.avatarUrl)) {
    return `<img class="acc-avatar" src="${escapeHtml(a.avatarUrl)}" alt="" referrerpolicy="no-referrer" />`;
  }
  return `<span class="acc-avatar fallback">${escapeHtml((a.displayName || a.username || "?")[0].toUpperCase())}</span>`;
}

function cardHtml(a, favs, launched) {
  const fav = favs.has(a.id);
  const sel = state.selected.has(a.id);
  const running = !!a.running;
  return `
    <div class="acc-card${sel ? " selected" : ""}${running ? " running" : ""}" data-id="${escapeHtml(a.id)}">
      <label class="acc-sel"><input type="checkbox" ${sel ? "checked" : ""} data-id="${escapeHtml(a.id)}" aria-label="Select ${escapeHtml(a.displayName || a.username)}" /></label>
      <button class="acc-fav${fav ? " on" : ""}" data-act="fav" data-id="${escapeHtml(a.id)}" aria-pressed="${fav}" title="${fav ? "Unpin" : "Pin to top"}">
        <svg class="ic" viewBox="0 0 16 16"><path d="M8 1.8l1.9 3.9 4.3.6-3.1 3 .7 4.3L8 11.6l-3.8 2 .7-4.3-3.1-3 4.3-.6z"/></svg>
      </button>
      <div class="acc-top">
        <span class="acc-av-wrap">${avatar(a)}<span class="acc-dot" title="${running ? "Running" : "Not running"}"></span></span>
        <div class="acc-who">
          <div class="acc-name">${escapeHtml(a.displayName || a.username || "?")}</div>
          <div class="acc-user">@${escapeHtml(a.username || "?")}</div>
        </div>
      </div>
      <div class="acc-facts">
        <span class="acc-pill${running ? " ok" : ""}">${running ? `Running${a.pid ? `, PID ${escapeHtml(String(a.pid))}` : ""}` : "Ready"}</span>
        <button class="acc-chip" data-act="copy" data-copy="${escapeHtml(String(a.userId))}" title="Copy user ID">ID ${escapeHtml(String(a.userId))}</button>
        <span class="acc-when">${ago(launched[a.id])}</span>
      </div>
      <button class="acc-note${a.note ? "" : " empty"}" data-act="note" data-id="${escapeHtml(a.id)}" title="Edit note">${a.note ? escapeHtml(a.note) : "Add a note"}</button>
      <div class="acc-actions">
        <button class="btn primary sm" data-act="launch" data-id="${escapeHtml(a.id)}"><svg class="ic"><use href="#i-play"/></svg><span class="btn-label">Launch</span></button>
        <button class="icon-btn" data-act="profile" data-uid="${escapeHtml(String(a.userId))}" data-tip="Open Roblox profile" aria-label="Open Roblox profile"><svg class="ic"><use href="#i-external"/></svg></button>
        <button class="icon-btn danger" data-act="remove" data-id="${escapeHtml(a.id)}" data-tip="Remove account" aria-label="Remove account"><svg class="ic"><use href="#i-trash"/></svg></button>
      </div>
    </div>`;
}

function render() {
  const list = $("#accounts-list");
  const empty = $("#accounts-empty");
  const rows = visibleRows();
  const favs = prefs.favs();
  const launched = prefs.launched();
  const html = rows.map((a) => cardHtml(a, favs, launched)).join("");
  if (list.dataset.html !== html) { list.innerHTML = html; list.dataset.html = html; }
  const none = state.rows.length === 0;
  empty.hidden = rows.length > 0;
  $("#acc-empty-title").textContent = none ? "No accounts yet" : "No matches";
  $("#acc-empty-text").textContent = none
    ? "Add a Roblox account with its .ROBLOSECURITY cookie. It is encrypted on this PC and never leaves it."
    : "Nothing matches your search.";
  $("#btn-acc-add-empty").hidden = !none;
  const running = state.rows.filter((a) => a.running).length;
  $("#acc-sub").textContent = none
    ? "Your Roblox accounts, ready to launch alone or together."
    : `${state.rows.length} account${state.rows.length === 1 ? "" : "s"}${running ? `, ${running} running` : ""}.`;
  updateSelection();
}

function updateSelection() {
  for (const id of [...state.selected]) if (!state.rows.some((a) => a.id === id)) state.selected.delete(id);
  const btn = $("#btn-acc-launch-selected");
  if (btn) {
    btn.disabled = state.selected.size === 0;
    btn.querySelector(".btn-label").textContent = state.selected.size ? `Launch ${state.selected.size}` : "Launch selected";
  }
  const all = $("#acc-all");
  if (all) {
    const vis = visibleRows();
    const n = vis.filter((a) => state.selected.has(a.id)).length;
    all.checked = vis.length > 0 && n === vis.length;
    all.indeterminate = n > 0 && n < vis.length;
  }
}

function syncMultiSwitch() {
  const sw = $("#switch-multi");
  if (!sw) return;
  sw.classList.toggle("on", state.multi);
  sw.setAttribute("aria-checked", String(state.multi));
}

function renderPlaces() {
  const host = $("#acc-presets");
  if (!host) return;
  const cur = parsePlace($("#acc-place")?.value);
  host.innerHTML = prefs.places().map((p) => `
    <span class="acc-preset${p.id === cur ? " on" : ""}">
      <button type="button" data-place="${escapeHtml(String(p.id))}">${escapeHtml(p.name)}</button>
      <button type="button" class="x" data-unplace="${escapeHtml(String(p.id))}" aria-label="Forget ${escapeHtml(p.name)}">×</button>
    </span>`).join("");
}

function syncDelayLabel() {
  const r = $("#acc-delay");
  if (!r) return;
  const v = Number(r.value);
  r.style.setProperty("--p", `${((v - 200) / (8000 - 200)) * 100}%`);
  $("#acc-delay-val").textContent = `${(v / 1000).toFixed(1)} s`;
}

async function refresh() {
  const r = await bridgeGet("/accounts/list");
  if (!r || !r.ok) return;
  state.rows = r.accounts || [];
  state.multi = !!r.multiInstance;
  syncMultiSwitch();
  render();
}

async function doAdd() {
  const v = await formDialog({
    title: "Add a Roblox account",
    message: "Paste the account's .ROBLOSECURITY cookie. Byte encrypts it on this PC; it is never uploaded.",
    iconName: "user",
    confirmLabel: "Add account",
    fields: [
      {
        name: "cookie", label: "Cookie", type: "secret", mono: true, required: true,
        placeholder: "_|WARNING:-DO-NOT-SHARE-THIS...",
        hint: "Browser: F12, Application, Cookies, roblox.com, .ROBLOSECURITY, Value.",
        validate: (v) => COOKIE_RE.test(cleanCookie(v)) ? null : "That isn't a .ROBLOSECURITY value. It starts with _|WARNING:-DO-NOT-SHARE-THIS.",
      },
      { name: "note", label: "Note (optional)", placeholder: "Main, alt, trading..." },
    ],
  });
  if (!v) return;
  const btn = $("#btn-acc-add");
  btn.disabled = true;
  const r = await bridgePost("/accounts/add", { cookie: cleanCookie(v.cookie), note: v.note || "" }, { timeout: 25000 });
  btn.disabled = false;
  if (!r?.ok) {
    const why = r?.error === "invalid_cookie" ? "Roblox rejected that cookie. It may be expired or logged out." : r?.error || "unknown error";
    toast(`Could not add the account. ${why}`, "err", 4200);
    return;
  }
  toast(r.replaced ? "Account updated." : "Account added.", "ok");
  refresh();
}

async function doLaunch(ids) {
  if (!ids.length) return;
  const placeId = parsePlace($("#acc-place")?.value);
  const delayMs = Math.max(200, Number($("#acc-delay")?.value) || 1200);
  if (ids.length > 1 && !state.multi) {
    const r = await bridgePost("/accounts/multi-instance", { enabled: true });
    if (r?.ok) { state.multi = !!r.enabled; syncMultiSwitch(); }
  }
  for (const id of ids) $(`.acc-card[data-id="${CSS.escape(id)}"]`)?.classList.add("launching");
  toast(`Launching ${ids.length} account${ids.length === 1 ? "" : "s"}${placeId ? " into the place" : ""}.`, "info");
  const r = await bridgePost("/accounts/launch", { ids: ids.join(","), placeId, jobId: "", delayMs }, { timeout: 60000 + delayMs * ids.length });
  for (const id of ids) $(`.acc-card[data-id="${CSS.escape(id)}"]`)?.classList.remove("launching");
  if (!r?.ok) { toast("Launch failed.", "err"); return; }
  const ok = (r.results || []).filter((x) => x.ok);
  const bad = (r.results || []).filter((x) => !x.ok);
  prefs.markLaunched(ok.map((x) => x.id).filter(Boolean).length ? ok.map((x) => x.id) : ids);
  toast(`Launched ${ok.length} of ${ids.length}.${bad.length ? ` ${bad.length} failed.` : ""}`, bad.length ? "warn" : "ok");
  refresh();
}

async function doRemove(id) {
  const row = state.rows.find((a) => a.id === id);
  if (!row) return;
  const ok = await confirmDialog({
    title: `Remove ${row.displayName || row.username}?`,
    message: "Its cookie is deleted from this PC. You can add it again later.",
    confirmLabel: "Remove",
    danger: true,
  });
  if (!ok) return;
  const r = await bridgePost("/accounts/remove", { id });
  if (!r?.ok) { toast("Remove failed.", "err"); return; }
  state.selected.delete(id);
  const favs = prefs.favs(); favs.delete(id); prefs.setFavs(favs);
  refresh();
}

async function doNote(id) {
  const row = state.rows.find((a) => a.id === id);
  if (!row) return;
  const v = await formDialog({
    title: `Note for ${row.displayName || row.username}`,
    iconName: "edit",
    fields: [{ name: "note", label: "Note", value: row.note || "", placeholder: "Main, alt, trading..." }],
  });
  if (!v) return;
  const r = await bridgePost("/accounts/note", { id, note: v.note });
  if (!r?.ok) { toast("Could not save the note.", "err"); return; }
  refresh();
}

function toggleFav(id) {
  const favs = prefs.favs();
  if (favs.has(id)) favs.delete(id); else favs.add(id);
  prefs.setFavs(favs);
  render();
}

async function toggleMulti() {
  const prev = state.multi;
  state.multi = !prev;
  syncMultiSwitch();
  const r = await bridgePost("/accounts/multi-instance", { enabled: state.multi });
  if (r?.ok) { state.multi = !!r.enabled; syncMultiSwitch(); }
  else { state.multi = prev; syncMultiSwitch(); toast("Could not change multi-instance.", "err"); }
}

async function killAll() {
  const ok = await confirmDialog({
    title: "Close every Roblox client?",
    message: "Every running Roblox window on this PC will be closed.",
    confirmLabel: "Close all",
    danger: true,
  });
  if (!ok) return;
  const r = await bridgePost("/accounts/kill-all");
  toast(`Closed ${r?.killed ?? 0} client${(r?.killed ?? 0) === 1 ? "" : "s"}.`, "ok");
  refresh();
}

async function savePlace() {
  const id = parsePlace($("#acc-place")?.value);
  if (!id) { toast("Enter a game link or place ID first.", "warn"); return; }
  const v = await formDialog({
    title: "Save this place",
    iconName: "plus",
    fields: [{ name: "name", label: "Name", required: true, placeholder: `Place ${id}` }],
  });
  if (!v) return;
  const places = prefs.places().filter((p) => p.id !== id);
  places.unshift({ id, name: v.name.slice(0, 32) });
  prefs.setPlaces(places);
  renderPlaces();
}

export function initAccounts() {
  $("#btn-acc-add")?.addEventListener("click", doAdd);
  $("#btn-acc-add-empty")?.addEventListener("click", doAdd);
  $("#btn-acc-kill-all")?.addEventListener("click", killAll);
  $("#btn-acc-launch-selected")?.addEventListener("click", () => doLaunch([...state.selected]));
  $("#switch-multi")?.addEventListener("click", toggleMulti);
  $("#btn-acc-save-place")?.addEventListener("click", savePlace);

  $("#acc-search")?.addEventListener("input", (e) => { state.query = e.target.value.trim(); render(); });
  initSeg($("#seg-acc-sort"), state.sort, (v) => { state.sort = v; store.set("acc.sort", v); render(); });

  $("#acc-all")?.addEventListener("change", (e) => {
    for (const a of visibleRows()) e.target.checked ? state.selected.add(a.id) : state.selected.delete(a.id);
    render();
  });

  const delay = $("#acc-delay");
  delay.value = String(store.get("acc.delay", 1200));
  delay.addEventListener("input", () => { syncDelayLabel(); store.set("acc.delay", Number(delay.value)); });
  syncDelayLabel();

  const place = $("#acc-place");
  place.value = store.get("acc.place", "");
  place.addEventListener("input", () => { store.set("acc.place", place.value); renderPlaces(); });
  $("#acc-presets")?.addEventListener("click", (e) => {
    const pick = e.target.closest("[data-place]");
    const drop = e.target.closest("[data-unplace]");
    if (pick) {
      const cur = parsePlace(place.value);
      place.value = cur === Number(pick.dataset.place) ? "" : pick.dataset.place;
      store.set("acc.place", place.value);
      renderPlaces();
    } else if (drop) {
      prefs.setPlaces(prefs.places().filter((p) => String(p.id) !== drop.dataset.unplace));
      renderPlaces();
    }
  });
  renderPlaces();

  const list = $("#accounts-list");
  list.addEventListener("change", (e) => {
    const t = e.target;
    if (!t.matches('input[type="checkbox"][data-id]')) return;
    if (t.checked) state.selected.add(t.dataset.id); else state.selected.delete(t.dataset.id);
    t.closest(".acc-card")?.classList.toggle("selected", t.checked);
    updateSelection();
  });
  list.addEventListener("click", async (e) => {
    const btn = e.target.closest("[data-act]");
    if (!btn) return;
    switch (btn.dataset.act) {
      case "launch": doLaunch([btn.dataset.id]); break;
      case "remove": doRemove(btn.dataset.id); break;
      case "note": doNote(btn.dataset.id); break;
      case "fav": toggleFav(btn.dataset.id); break;
      case "profile": bridgePost("/open-url", { url: `https://www.roblox.com/users/${btn.dataset.uid}/profile` }); break;
      case "copy":
        try { await navigator.clipboard.writeText(btn.dataset.copy); btn.classList.add("copied"); play("success"); setTimeout(() => btn.classList.remove("copied"), 1100); } catch { }
        break;
    }
  });

  refresh();
  // Running state flips when Roblox windows open or close.
  state.pollTimer = window.setInterval(refresh, 8000);
}
