// Performance boost, in three layers:
//   In game  client-side tweaks that cut what Roblox renders and simulates.
//            Every change records the original value and is restored
//            exactly when its switch is turned off.
//   Windows  how the OS treats Roblox (priority, power throttling, power
//            plan, GPU choice), applied natively by Byte.exe; see
//            ByteUI/SystemBoost.cpp.
//   Server   ping is mostly distance to the server, so the one honest lever
//            is joining a closer one: list this game's public servers and
//            offer the lowest-ping one.

import { $, $$ } from "./dom.js";
import { store } from "./store.js";
import { on } from "./bus.js";
import { initSeg, setSeg } from "./seg.js";
import { toast } from "./toast.js";
import { bridgeGet, bridgePut } from "./bridge.js";

const KEY = "boost";
export const OPTIONS = [
  { id: "lowGraphics", label: "Low graphics", desc: "Lowest render quality level." },
  { id: "noShadows", label: "No shadows", desc: "Turns off global shadows." },
  { id: "noPostFx", label: "No post-processing", desc: "Bloom, blur, sun rays, depth of field, colour correction." },
  { id: "noParticles", label: "No particles", desc: "Particles, trails, beams, smoke, fire and sparkles, including new ones." },
  { id: "noTextures", label: "No textures", desc: "Hides decals and textures, including new ones." },
  { id: "flatMaterials", label: "Flat materials", desc: "Every part becomes smooth plastic with no reflections." },
  { id: "liteTerrain", label: "Lite terrain", desc: "No grass decoration, flat still water." },
];

// Installed once per game session; keeps originals so everything reverts.
const MODULE = `
local env = getgenv()
if env.__byteBoost then return env.__byteBoost end
local Lighting, Workspace = game:GetService("Lighting"), workspace
local B = { state = {}, orig = setmetatable({}, { __mode = "k" }), conns = {} }

local function remember(inst, prop)
  local o = B.orig[inst]
  if not o then o = {}; B.orig[inst] = o end
  if o[prop] == nil then o[prop] = inst[prop] end
end
local function setp(inst, prop, value) pcall(function() remember(inst, prop); inst[prop] = value end) end
local function restore(filter)
  for inst, props in pairs(B.orig) do
    for prop, value in pairs(props) do
      if filter(inst, prop) then pcall(function() inst[prop] = value end); props[prop] = nil end
    end
  end
end
local function watch(key, fn)
  if B.conns[key] then return end
  B.conns[key] = Workspace.DescendantAdded:Connect(function(d) task.defer(fn, d) end)
end
local function unwatch(key) if B.conns[key] then B.conns[key]:Disconnect(); B.conns[key] = nil end end
local function each(root, fn)
  for i, d in ipairs(root:GetDescendants()) do fn(d); if i % 4000 == 0 then task.wait() end end
end

local POSTFX = { BloomEffect = true, BlurEffect = true, SunRaysEffect = true, DepthOfFieldEffect = true, ColorCorrectionEffect = true }
local PARTICLES = { ParticleEmitter = true, Trail = true, Beam = true, Smoke = true, Fire = true, Sparkles = true }

local apply = {
  lowGraphics = function(on)
    if on then
      pcall(function() remember(settings().Rendering, "QualityLevel"); settings().Rendering.QualityLevel = Enum.QualityLevel.Level01 end)
    else restore(function(i, p) return p == "QualityLevel" end) end
  end,
  noShadows = function(on)
    if on then setp(Lighting, "GlobalShadows", false) else restore(function(i, p) return i == Lighting and p == "GlobalShadows" end) end
  end,
  noPostFx = function(on)
    local function off(d) if POSTFX[d.ClassName] then setp(d, "Enabled", false) end end
    if on then
      each(Lighting, off); local cam = Workspace.CurrentCamera; if cam then each(cam, off) end
      if not B.conns.postfx then B.conns.postfx = Lighting.DescendantAdded:Connect(function(d) task.defer(off, d) end) end
    else
      if B.conns.postfx then B.conns.postfx:Disconnect(); B.conns.postfx = nil end
      restore(function(i, p) return p == "Enabled" and POSTFX[i.ClassName] end)
    end
  end,
  noParticles = function(on)
    local function off(d) if PARTICLES[d.ClassName] then setp(d, "Enabled", false) end end
    if on then each(Workspace, off); watch("particles", off)
    else unwatch("particles"); restore(function(i, p) return p == "Enabled" and PARTICLES[i.ClassName] end) end
  end,
  noTextures = function(on)
    local function off(d) if d:IsA("Decal") then setp(d, "Transparency", 1) end end
    if on then each(Workspace, off); watch("textures", off)
    else unwatch("textures"); restore(function(i, p) return p == "Transparency" and i:IsA("Decal") end) end
  end,
  flatMaterials = function(on)
    local function flat(d) if d:IsA("BasePart") then setp(d, "Material", Enum.Material.SmoothPlastic); setp(d, "Reflectance", 0) end end
    if on then each(Workspace, flat); watch("materials", flat)
    else unwatch("materials"); restore(function(i, p) return (p == "Material" or p == "Reflectance") and i:IsA("BasePart") end) end
  end,
  liteTerrain = function(on)
    local t = Workspace:FindFirstChildOfClass("Terrain")
    if not t then return end
    if on then setp(t, "Decoration", false); setp(t, "WaterWaveSize", 0); setp(t, "WaterWaveSpeed", 0); setp(t, "WaterReflectance", 0)
    else restore(function(i) return i == t end) end
  end,
}

function B.set(key, on)
  local fn = apply[key]
  if not fn then error("unknown option " .. tostring(key)) end
  fn(on); B.state[key] = on or nil
  return B.state
end
function B.cap(n)
  if setfpscap then setfpscap(n) end
  B.state.fpsCap = n
  return B.state
end
env.__byteBoost = B
return B
`;

function q(body) {
  return `local B = (function() ${MODULE} end)()\n${body}`;
}

let runQuery = null;
let attached = false;

function prefs() {
  const p = store.get(KEY, {});
  return p && typeof p === "object" ? p : {};
}

function save(p) {
  store.set(KEY, p);
}

function syncSwitches(p = prefs()) {
  for (const o of OPTIONS) {
    const sw = $(`#boost-${o.id}`);
    if (!sw) continue;
    sw.classList.toggle("on", !!p[o.id]);
    sw.setAttribute("aria-checked", String(!!p[o.id]));
  }
  setSeg($("#seg-fpscap"), String(p.fpsCap ?? 0));
}

async function setOption(id, value) {
  const p = prefs();
  p[id] = value;
  save(p);
  syncSwitches(p);
  if (!attached || !runQuery) return;
  try {
    await runQuery(q(`return B.set(${JSON.stringify(id)}, ${value ? "true" : "false"})`));
  } catch (e) {
    toast(`Boost: ${e.message}`, "err", 3200);
  }
}

async function setCap(n) {
  const p = prefs();
  p.fpsCap = n;
  save(p);
  if (!attached || !runQuery) return;
  try { await runQuery(q(`return B.cap(${Number(n) | 0})`)); } catch (e) { toast(`Boost: ${e.message}`, "err", 3200); }
}

// Re-apply the saved choices to a fresh game session.
async function applySaved() {
  const p = prefs();
  const enabled = OPTIONS.filter((o) => p[o.id]).map((o) => o.id);
  const lines = enabled.map((id) => `B.set(${JSON.stringify(id)}, true)`);
  if (p.fpsCap != null) lines.push(`B.cap(${Number(p.fpsCap) | 0})`);
  if (!lines.length) return;
  try { await runQuery(q(lines.join("\n") + "\nreturn B.state")); } catch { }
}

// ---------- Windows ----------

let sys = null;

const POWER_DESC = {
  ultimate: "Using the Ultimate Performance plan while Roblox is open.",
  high: "Using your fastest power plan while Roblox is open.",
  overlay: "Using the Best Performance power mode while Roblox is open.",
  already: "Your power plan is already at maximum performance, so nothing needs to change.",
};

function renderSys() {
  if (!sys) return;
  const set = (id, on) => { const s = $(id); if (s) { s.classList.toggle("on", !!on); s.setAttribute("aria-checked", String(!!on)); } };
  setSeg($("#seg-sysprio"), sys.priority);
  set("#sys-throttle", sys.throttle);
  set("#sys-power", sys.power);
  set("#sys-gpu", sys.gpu);

  const pdesc = $("#desc-sys-power");
  if (pdesc) {
    pdesc.textContent = POWER_DESC[sys.powerMode]
      || (sys.powerAlready ? POWER_DESC.already
      : sys.powerAvailable ? "Switches Windows to its fastest power plan while Roblox is open, then back to yours."
      : "This PC exposes no faster power plan to switch to.");
  }
  const gdesc = $("#desc-sys-gpu");
  const gpus = Array.isArray(sys.gpus) ? sys.gpus : [];
  if (gdesc) gdesc.textContent = gpus.length > 1
    ? `Runs Roblox on your high-performance GPU (${gpus.length} found). Takes effect the next time Roblox starts.`
    : `Only one graphics card found${gpus[0] ? ` (${gpus[0]})` : ""}, so there is nothing to switch.`;
  $("#sys-gpu")?.toggleAttribute("disabled", gpus.length <= 1 && !sys.gpu);

  const st = $("#sys-status");
  if (st) st.textContent = sys.roblox ? `${sys.tuned} of ${sys.roblox} Roblox ${sys.roblox === 1 ? "window" : "windows"} tuned` : "Roblox not running";
}

async function loadSys() {
  const r = await bridgeGet("/boost/system");
  if (r?.ok) { sys = r; renderSys(); }
}

async function putSys(patch) {
  const r = await bridgePut("/boost/system", patch);
  if (r?.ok) { sys = r; renderSys(); return true; }
  toast("Byte could not change that Windows setting.", "err");
  return false;
}

// ---------- Server ----------

const FIND_SERVER = `
local H = game:GetService("HttpService")
local url = "https://games.roblox.com/v1/games/" .. game.PlaceId .. "/servers/Public?sortOrder=Asc&excludeFullGames=true&limit=100"
local ok, body = pcall(game.HttpGet, game, url)
if not ok then error("could not reach Roblox's server list") end
local data = H:JSONDecode(body).data or {}
local best, count = nil, 0
for _, s in ipairs(data) do
  if s.id ~= game.JobId and type(s.ping) == "number" and (s.playing or 0) < (s.maxPlayers or 0) then
    count += 1
    if not best or s.ping < best.ping then best = s end
  end
end
local here
pcall(function() here = math.floor(game:GetService("Stats").Network.ServerStatsItem["Data Ping"]:GetValue()) end)
return { best = best and { id = best.id, ping = best.ping, playing = best.playing, max = best.maxPlayers } or nil, count = count, total = #data, here = here }`;

let bestServer = null;

async function findServer() {
  const status = $("#srv-status");
  const join = $("#srv-join");
  if (!attached || !runQuery) { toast("Attach Byte to a game first.", "warn"); return; }
  const btn = $("#srv-find");
  btn?.classList.add("loading");
  join.hidden = true;
  bestServer = null;
  try {
    const r = await runQuery(FIND_SERVER);
    if (!r?.best) {
      status.textContent = !r?.total ? "This game has no other public servers right now, so you are already on the only one."
        : "No other server with a free slot reported a ping.";
      return;
    }
    bestServer = r.best;
    const now = Number.isFinite(r.here) ? `You have ${r.here} ms here. ` : "";
    const gain = Number.isFinite(r.here) && r.best.ping >= r.here;
    status.textContent = `${now}Best of ${r.count} servers: ${r.best.ping} ms, ${r.best.playing}/${r.best.max} players.` + (gain ? " Not lower than yours, so staying is fine." : "");
    join.hidden = gain;
  } catch (e) {
    status.textContent = `Could not check servers: ${e.message}`;
  } finally {
    btn?.classList.remove("loading");
  }
}

async function joinServer() {
  if (!bestServer || !runQuery) return;
  try {
    await runQuery(`game:GetService("TeleportService"):TeleportToPlaceInstance(game.PlaceId, ${JSON.stringify(bestServer.id)}, game:GetService("Players").LocalPlayer)
return true`);
    toast("Joining the faster server…", "ok", 2400);
  } catch (e) { toast(`Teleport failed: ${e.message}`, "err", 3200); }
}

function render() {
  const host = $("#boost-list");
  if (!host) return;
  host.innerHTML = OPTIONS.map((o) => `
    <div class="setting-row">
      <div class="sr-text"><div class="label" id="lbl-boost-${o.id}">${o.label}</div><div class="desc">${o.desc}</div></div>
      <div class="action"><button class="switch" id="boost-${o.id}" data-boost="${o.id}" role="switch" aria-checked="false" aria-labelledby="lbl-boost-${o.id}"><span class="knob"></span></button></div>
    </div>`).join("");
}

export function initBoost(query) {
  runQuery = query;
  render();
  $("#boost-list")?.addEventListener("click", (e) => {
    const sw = e.target.closest("[data-boost]");
    if (sw) setOption(sw.dataset.boost, !sw.classList.contains("on"));
  });
  initSeg($("#seg-fpscap"), String(prefs().fpsCap ?? 0), (v) => setCap(Number(v)));
  $("#boost-all")?.addEventListener("click", async () => {
    const gpu = Array.isArray(sys?.gpus) && sys.gpus.length > 1;
    await putSys({ priority: "high", throttle: true, power: true, gpu });
    for (const o of OPTIONS) if (!prefs()[o.id]) await setOption(o.id, true);
    toast("Everything boosted.", "ok", 1600);
  });
  $("#boost-none")?.addEventListener("click", async () => {
    await putSys({ priority: "normal", throttle: false, power: false, gpu: false });
    for (const o of OPTIONS) if (prefs()[o.id]) await setOption(o.id, false);
    toast("Restored Roblox and Windows to how they were.", "ok", 1800);
  });

  initSeg($("#seg-sysprio"), "normal", (v) => putSys({ priority: v }));
  for (const k of ["throttle", "power", "gpu"])
    $(`#sys-${k}`)?.addEventListener("click", (e) => putSys({ [k]: !e.currentTarget.classList.contains("on") }));
  $("#srv-find")?.addEventListener("click", findServer);
  $("#srv-join")?.addEventListener("click", joinServer);
  loadSys();
  setInterval(() => { if (!document.hidden && $(".page.active[data-page=dashboard]")) loadSys(); }, 5000);
  on("session", (s) => {
    const now = s.kind === "attached";
    if (now && !attached) { attached = true; setTimeout(applySaved, 4000); }
    else if (!now) attached = false;
  });
  syncSwitches();
}
