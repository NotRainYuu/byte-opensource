import { $, $$, escapeHtml } from "./dom.js";
import { goToPage } from "./nav.js";
import { openSettingsSection } from "./settings.js";
import { newTab, openInNewTab, openFileDialog, getTabs } from "./editor.js";
import { bridgeGet, bridgePost, BRIDGE } from "./bridge.js";
import { confirmDialog } from "./dialog.js";
import { toast } from "./toast.js";
import { LIBRARY, openLibraryScript } from "./library.js";
import { launchSupportedRoblox } from "./actions.js";
import { state } from "./state.js";
import { store } from "./store.js";
import { on, emit } from "./bus.js";

const RECENTS_KEY = "recents.v1";

export function formatRelativeTime(timestamp) {
  if (!timestamp) return "";
  const diff = Math.max(0, Date.now() - timestamp);
  const sec = Math.floor(diff / 1000);
  if (sec < 60) return "just now";
  const min = Math.floor(sec / 60);
  if (min < 60) return `${min}m ago`;
  const hr = Math.floor(min / 60);
  if (hr < 24) return `${hr}h ago`;
  const day = Math.floor(hr / 24);
  if (day < 7) return `${day}d ago`;
  const wk = Math.floor(day / 7);
  return `${wk}w ago`;
}

export function getRecents() {
  const saved = store.get(RECENTS_KEY);
  if (Array.isArray(saved) && saved.length) {
    return saved;
  }

  const tabs = getTabs();
  const initial = [];
  const now = Date.now();
  tabs.forEach((t, i) => {
    if (!t.isHome && t.name) {
      initial.push({
        id: t.name.toLowerCase(),
        name: t.name,
        time: now - (i * 18 + 5) * 60 * 1000,
        content: t.value || ""
      });
    }
  });
  if (initial.length) {
    store.set(RECENTS_KEY, initial);
  }
  return initial;
}

export function recordRecent({ name, content = null, libraryName = null, path = null } = {}) {
  if (!name || typeof name !== "string") return;
  const list = getRecents().slice();
  const id = name.toLowerCase().trim();
  const existingIdx = list.findIndex((item) => (item.id || item.name.toLowerCase()) === id);

  const updatedItem = {
    id,
    name: name.trim(),
    time: Date.now(),
    content: content !== null ? content : (existingIdx !== -1 ? list[existingIdx].content : ""),
    libraryName: libraryName || (existingIdx !== -1 ? list[existingIdx].libraryName : null),
    path: path || (existingIdx !== -1 ? list[existingIdx].path : null)
  };

  if (existingIdx !== -1) {
    list.splice(existingIdx, 1);
  }
  list.unshift(updatedItem);
  const trimmed = list.slice(0, 15);
  store.set(RECENTS_KEY, trimmed);
  renderHomeRecent();
}

export function renderHomeRecent() {
  const container = $("#home-recent-list");
  if (!container) return;

  const recents = getRecents();
  if (!recents.length) {
    container.innerHTML = `<div class="hir-empty"><span>No recent scripts</span></div>`;
    return;
  }

  container.innerHTML = recents.map((item, idx) => `
    <button class="home-item-row recent-row" type="button" data-idx="${idx}" title="${escapeHtml(item.name)}">
      <svg class="ic"><use href="#i-code"/></svg>
      <span class="hir-label">${escapeHtml(item.name)}</span>
      <span class="hir-time">${escapeHtml(formatRelativeTime(item.time))}</span>
    </button>
  `).join("");

  $$(".recent-row", container).forEach((btn) => {
    btn.addEventListener("click", () => {
      const idx = +btn.dataset.idx;
      const item = recents[idx];
      if (!item) return;

      recordRecent({
        name: item.name,
        content: item.content,
        libraryName: item.libraryName,
        path: item.path
      });

      const tabs = getTabs();
      const existingTab = tabs.find((t) => !t.isHome && t.name.toLowerCase() === item.name.toLowerCase());
      if (existingTab) {
        import("./editor.js").then((m) => m.switchTab(existingTab.id));
        return;
      }

      if (item.libraryName) {
        const found = LIBRARY.find((l) => l.name.toLowerCase() === item.libraryName.toLowerCase());
        if (found) {
          openLibraryScript(found);
          return;
        }
      }

      openInNewTab(item.name, item.content || `-- ${item.name}\n`);
    });
  });
}

// Auto Execute group: the real %LOCALAPPDATA%\ByteInternal\AutoExecute
// folder the module runs on attach, listed through the bridge.
async function renderAutoExec() {
  const box = $("#exp-autoexec-items");
  if (!box) return;
  const r = await bridgeGet("/autoexec/list");
  const files = r?.ok && Array.isArray(r.files) ? r.files : null;
  if (!files) { box.innerHTML = `<div class="exp-empty">Unavailable while Byte's bridge is offline.</div>`; return; }
  if (!files.length) { box.innerHTML = `<div class="exp-empty">Nothing yet. Open a script and choose "Add to Auto Execute" in Ctrl+K.</div>`; return; }
  box.innerHTML = files.map((f) => `
    <div class="exp-leaf exp-auto-leaf" data-file="${escapeHtml(f.name)}" data-tip="Runs every time Byte attaches">
      <svg class="ic"><use href="#i-play"/></svg>
      <span class="leaf-name">${escapeHtml(f.name)}</span>
      <button class="exp-leaf-x" type="button" aria-label="Remove ${escapeHtml(f.name)} from Auto Execute"><svg class="ic"><use href="#i-x"/></svg></button>
    </div>`).join("");
}

function bindAutoExec() {
  const box = $("#exp-autoexec-items");
  if (!box) return;
  box.addEventListener("click", async (e) => {
    const leaf = e.target.closest(".exp-auto-leaf");
    if (!leaf) return;
    const name = leaf.dataset.file;
    if (e.target.closest(".exp-leaf-x")) {
      const ok = await confirmDialog({ title: `Remove ${name}?`, message: "It is deleted from the Auto Execute folder and stops running on attach.", confirmLabel: "Remove", danger: true });
      if (!ok) return;
      const r = await bridgePost(`/autoexec/delete?name=${encodeURIComponent(name)}`);
      if (r?.ok) renderAutoExec(); else toast("Could not remove it.", "err");
      return;
    }
    const open = getTabs().find((t) => t.autoexec === name);
    if (open) { import("./editor.js").then((m) => m.switchTab(open.id)); return; }
    try {
      const res = await fetch(`${BRIDGE}/autoexec/read?name=${encodeURIComponent(name)}`, { cache: "no-store" });
      if (!res.ok) throw new Error(String(res.status));
      newTab({ name, value: await res.text(), autoexec: name });
    } catch { toast(`Could not open ${name}.`, "err"); }
  });
  on("autoexec-changed", renderAutoExec);
}

export function renderExplorer() {
  const libContainer = $("#exp-library-items");
  if (libContainer) {
    libContainer.innerHTML = LIBRARY.slice(0, 8).map((s) => `
      <div class="exp-leaf exp-lib-leaf" data-lib="${escapeHtml(s.name)}">
        <svg class="ic"><use href="#i-code"/></svg>
        <span class="leaf-name">${escapeHtml(s.name)}</span>
      </div>
    `).join("");

    $$(".exp-lib-leaf", libContainer).forEach((item) => {
      item.addEventListener("click", () => {
        const name = item.dataset.lib;
        const found = LIBRARY.find((l) => l.name === name);
        if (found) {
          recordRecent({ name: found.name, libraryName: found.name, content: found.code });
          openLibraryScript(found);
        }
      });
    });
  }

  const scriptsContainer = $("#exp-scripts-items");
  if (scriptsContainer) {
    const tabs = getTabs();
    scriptsContainer.innerHTML = tabs.map((t) => `
      <div class="exp-leaf exp-tab-leaf" data-id="${t.id}">
        <svg class="ic"><use href="#i-code"/></svg>
        <span class="leaf-name">${escapeHtml(t.name)}</span>
      </div>
    `).join("");

    $$(".exp-tab-leaf", scriptsContainer).forEach((item) => {
      item.addEventListener("click", () => {
        const id = +item.dataset.id;
        import("./editor.js").then((m) => m.switchTab(id));
      });
    });
  }

}

// Hero copy states facts only: what Byte is attached to right now.
const HERO = {
  attached: ()  => ({ title: "Attached and ready" }),
  ready:    (s) => ({ title: s.label === "Ready" ? "Roblox detected" : s.label }),
  offline:  ()  => ({ title: "Byte is offline" }),
  "":       ()  => ({ title: "Waiting for Roblox" }),
};

function renderGreeting() {
  const h = new Date().getHours();
  const part = h < 5 ? "Late night" : h < 12 ? "Good morning" : h < 18 ? "Good afternoon" : "Good evening";
  const el = $("#home-greet");
  if (el) el.textContent = part;
}

function renderHeroSession(s) {
  const view = (HERO[s.kind] || HERO[""])(s);
  const title = $("#home-title");
  if (title && title.textContent !== view.title) {
    title.textContent = view.title;
    title.classList.remove("swap");
    void title.offsetWidth;
    title.classList.add("swap");
  }
  const orb = $("#home-orb");
  if (orb) orb.dataset.kind = s.kind;
}

export function initHomeAndExplorer() {

  $("#hcard-new-script")?.addEventListener("click", () => newTab());
  $("#hcard-script-hub")?.addEventListener("click", () => goToPage("library"));
  $("#hcard-launch-roblox")?.addEventListener("click", () => launchSupportedRoblox());
  $("#hcard-settings")?.addEventListener("click", () => {
    openSettingsSection("appearance");
    goToPage("settings");
  });
  $("#hact-open-file")?.addEventListener("click", () => openFileDialog());

  // The cards are role=button divs: give them the keyboard behaviour of one.
  $$(".home-card[role=button]").forEach((card) => {
    card.addEventListener("keydown", (e) => {
      if (e.key === "Enter" || e.key === " ") { e.preventDefault(); card.click(); }
    });
  });

  renderGreeting();
  setInterval(renderGreeting, 60_000);
  on("session", renderHeroSession);

  renderHomeRecent();

  $$(".exp-group-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      const group = btn.closest(".exp-group");
      group?.classList.toggle("is-open");
    });
  });

  const searchInput = $("#exp-search-input");
  if (searchInput) {
    searchInput.addEventListener("input", () => {
      const q = searchInput.value.trim().toLowerCase();
      $$(".exp-leaf").forEach((leaf) => {
        const text = leaf.textContent.toLowerCase();
        leaf.style.display = !q || text.includes(q) ? "" : "none";
      });
    });
  }

  $("#btn-exp-new")?.addEventListener("click", () => newTab());

  renderExplorer();
  bindAutoExec();
  renderAutoExec();
  addEventListener("focus", renderAutoExec);

  on("tabs-change", () => {
    renderExplorer();
    renderHomeRecent();
  });
}
