// Dashboard: the user's Byte account, their Roblox profile and the live game.
//
// Everything in-game comes from read-only Luau run through POST /game/query
// (see HandleGameQuery in ByteUI.cpp). Nothing here hooks, fires remotes or
// changes the game. Every value that comes back is untrusted (names, console
// text) and is escaped before it touches the DOM.
//
// Polling only runs while the page is visible, Byte is focused and a client
// is attached; each panel has its own cadence so cheap data stays live and
// expensive data stays light.

import { $, escapeHtml } from "./dom.js";
import { state } from "./state.js";
import { on } from "./bus.js";
import { bridgePostRaw, bridgeGet, bridgePost, isStandalone } from "./bridge.js";
import { initSeg } from "./seg.js";
import { launchSupportedRoblox } from "./actions.js";
import { play } from "./sound.js";
import { initBoost } from "./boost.js";
import { getTheme } from "./theme.js";
import { formDialog } from "./dialog.js";
import { toast } from "./toast.js";
import { dashboardQuery } from "./clients.js";
import { goToPage } from "./nav.js";

const CADENCE = { tick: 1500, console: 2000, slow: 6000, info: 30000 };
// Settings > Dashboard refresh scales every interval.
const REFRESH_SCALE = { live: 0.6, normal: 1, saver: 3 };
const every = (ms) => Math.round(ms * (REFRESH_SCALE[getTheme().refresh] || 1));
const SPARK_POINTS = 48;

// ---------- in-game queries (read-only) ----------

const Q = {
  tick: `-- q:tick
local Stats, Players, RS = game:GetService("Stats"), game:GetService("Players"), game:GetService("RunService")
local ping = 0
pcall(function() ping = Stats.Network.ServerStatsItem["Data Ping"]:GetValue() end)
local dt = RS.RenderStepped:Wait()
return { fps = dt > 0 and 1 / dt or 0, ping = ping, mem = Stats:GetTotalMemoryUsageMb(),
         players = #Players:GetPlayers(), maxPlayers = Players.MaxPlayers, uptime = workspace.DistributedGameTime }`,

  info: `-- q:info
local P = game:GetService("Players").LocalPlayer
local out = { placeId = game.PlaceId, gameId = game.GameId, jobId = game.JobId, placeVersion = game.PlaceVersion,
  user = { id = P.UserId, name = P.Name, display = P.DisplayName, age = P.AccountAge,
           premium = P.MembershipType == Enum.MembershipType.Premium, team = P.Team and P.Team.Name or nil } }
pcall(function() out.executor = table.concat({ identifyexecutor() }, " ") end)
pcall(function() out.gameName = game:GetService("MarketplaceService"):GetProductInfo(game.PlaceId).Name end)
return out`,

  slow: `-- q:slow
local Stats, Players = game:GetService("Stats"), game:GetService("Players")
local mem = {}
for _, tag in ipairs(Enum.DeveloperMemoryTag:GetEnumItems()) do
  local ok, v = pcall(Stats.GetMemoryUsageMbForTag, Stats, tag)
  if ok and v >= 1 then mem[#mem + 1] = { tag.Name, v } end
end
table.sort(mem, function(a, b) return a[2] > b[2] end)
local players = {}
for i, p in ipairs(Players:GetPlayers()) do
  if i > 60 then break end
  players[i] = { id = p.UserId, name = p.Name, display = p.DisplayName, team = p.Team and p.Team.Name or nil, me = p == Players.LocalPlayer }
end
return { mem = mem, players = players }`,

  console: (since) => `-- q:console
local h = game:GetService("LogService"):GetLogHistory()
local since = ${Math.max(0, since | 0)}
if since > #h then since = 0 end
local out = {}
for i = math.max(since + 1, #h - 149), #h do
  local e = h[i]
  out[#out + 1] = { i, e.message, e.messageType.Name, e.timestamp }
end
return { n = #h, items = out }`,

  children: (path) => `-- q:children
local H = game:GetService("HttpService")
local path = H:JSONDecode(${luaLong(JSON.stringify(path))})
local node = game
for _, name in ipairs(path) do node = node:FindFirstChild(name) or (node == game and game:FindService(name)) if not node then return nil end end
local out = {}
for i, c in ipairs(node:GetChildren()) do
  if i > 400 then break end
  out[i] = { c.Name, c.ClassName, #c:GetChildren() }
end
-- At the root, the services people actually browse come first.
local rank = {}
if node == game then
  for i, n in ipairs({ "Workspace", "Players", "ReplicatedStorage", "ReplicatedFirst", "StarterGui", "StarterPlayer",
                       "StarterPack", "Lighting", "SoundService", "Teams", "CoreGui", "ServerStorage", "Chat" }) do rank[n] = i end
end
table.sort(out, function(a, b)
  local ra, rb = rank[a[1]] or 1e3, rank[b[1]] or 1e3
  if ra ~= rb then return ra < rb end
  return a[1]:lower() < b[1]:lower()
end)
return out`,

  props: (path) => `-- q:props
local H = game:GetService("HttpService")
local path = H:JSONDecode(${luaLong(JSON.stringify(path))})
local node = game
for _, name in ipairs(path) do node = node:FindFirstChild(name) or (node == game and game:FindService(name)) if not node then return nil end end
local function show(v)
  local t = typeof(v)
  if t == "Instance" then return v:GetFullName() end
  if t == "number" or t == "boolean" or t == "string" then return v end
  return t .. " " .. tostring(v)
end
local names = { "Name", "ClassName", "Parent", "Archivable", "Position", "Size", "CFrame", "Anchored", "CanCollide",
  "Transparency", "Color", "Material", "Health", "MaxHealth", "WalkSpeed", "JumpPower", "Value", "Text", "Visible",
  "Enabled", "Disabled", "RunContext", "Source", "TimePosition", "SoundId", "Texture", "MeshId", "Image" }
local out = { { "FullName", node:GetFullName(), "ro" } }
for _, n in ipairs(names) do
  local ok, v = pcall(function() return node[n] end)
  if ok and v ~= nil and n ~= "Source" then
    local t = typeof(v)
    local editable = (t == "string" or t == "number" or t == "boolean") and n ~= "ClassName" and n ~= "FullName"
    out[#out + 1] = { n, show(v), editable and t or "ro" }
  end
end
for k, v in pairs(node:GetAttributes()) do out[#out + 1] = { "@" .. k, show(v), "ro" } end
return out`,

  netStart: `-- q:netstart
local env = getgenv()
if env.__bytePk then return true end
if not raknet then error("RakNet library is off. Turn it on in Settings.", 0) end
local S = { buf = {}, n = 0, ids = {}, bytes = 0, count = 0 }
S.hook = raknet.add_send_hook(function(p)
  local id, sz = p.PacketId, p.Size
  S.count += 1; S.bytes += sz
  local e = S.ids[id]; if not e then e = { 0, 0 }; S.ids[id] = e end
  e[1] += 1; e[2] += sz
  S.n += 1; S.buf[(S.n - 1) % 120 + 1] = { S.n, id, sz }
end)
env.__bytePk = S
return true`,

  netStop: `-- q:netstop
local env = getgenv()
local S = env.__bytePk
if S then pcall(raknet.remove_send_hook, S.hook); env.__bytePk = nil end
return true`,

  netPoll: (since) => `-- q:netpoll
local S = getgenv().__bytePk
if not S then return nil end
local since = ${Math.max(0, since | 0)}
local items = {}
for i = math.max(since + 1, S.n - 59), S.n do local e = S.buf[(i - 1) % 120 + 1]; if e and e[1] == i then items[#items + 1] = e end end
local ids = {}
for id, e in pairs(S.ids) do ids[#ids + 1] = { id, e[1], e[2] } end
table.sort(ids, function(a, b) return a[2] > b[2] end)
return { n = S.n, count = S.count, bytes = S.bytes, ids = { unpack(ids, 1, 8) }, items = items }`,

  setProp: (path, name, value) => `-- q:setprop
local H = game:GetService("HttpService")
local path = H:JSONDecode(${luaLong(JSON.stringify(path))})
local node = game
for _, n in ipairs(path) do node = node:FindFirstChild(n) or (node == game and game:FindService(n)) if not node then error("instance no longer exists", 0) end end
local value = H:JSONDecode(${luaLong(JSON.stringify({ v: value }))}).v
-- Spaces matter: node[[[x]]] would parse as a call with a long string.
node[ ${luaLong(name)} ] = value
return node[ ${luaLong(name)} ]`,

  eval: (expr) => `-- q:eval
local function ser(v, depth)
  local t = typeof(v)
  if t == "Instance" then return v:GetFullName() end
  if t == "table" then
    if depth > 2 then return "{...}" end
    local o, n = {}, 0
    for k, x in pairs(v) do n += 1; if n > 50 then break end; o[tostring(k)] = ser(x, depth + 1) end
    return o
  end
  if t == "number" or t == "boolean" or t == "string" or t == "nil" then return v end
  return t .. " " .. tostring(v)
end
local fn, err = loadstring(${luaLong(/^\s*return\b/.test(expr) || /[\n;]/.test(expr) ? expr : "return " + expr)})
if not fn then error(err, 0) end
return ser(fn(), 0)`,
};

// A Lua long string that can hold any text: pick a level of = signs such
// that the closing bracket is never formed early, including by a trailing
// "]" in the text joining the closer ("[]" must not become "[[[]]]").
function luaLong(s) {
  let eq = "";
  while (`${s}]`.includes(`]${eq}]`)) eq += "=";
  return `[${eq}[${s}]${eq}]`;
}

async function query(lua) {
  if (isStandalone) return preview(lua);
  const r = await bridgePostRaw(`/game/query${dashboardQuery()}`, lua, { timeout: 7000 });
  if (!r || !r.ok) throw new Error(r?.error || "query failed");
  return r.value;
}

// ---------- avatars ----------
// Headshot URLs come through the launcher (the Thumbnails API has no CORS).
// Cached per user id; images then load straight from Roblox's CDN.

const avatarCache = new Map();

async function avatars(ids) {
  const want = [...new Set(ids.map(String))].filter((id) => /^\d+$/.test(id) && !avatarCache.has(id)).slice(0, 100);
  if (want.length && !isStandalone) {
    want.forEach((id) => avatarCache.set(id, ""));
    const r = await bridgeGet(`/roblox/headshots?ids=${want.join(",")}`);
    for (const d of r?.data || []) {
      if (d && d.targetId != null && typeof d.imageUrl === "string" && d.imageUrl.startsWith("https://")) avatarCache.set(String(d.targetId), d.imageUrl);
    }
  }
  return avatarCache;
}

function paintAvatars(root = document) {
  root.querySelectorAll("img[data-uid]").forEach((img) => {
    const url = avatarCache.get(img.dataset.uid);
    if (url && img.getAttribute("src") !== url) img.src = url;
  });
}

// ---------- state ----------

let attached = false;
let visible = false;
let timers = {};
let consoleSince = 0;
let consoleFilter = "all";
const consoleLines = [];
const series = { fps: [], ping: [], mem: [], players: [] };
let lastInfo = null;
let selectedPath = null;

const fmt = {
  int: (n) => Math.round(Number(n) || 0).toLocaleString(),
  mb: (n) => (Number(n) || 0) >= 1024 ? `${((Number(n) || 0) / 1024).toFixed(2)}<small>GB</small>` : `${Math.round(Number(n) || 0)}<small>MB</small>`,
  dur: (s) => {
    s = Math.max(0, Math.floor(Number(s) || 0));
    const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), x = s % 60;
    return h ? `${h}h ${m}m` : m ? `${m}m ${x}s` : `${x}s`;
  },
};

function kv(rows) {
  return rows.filter(([, v]) => v !== undefined && v !== null && v !== "")
    .map(([k, v, cls = ""]) => `<div><dt>${escapeHtml(k)}</dt><dd class="${cls}">${v}</dd></div>`).join("");
}

// ---------- renderers ----------

function renderMode() {
  $("#dash-empty").hidden = attached;
  $("#dash-grid").hidden = !attached;
}

function renderInfo(info) {
  if (!info) return;
  lastInfo = info;
  const u = info.user || {};
  const av = $("#dp-avatar");
  if (av && u.id) {
    av.dataset.uid = String(u.id);
    avatars([u.id]).then(() => paintAvatars());
  }
  $("#dp-name").textContent = u.display || u.name || "Player";
  $("#dp-handle").textContent = u.name ? `@${u.name}` : "";
  $("#dp-kv").innerHTML = kv([
    ["User ID", escapeHtml(String(u.id ?? ""))],
    ["Account age", u.age != null ? `${fmt.int(u.age)} days` : null],
    ["Membership", u.premium ? "Premium" : "Standard"],
    ["Team", u.team ? escapeHtml(u.team) : null],
    ["Byte key", escapeHtml($("#hab-time")?.textContent || "")],
    ["Executor", info.executor ? escapeHtml(info.executor) : null],
  ]);
  $("#ds-game").textContent = info.gameName || `Place ${info.placeId}`;
  $("#ds-kv").innerHTML = kv([
    ["Place ID", escapeHtml(String(info.placeId ?? ""))],
    ["Universe", escapeHtml(String(info.gameId ?? ""))],
    ["Place version", escapeHtml(String(info.placeVersion ?? ""))],
    ["Server", info.jobId ? `<button class="copy-chip" data-copy="${escapeHtml(info.jobId)}" title="Copy job ID">${escapeHtml(info.jobId.slice(0, 8))}…</button>` : "Studio / local"],
    ["Uptime", `<span id="ds-uptime">${fmt.dur(info.uptime)}</span>`],
  ]);
}

function push(arr, v) {
  arr.push(Number(v) || 0);
  if (arr.length > SPARK_POINTS) arr.shift();
}

function sparkline(id, data) {
  const c = $(`#${id}`);
  if (!c) return;
  const dpr = devicePixelRatio || 1;
  const w = c.clientWidth, h = c.clientHeight;
  if (!w || !h) return;
  if (c.width !== Math.round(w * dpr)) { c.width = Math.round(w * dpr); c.height = Math.round(h * dpr); }
  const g = c.getContext("2d");
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.clearRect(0, 0, w, h);
  if (data.length < 2) return;
  const max = Math.max(...data) * 1.15 || 1;
  const min = Math.min(...data) * 0.85;
  const span = max - min || 1;
  const x = (i) => (i / (SPARK_POINTS - 1)) * w;
  const y = (v) => h - 2 - ((v - min) / span) * (h - 4);
  const off = SPARK_POINTS - data.length;
  const accent = getComputedStyle(document.documentElement).getPropertyValue("--ac").trim() || "#a78bfa";
  g.beginPath();
  data.forEach((v, i) => (i ? g.lineTo(x(i + off), y(v)) : g.moveTo(x(i + off), y(v))));
  g.lineWidth = 1.6;
  g.strokeStyle = accent;
  g.lineJoin = "round";
  g.stroke();
  g.lineTo(x(SPARK_POINTS - 1), h);
  g.lineTo(x(off), h);
  g.closePath();
  const grad = g.createLinearGradient(0, 0, 0, h);
  grad.addColorStop(0, accent.startsWith("oklch") ? accent.replace(")", " / 0.25)") : "rgba(167,139,250,.25)");
  grad.addColorStop(1, "transparent");
  g.fillStyle = grad;
  g.fill();
}

function renderTick(t) {
  if (!t) return;
  push(series.fps, t.fps); push(series.ping, t.ping); push(series.mem, t.mem); push(series.players, t.players);
  $("#st-fps").textContent = fmt.int(t.fps);
  $("#st-ping").innerHTML = `${fmt.int(t.ping)}<small>ms</small>`;
  $("#st-mem").innerHTML = fmt.mb(t.mem);
  $("#st-players").innerHTML = `${fmt.int(t.players)}<small>/ ${fmt.int(t.maxPlayers)}</small>`;
  document.querySelector('.stat-tile[data-stat="ping"]').dataset.level = t.ping > 250 ? "bad" : t.ping > 120 ? "warn" : "";
  document.querySelector('.stat-tile[data-stat="fps"]').dataset.level = t.fps < 25 ? "bad" : t.fps < 45 ? "warn" : "";
  sparkline("sp-fps", series.fps); sparkline("sp-ping", series.ping); sparkline("sp-mem", series.mem); sparkline("sp-players", series.players);
  const up = $("#ds-uptime");
  if (up) up.textContent = fmt.dur(t.uptime);
}

function renderSlow(s) {
  if (!s) return;
  const top = (s.mem || []).slice(0, 9);
  const max = top.length ? top[0][1] : 1;
  $("#mem-bars").innerHTML = top.map(([name, mb]) => `
    <div class="mem-row">
      <span class="mem-name">${escapeHtml(name)}</span>
      <span class="mem-track"><span class="mem-fill" style="--w:${Math.max(2, (mb / max) * 100).toFixed(1)}%"></span></span>
      <span class="mem-val">${fmt.int(mb)} MB</span>
    </div>`).join("") || `<p class="dx-hint">No memory data.</p>`;
  $("#pl-list").innerHTML = (s.players || []).map((p) => `
    <div class="pl-row${p.me ? " me" : ""}">
      <img class="pl-av" referrerpolicy="no-referrer" alt="" data-uid="${escapeHtml(String(p.id))}" />
      <span class="pl-who"><b>${escapeHtml(p.display || p.name)}</b><span>@${escapeHtml(p.name)}</span></span>
      ${p.team ? `<span class="pl-team">${escapeHtml(p.team)}</span>` : ""}
    </div>`).join("");
  paintAvatars($("#pl-list"));
  avatars((s.players || []).map((p) => p.id)).then(() => paintAvatars($("#pl-list")));
}

const LOG_KIND = { MessageOutput: "out", MessageInfo: "info", MessageWarning: "warn", MessageError: "err" };

function renderConsole() {
  const host = $("#dlog");
  if (!host) return;
  const stick = host.scrollHeight - host.scrollTop - host.clientHeight < 24;
  const rows = consoleLines.filter((l) => consoleFilter === "all" || l[2] === consoleFilter).slice(-300);
  host.innerHTML = rows.map(([, msg, type, ts]) => {
    const t = new Date((Number(ts) || 0) * 1000);
    const hh = Number.isFinite(t.getTime()) ? t.toTimeString().slice(0, 8) : "";
    return `<div class="dl ${LOG_KIND[type] || "out"}"><time>${hh}</time><span>${escapeHtml(msg)}</span></div>`;
  }).join("") || `<p class="dx-hint">Nothing logged yet.</p>`;
  if (stick) host.scrollTop = host.scrollHeight;
}

// ---------- explorer ----------

function nodeHtml(path, [name, cls, kids]) {
  const p = escapeHtml(JSON.stringify([...path, name]));
  return `<div class="dx-node" role="treeitem" aria-expanded="false" data-path="${p}">
    <button class="dx-row" type="button">
      <svg class="ic dx-caret${kids ? "" : " none"}"><use href="#i-chevron"/></svg>
      <span class="dx-name">${escapeHtml(name)}</span><span class="dx-class">${escapeHtml(cls)}</span>
    </button>
    <div class="dx-kids" role="group"></div>
  </div>`;
}

async function loadChildren(path, host) {
  host.innerHTML = `<div class="dx-loading"></div>`;
  try {
    const kids = await query(Q.children(path));
    host.innerHTML = (kids || []).map((k) => nodeHtml(path, k)).join("") || `<p class="dx-hint">Empty</p>`;
  } catch (e) {
    host.innerHTML = `<p class="dx-hint">${escapeHtml(e.message)}</p>`;
  }
}

async function selectNode(node) {
  document.querySelectorAll(".dx-node.sel").forEach((n) => n.classList.remove("sel"));
  node.classList.add("sel");
  selectedPath = JSON.parse(node.dataset.path);
  const props = $("#dx-props");
  props.innerHTML = `<div class="dx-loading"></div>`;
  try {
    const rows = await query(Q.props(selectedPath));
    props.innerHTML = rows ? `<dl class="kv dx-kv">${rows.map(([k, v, t]) => `<div><dt>${escapeHtml(k)}</dt><dd>${propEditor(k, v, t)}</dd></div>`).join("")}</dl>
      <p class="dx-note">Edits change your client only. Other players and the server keep the original.</p>` : `<p class="dx-hint">Instance no longer exists.</p>`;
  } catch (e) {
    props.innerHTML = `<p class="dx-hint">${escapeHtml(e.message)}</p>`;
  }
}

function propEditor(name, value, type) {
  const n = escapeHtml(name);
  if (type === "boolean") return `<button class="switch sm${value ? " on" : ""}" role="switch" aria-checked="${!!value}" data-prop="${n}" data-type="boolean" aria-label="${n}"><span class="knob"></span></button>`;
  if (type === "number" || type === "string") return `<input class="dx-edit" data-prop="${n}" data-type="${type}" value="${escapeHtml(String(value))}" spellcheck="false" aria-label="${n}" />`;
  return escapeHtml(String(value));
}

async function commitProp(el, raw) {
  if (!selectedPath) return;
  const type = el.dataset.type;
  let value = raw;
  if (type === "number") { value = Number(raw); if (!Number.isFinite(value)) { el.classList.add("bad"); return; } }
  el.classList.remove("bad");
  el.classList.add("saving");
  try {
    const v = await query(Q.setProp(selectedPath, el.dataset.prop, value));
    if (type === "boolean") { el.classList.toggle("on", !!v); el.setAttribute("aria-checked", String(!!v)); }
    else el.value = String(v);
    el.classList.add("saved");
    play("success");
    setTimeout(() => el.classList.remove("saved"), 900);
  } catch (e) {
    el.classList.add("bad");
    toastErr(e.message);
  } finally {
    el.classList.remove("saving");
  }
}

function toastErr(msg) {
  import("./toast.js").then((m) => m.toast(`Could not change that: ${msg}`, "err", 3200));
}

function initExplorer() {
  const props = $("#dx-props");
  props.addEventListener("keydown", (e) => {
    const el = e.target.closest(".dx-edit");
    if (!el) return;
    if (e.key === "Enter") { e.preventDefault(); commitProp(el, el.value); el.blur(); }
    if (e.key === "Escape") { el.value = el.defaultValue; el.blur(); }
  });
  props.addEventListener("click", (e) => {
    const sw = e.target.closest('.switch[data-type="boolean"]');
    if (sw) commitProp(sw, !sw.classList.contains("on"));
  });
  const tree = $("#dx-tree");
  tree.addEventListener("click", (e) => {
    const row = e.target.closest(".dx-row");
    if (!row) return;
    const node = row.parentElement;
    const open = node.getAttribute("aria-expanded") === "true";
    if (!row.querySelector(".dx-caret.none")) {
      node.setAttribute("aria-expanded", String(!open));
      if (!open) loadChildren(JSON.parse(node.dataset.path), node.querySelector(".dx-kids"));
    }
    selectNode(node);
  });
}

// ---------- copy chips ----------

function initCopy() {
  $("#dash-grid").addEventListener("click", async (e) => {
    const chip = e.target.closest("[data-copy]");
    if (!chip) return;
    try { await navigator.clipboard.writeText(chip.dataset.copy); chip.classList.add("copied"); play("success"); setTimeout(() => chip.classList.remove("copied"), 1100); } catch { }
  });
}

// ---------- eval ----------

function initEval() {
  $("#ev-form").addEventListener("submit", async (e) => {
    e.preventDefault();
    const expr = $("#ev-input").value.trim();
    if (!expr) return;
    const out = $("#ev-out");
    out.dataset.state = "busy";
    out.textContent = "Running";
    try {
      const v = await query(Q.eval(expr));
      out.dataset.state = "ok";
      out.textContent = typeof v === "string" ? v : JSON.stringify(v, null, 2) ?? "nil";
    } catch (err) {
      out.dataset.state = "err";
      out.textContent = err.message;
    }
  });
}

// ---------- display name ----------
// Uses the account's cookie from the Accounts vault on the native side;
// Roblox applies its own rules (filtering, one change per week).

async function renameDisplay() {
  const u = lastInfo?.user;
  if (!u?.id) return;
  const list = await bridgeGet("/accounts/list");
  const inVault = (list?.accounts || []).some((a) => String(a.userId) === String(u.id));
  if (!inVault) {
    toast("Add this Roblox account under Accounts first, then you can change its display name here.", "info", 5200,
      { action: { label: "Accounts", run: () => goToPage("accounts") } });
    return;
  }
  const v = await formDialog({
    title: "Change display name",
    message: "Roblox allows one change a week. The new name shows to everyone, everywhere on Roblox.",
    iconName: "edit",
    confirmLabel: "Change",
    fields: [{
      name: "name", label: "Display name", value: u.display || "", required: true,
      validate: (s) => s.length < 3 || s.length > 20 ? "3 to 20 characters." : /^[A-Za-z0-9_ ]+$/.test(s) ? null : "Letters, numbers, spaces or underscores.",
    }],
  });
  if (!v) return;
  const r = await bridgePost("/accounts/display-name", { userId: String(u.id), name: v.name });
  if (r?.ok) {
    toast("Display name changed. Roblox updates it everywhere within a minute.", "ok", 4200);
    $("#dp-name").textContent = v.name;
  } else {
    toast(r?.error || "Roblox refused the change.", "err", 5200);
  }
}

// ---------- network monitor ----------

const net = { on: false, since: 0, last: null, timer: 0 };
const hex = (n) => "0x" + (Number(n) >>> 0).toString(16).toUpperCase().padStart(2, "0");

function renderNet(r) {
  if (!r) return;
  const now = performance.now();
  if (net.last) {
    const dt = (now - net.last.t) / 1000;
    $("#net-pps").textContent = fmt.int((r.count - net.last.count) / dt);
    $("#net-kbps").innerHTML = `${((r.bytes - net.last.bytes) / 1024 / dt).toFixed(1)}<small>KB/s</small>`;
  }
  net.last = { t: now, count: r.count, bytes: r.bytes };
  $("#net-total").textContent = fmt.int(r.count);
  const max = r.ids?.[0]?.[1] || 1;
  $("#net-top").innerHTML = (r.ids || []).map(([id, cnt, bytes]) => `
    <div class="net-row"><code>${hex(id)}</code>
      <span class="mem-track"><span class="mem-fill" style="--w:${Math.max(3, (cnt / max) * 100).toFixed(1)}%"></span></span>
      <span class="mem-val">${fmt.int(cnt)} · ${(bytes / 1024).toFixed(0)} KB</span></div>`).join("") || `<p class="dx-hint">Waiting for traffic.</p>`;
  const feed = $("#net-feed");
  for (const [seq, id, sz] of r.items || []) {
    const row = document.createElement("div");
    row.className = "net-pk";
    row.innerHTML = `<span>#${seq}</span><code>${hex(id)}</code><span>${fmt.int(sz)} B</span>`;
    feed.prepend(row);
  }
  while (feed.childElementCount > 60) feed.lastElementChild.remove();
  net.since = r.n;
}

async function netLoop() {
  if (!net.on || !active()) return;
  try { renderNet(await query(Q.netPoll(net.since))); } catch { }
  net.timer = setTimeout(netLoop, 1000);
}

async function setNet(on) {
  const btn = $("#net-toggle");
  btn.disabled = true;
  try {
    await query(on ? Q.netStart : Q.netStop);
    net.on = on;
    net.last = null;
    btn.querySelector(".btn-label").textContent = on ? "Stop" : "Start";
    btn.classList.toggle("primary", on);
    if (on) { $("#net-feed").innerHTML = ""; netLoop(); } else clearTimeout(net.timer);
  } catch (e) {
    import("./toast.js").then((m) => m.toast(e.message, "err", 3600));
  } finally {
    btn.disabled = false;
  }
}

// ---------- scheduling ----------

function stop() {
  for (const k in timers) clearTimeout(timers[k]);
  timers = {};
  clearTimeout(net.timer);
}

function loop(name, fn, every) {
  const run = async () => {
    if (!active()) return;
    try { await fn(); } catch { }
    if (active()) timers[name] = setTimeout(run, every);
  };
  run();
}

function active() {
  return attached && visible && state.windowActive !== false && !document.hidden;
}

function start() {
  stop();
  if (!active()) return;
  if (net.on) netLoop();
  // The first tree load happens at attach, often while the game is still
  // loading; if it failed, try again whenever the dashboard is shown.
  const tree = $("#dx-tree");
  if (tree && !tree.querySelector(".dx-node, .dx-loading")) loadChildren([], tree);
  loop("tick", async () => renderTick(await query(Q.tick)), every(CADENCE.tick));
  loop("console", async () => {
    const r = await query(Q.console(consoleSince));
    if (!r) return;
    if (r.n < consoleSince) consoleLines.length = 0;
    for (const item of r.items || []) consoleLines.push(item);
    if (consoleLines.length > 1000) consoleLines.splice(0, consoleLines.length - 1000);
    consoleSince = r.n;
    renderConsole();
  }, every(CADENCE.console));
  loop("slow", async () => renderSlow(await query(Q.slow)), every(CADENCE.slow));
  loop("info", async () => renderInfo(await query(Q.info)), every(CADENCE.info));
}

function resetForNewSession() {
  consoleSince = 0;
  consoleLines.length = 0;
  for (const k in series) series[k].length = 0;
  lastInfo = null;
  selectedPath = null;
  $("#dx-props").innerHTML = `<p class="dx-hint">Select an instance to see its properties.</p>`;
  loadChildren([], $("#dx-tree"));
}

export function initDashboard() {
  initBoost(query);
  $("#net-toggle")?.addEventListener("click", () => setNet(!net.on));
  $("#dp-rename")?.addEventListener("click", renameDisplay);
  initExplorer();
  initCopy();
  initEval();
  initSeg($("#seg-dlog"), "all", (v) => { consoleFilter = v; renderConsole(); });
  $("#dash-launch")?.addEventListener("click", (e) => launchSupportedRoblox(e.currentTarget));

  on("session", (s) => {
    const now = s.kind === "attached";
    if (now === attached) return;
    attached = now;
    renderMode();
    if (attached) { resetForNewSession(); start(); } else stop();
  });
  let lastRefresh = getTheme().refresh;
  on("theme", (t) => {
    if (t.refresh === lastRefresh) return;
    lastRefresh = t.refresh;
    if (active()) start();
  });
  on("page", ({ to }) => {
    visible = to === "dashboard";
    if (visible) start(); else stop();
  });
  addEventListener("focus", start);
  addEventListener("blur", stop);
  document.addEventListener("visibilitychange", () => (document.hidden ? stop() : start()));
  renderMode();
}

// ---------- preview data (standalone UI, no Roblox) ----------

let previewT = 0;
let previewLog = 0;
function preview(lua) {
  const kind = (lua.match(/^-- q:(\w+)/) || [])[1];
  previewT += 1;
  const wave = (a, b, p) => a + (b - a) * (0.5 + 0.5 * Math.sin(previewT / p));
  const delay = (v) => new Promise((r) => setTimeout(() => r(v), 120));
  switch (kind) {
    case "tick": return delay({ fps: wave(56, 61, 3), ping: wave(48, 96, 5), mem: wave(1480, 1620, 9), players: 12, maxPlayers: 20, uptime: 1290 + previewT * 1.5 });
    case "info": return delay({ placeId: 90441122676618, gameId: 9605218461, jobId: "1ec983a0-ce5a-4871-a0ab-95350fb20cc9", placeVersion: 45,
      user: { id: 1, name: "Roblox", display: "Roblox", age: 6870, premium: true, team: null }, executor: "Byte 1.0.22", gameName: "Preview Place", uptime: 1290 });
    case "slow": return delay({ mem: [["GraphicsTexture", 512], ["Instances", 288], ["LuaHeap", 214], ["Script", 156], ["Animation", 72], ["Sounds", 44], ["Navigation", 18]],
      players: [{ id: 1, name: "Roblox", display: "Roblox", me: true }, { id: 156, name: "builderman", display: "Builderman", team: "Blue" }] });
    case "console": return delay(++previewLog < 2 ? { n: 4, items: [[1, "Loaded map", "MessageOutput", Date.now() / 1000], [2, "Remote throttled", "MessageWarning", Date.now() / 1000], [3, "Players: 12", "MessageInfo", Date.now() / 1000], [4, "attempt to index nil", "MessageError", Date.now() / 1000]] } : { n: 4, items: [] });
    case "children": return delay([["Workspace", "Workspace", 42], ["Players", "Players", 12], ["ReplicatedStorage", "ReplicatedStorage", 18], ["Lighting", "Lighting", 4]]);
    case "props": return delay([["FullName", "Workspace"], ["ClassName", "Workspace"], ["Gravity", 196.2]]);
    case "eval": return delay(196.2);
    default: return delay(null);
  }
}
