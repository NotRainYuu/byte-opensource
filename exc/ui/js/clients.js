// Which attached Roblox clients Run (and the Dashboard) talk to.
// Default is every attached client. Picking clients narrows it; the
// choice lasts for this Byte session only, because PIDs change with
// every Roblox launch. Account names come from each client itself.

import { state } from "./state.js";
import { bridgePostRaw } from "./bridge.js";
import { openMenu } from "./menu.js";
import { toast } from "./toast.js";

const NAME_TIMEOUT_MS = 2500;

let picked = null;           // null = all attached clients
const names = new Map();     // pid -> Roblox username

const attached = () => (state.pids || []).map(Number).filter(Boolean);

// The selection, limited to clients that are still attached.
export function selectedPids() {
  const live = attached();
  if (!picked) return live;
  const still = picked.filter((p) => live.includes(p));
  if (!still.length) picked = null; // everything picked has gone: back to all
  return still.length ? still : live;
}

// Query string for /execute: empty means every attached client.
export function executeQuery() {
  return picked && selectedPids().length < attached().length ? `?pids=${selectedPids().join(",")}` : "";
}

// The client the Dashboard shows: the first selected one.
export function dashboardQuery() {
  const p = selectedPids()[0];
  return p && attached().length > 1 ? `?pid=${p}` : "";
}

export function describeTargets() {
  const sel = selectedPids();
  if (sel.length === 1) return names.get(sel[0]) ? `${names.get(sel[0])} (PID ${sel[0]})` : `PID ${sel[0]}`;
  return sel.length === attached().length ? `all ${sel.length} clients` : `${sel.length} clients`;
}

async function loadNames(pids) {
  const want = pids.filter((p) => !names.has(p));
  await Promise.all(want.map(async (pid) => {
    const r = await bridgePostRaw(`/game/query?pid=${pid}`, `local p = game:GetService("Players").LocalPlayer
return p and p.Name or nil`, { timeout: NAME_TIMEOUT_MS });
    if (r?.ok && typeof r.value === "string") names.set(pid, r.value);
  }));
}

function syncButton() {
  const b = document.getElementById("btn-clients");
  if (!b) return;
  const all = attached().length;
  const tip = !all ? "Roblox clients" : `Scripts run on ${describeTargets()}`;
  b.dataset.tip = tip;
  b.setAttribute("aria-label", tip);
  b.classList.toggle("narrowed", all > 1 && selectedPids().length < all);
}

function toggle(pid) {
  const live = attached();
  const set = new Set(selectedPids());
  if (set.has(pid)) {
    if (set.size === 1) { toast("At least one client has to stay selected.", "warn"); return; }
    set.delete(pid);
  } else set.add(pid);
  picked = set.size === live.length ? null : live.filter((p) => set.has(p));
  syncButton();
}

export async function openClientsMenu(button) {
  const live = attached();
  if (!live.length) {
    toast(state.robloxPids?.length ? "Roblox is running but Byte has not attached yet." : "No Roblox client is running.", "info");
    return;
  }
  await loadNames(live);
  const r = button.getBoundingClientRect();
  const show = () => {
    const sel = selectedPids();
    openMenu(r.left, r.bottom + 6, [
      { label: `All attached clients (${live.length})`, icon: picked ? null : "check", run: () => { picked = null; syncButton(); show(); } },
      "sep",
      ...live.map((pid) => ({
        label: `${names.get(pid) || "Unknown account"} · PID ${pid}`,
        icon: sel.includes(pid) ? "check" : null,
        run: () => { toggle(pid); show(); },
      })),
    ], { focusFirst: true });
  };
  show();
}

export function initClients() {
  document.getElementById("btn-clients")?.addEventListener("click", (e) => openClientsMenu(e.currentTarget));
  // Keep the tooltip honest as clients come and go.
  setInterval(syncButton, 3000);
  syncButton();
}
