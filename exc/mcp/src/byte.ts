// Byte bridge: talks to the Byte module injected into Roblox.
//
// Byte's module polls %LOCALAPPDATA%\ByteInternal\Com\<pid>\txt.txt every
// 25 ms, compiles whatever lands there and runs it on the game thread with the
// full executor environment. We wrap each request so it reports back through
// writefile() into Workspace\byte-mcp\res\<id>.json, which we poll. No module
// changes needed, and nothing touches Roblox from outside the process.

import {
  existsSync,
  mkdirSync,
  readdirSync,
  readFileSync,
  renameSync,
  rmSync,
  statSync,
  writeFileSync,
  openSync,
  readSync,
  closeSync,
} from "node:fs";
import { join, resolve, relative, isAbsolute, dirname } from "node:path";
import { randomBytes } from "node:crypto";
import { listRobloxProcesses } from "./process.js";

const LOCAL = process.env.LOCALAPPDATA ?? "";
export const BYTE_ROOT = join(LOCAL, "ByteInternal");
export const COM_ROOT = join(BYTE_ROOT, "Com");
export const WORKSPACE = join(BYTE_ROOT, "Workspace");
export const AUTOEXEC = join(BYTE_ROOT, "AutoExecute");
const RES_DIR = join(WORKSPACE, "byte-mcp", "res");

function pidAlive(pid: number): boolean {
  try {
    process.kill(pid, 0);
    return true;
  } catch (e: any) {
    // EPERM = exists but we can't signal it (Hyperion-hardened). Still alive.
    return e?.code === "EPERM";
  }
}

export function attachedPids(): number[] {
  if (!existsSync(COM_ROOT)) return [];
  const out: number[] = [];
  for (const name of readdirSync(COM_ROOT)) {
    if (!/^\d+$/.test(name)) continue;
    const pid = Number(name);
    try {
      if (!statSync(join(COM_ROOT, name)).isDirectory()) continue;
    } catch {
      continue;
    }
    if (pidAlive(pid)) out.push(pid);
  }
  return out;
}

export function pickPid(pid?: number): number {
  const pids = attachedPids();
  if (pid !== undefined) {
    if (!pids.includes(pid))
      throw new Error(`Byte is not attached to pid ${pid}. Attached: ${pids.join(", ") || "none"}`);
    return pid;
  }
  if (pids.length === 0) {
    const running = listRobloxProcesses().filter((p) => /RobloxPlayerBeta/i.test(p.name));
    throw new Error(
      running.length
        ? "Roblox is running but Byte is not attached. Press Inject in Byte (or turn on auto inject) and try again."
        : "Roblox is not running. Open Roblox, join a game and attach Byte first."
    );
  }
  return pids[pids.length - 1];
}

// ---------- Lua serializer + wrapper ----------

// Pick a long-bracket level that does not occur in the text.
function longString(s: string): string {
  let eq = "";
  while (s.includes("]" + eq + "]")) eq += "=";
  // A leading newline right after [[ is eaten by Lua, so pad one.
  return "[" + eq + "[\n" + s + "]" + eq + "]";
}

const LUA_PRELUDE = String.raw`
local __H = game:GetService("HttpService")
local __mcp = getgenv().__bytemcp
-- rebuilt when the MCP's helper version changes, so fixes reach a running game
if not __mcp or __mcp.v ~= 2 then
  __mcp = { v = 2 }
  getgenv().__bytemcp = __mcp
  local function fullname(i)
    local ok, n = pcall(function() return i:GetFullName() end)
    if ok then return n end
    return tostring(i)
  end
  __mcp.path = fullname
  local function num(n)
    if n ~= n then return "nan" end
    if n == math.huge then return "inf" end
    if n == -math.huge then return "-inf" end
    if n % 1 == 0 then return n end
    return math.floor(n * 10000 + 0.5) / 10000
  end
  local ser
  ser = function(v, depth, seen, budget)
    local t = typeof(v)
    if t == "nil" or t == "boolean" or t == "string" then
      if t == "string" and #v > 20000 then return v:sub(1, 20000) .. "...<" .. #v .. " bytes>" end
      return v
    elseif t == "number" then return num(v)
    elseif t == "Instance" then
      return { ["$type"] = "Instance", class = v.ClassName, name = v.Name, path = fullname(v) }
    elseif t == "Vector3" then return { ["$type"] = t, x = num(v.X), y = num(v.Y), z = num(v.Z) }
    elseif t == "Vector2" then return { ["$type"] = t, x = num(v.X), y = num(v.Y) }
    elseif t == "CFrame" then
      local rx, ry, rz = v:ToOrientation()
      return { ["$type"] = t, x = num(v.X), y = num(v.Y), z = num(v.Z),
        rot = { num(math.deg(rx)), num(math.deg(ry)), num(math.deg(rz)) } }
    elseif t == "Color3" then
      return { ["$type"] = t, hex = "#" .. v:ToHex(), r = num(v.R), g = num(v.G), b = num(v.B) }
    elseif t == "UDim2" or t == "UDim" or t == "EnumItem" or t == "BrickColor" or t == "NumberRange"
      or t == "Rect" or t == "TweenInfo" or t == "Ray" or t == "Font" or t == "Enum" then
      return { ["$type"] = t, value = tostring(v) }
    elseif t == "function" then
      local info = ""
      pcall(function()
        local n = debug.info(v, "n")
        local s, l = debug.info(v, "sl")
        info = (n ~= "" and n or "anonymous") .. " @ " .. tostring(s) .. ":" .. tostring(l)
      end)
      local kind = (iscclosure and iscclosure(v)) and "C" or "Lua"
      return { ["$type"] = "function", kind = kind, info = info }
    elseif t == "table" then
      if seen[v] then return { ["$type"] = "cycle" } end
      if depth <= 0 then return { ["$type"] = "table", note = "max depth", size = #v } end
      seen[v] = true
      local out, n, isArr = {}, 0, true
      local count = 0
      for k in next, v do count += 1 if type(k) ~= "number" or k < 1 or k % 1 ~= 0 or k > #v then isArr = false end end
      if isArr then
        for i = 1, #v do
          if budget.n <= 0 then out[#out + 1] = "...<" .. (#v - i + 1) .. " more>" break end
          budget.n -= 1
          out[i] = ser(v[i], depth - 1, seen, budget)
        end
        if #out == 0 then out = { ["$type"] = "table", size = 0 } end
      else
        for k, val in next, v do
          if budget.n <= 0 then out["..."] = (count - n) .. " more keys" break end
          budget.n -= 1
          n += 1
          local key = type(k) == "string" and k or ("[" .. tostring(typeof(k) == "Instance" and fullname(k) or k) .. "]")
          out[key] = ser(val, depth - 1, seen, budget)
        end
      end
      seen[v] = nil
      return out
    else
      return { ["$type"] = t, value = tostring(v) }
    end
  end
  __mcp.ser = function(v, depth, budget) return ser(v, depth or 6, {}, { n = budget or 4000 }) end
  -- resolve "game.Workspace.Map" / "Workspace.Map" / "Players.LocalPlayer" style paths
  __mcp.resolve = function(p)
    if p == nil or p == "" or p == "game" then return game end
    local cur = game
    local parts = {}
    for seg in string.gmatch(p, "[^%.]+") do parts[#parts + 1] = seg end
    local i = 1
    if parts[1] == "game" then i = 2 end
    if parts[i] == "workspace" then cur = workspace i += 1 end
    while i <= #parts do
      local seg = parts[i]
      local nxt
      if cur == game then
        local ok, s = pcall(function() return game:GetService(seg) end)
        if ok and s then nxt = s end
      end
      if not nxt and seg == "LocalPlayer" and cur:IsA("Players") then nxt = cur.LocalPlayer end
      if not nxt then nxt = cur:FindFirstChild(seg) end
      -- names that contain dots: greedily join following segments
      if not nxt then
        local joined = seg
        for j = i + 1, #parts do
          joined = joined .. "." .. parts[j]
          local c = cur:FindFirstChild(joined)
          if c then nxt = c i = j break end
        end
      end
      -- properties that hold an Instance: Character, CurrentCamera, PrimaryPart ...
      if not nxt then
        local ok, v = pcall(function() return cur[seg] end)
        if ok and typeof(v) == "Instance" then nxt = v end
      end
      if not nxt then error("path not found: '" .. seg .. "' under " .. fullname(cur), 0) end
      cur = nxt
      i += 1
    end
    return cur
  end
end
`;

export function wrapLua(userCode: string, id: string, opts: { depth?: number; budget?: number } = {}): string {
  const depth = opts.depth ?? 6;
  const budget = opts.budget ?? 4000;
  return (
    LUA_PRELUDE +
    String.raw`
local __id = "${id}"
local __logs = {}
local __t0 = os.clock()
local function __log(kind, ...)
  local parts = table.pack(...)
  for i = 1, parts.n do parts[i] = tostring(parts[i]) end
  if #__logs < 500 then __logs[#__logs + 1] = kind .. ": " .. table.concat(parts, " ", 1, parts.n) end
end
local __genv = getgenv()
local __env = setmetatable({
  print = function(...) __log("print", ...) print(...) end,
  warn = function(...) __log("warn", ...) warn(...) end,
  resolve = __mcp.resolve,
  ser = __mcp.ser,
}, { __index = function(_, k) local v = __genv[k] if v == nil then v = getfenv(0)[k] end return v end,
     __newindex = function(_, k, v) __genv[k] = v end })
local function __finish(ok, payload)
  local res = { id = __id, ok = ok, logs = __logs, ms = math.floor((os.clock() - __t0) * 1000) }
  if ok then res.result = payload else res.error = tostring(payload) end
  local okj, json = pcall(__H.JSONEncode, __H, res)
  if not okj then
    json = __H:JSONEncode({ id = __id, ok = false, logs = __logs, error = "could not encode result: " .. tostring(json) })
  end
  -- the reader retries until the JSON parses, so a half-written file is fine
  writefile("byte-mcp/res/" .. __id .. ".json", json)
end
task.spawn(function()
  local fn, cerr = loadstring(${longString(userCode)}, "=byte-mcp")
  if not fn then return __finish(false, "compile error: " .. tostring(cerr)) end
  setfenv(fn, __env)
  local packed
  local ok, err = xpcall(function() packed = table.pack(fn()) end, function(e) return tostring(e) .. "\n" .. debug.traceback() end)
  if not ok then return __finish(false, err) end
  local okS, out = pcall(function()
    if packed.n == 0 then return nil end
    if packed.n == 1 then return __mcp.ser(packed[1], ${depth}, ${budget}) end
    local arr = {}
    for i = 1, packed.n do arr[i] = __mcp.ser(packed[i], ${depth}, ${budget}) end
    return arr
  end)
  if not okS then return __finish(false, "serialize error: " .. tostring(out)) end
  __finish(true, out)
end)
`
  );
}

// ---------- dispatch ----------

const sleep = (ms: number) => new Promise((r) => setTimeout(r, ms));

// One request in flight per pid: txt.txt is a single slot.
const chains = new Map<number, Promise<unknown>>();

async function writeSlot(pid: number, script: string) {
  const dir = join(COM_ROOT, String(pid));
  mkdirSync(dir, { recursive: true });
  const slot = join(dir, "txt.txt");
  // Wait for the module to drain anything still pending (launcher or us).
  const deadline = Date.now() + 4000;
  while (Date.now() < deadline) {
    try {
      if (!existsSync(slot) || statSync(slot).size === 0) break;
    } catch {
      break;
    }
    await sleep(25);
  }
  const tmp = join(dir, `txt.txt.mcp${process.pid}`);
  writeFileSync(tmp, script, "utf8");
  renameSync(tmp, slot);
}

export interface ExecResult {
  ok: boolean;
  result?: unknown;
  error?: string;
  logs: string[];
  ms?: number;
  pid: number;
}

export async function runLua(
  code: string,
  opts: { pid?: number; timeoutMs?: number; depth?: number; budget?: number } = {}
): Promise<ExecResult> {
  const pid = pickPid(opts.pid);
  const prev = chains.get(pid) ?? Promise.resolve();
  const job = prev.catch(() => {}).then(() => runOne(pid, code, opts));
  chains.set(pid, job);
  return job;
}

// The module logs "still waiting for WHSJ" every ~5 s while Roblox has no game
// loaded (home screen). Scripts sent then are queued and all fire at once on
// the next join, so we refuse early instead of stacking them up.
export function inMenu(): boolean {
  const f = join(BYTE_ROOT, "byte_debug.log");
  try {
    const st = statSync(f);
    if (Date.now() - st.mtimeMs > 30000) return false;
    const n = Math.min(st.size, 6000);
    const fd = openSync(f, "r");
    const buf = Buffer.alloc(n);
    readSync(fd, buf, 0, n, st.size - n);
    closeSync(fd);
    const lines = buf.toString("utf8").split(/\r?\n/).filter((l) => l.includes("TeleportHandler"));
    return lines.length > 0 && /still waiting for WHSJ/.test(lines[lines.length - 1]);
  } catch {
    return false;
  }
}

let lastSweep = 0;
function sweepResults() {
  if (Date.now() - lastSweep < 60000) return;
  lastSweep = Date.now();
  try {
    for (const n of readdirSync(RES_DIR)) {
      const p = join(RES_DIR, n);
      if (Date.now() - statSync(p).mtimeMs > 10 * 60000) rmSync(p, { force: true });
    }
  } catch {}
}

async function runOne(
  pid: number,
  code: string,
  opts: { timeoutMs?: number; depth?: number; budget?: number }
): Promise<ExecResult> {
  if (inMenu())
    throw new Error("Roblox is on the home screen (no game loaded), so Byte can't run scripts yet. Join a game and try again.");
  mkdirSync(RES_DIR, { recursive: true });
  sweepResults();
  const id = Date.now().toString(36) + randomBytes(4).toString("hex");
  const resFile = join(RES_DIR, id + ".json");
  await writeSlot(pid, wrapLua(code, id, opts));
  const timeout = opts.timeoutMs ?? 15000;
  const deadline = Date.now() + timeout;
  while (Date.now() < deadline) {
    await sleep(40);
    if (!existsSync(resFile)) continue;
    let raw: string;
    try {
      raw = readFileSync(resFile, "utf8");
      JSON.parse(raw);
    } catch {
      continue; // still being written
    }
    try {
      rmSync(resFile);
    } catch {}
    const r = JSON.parse(raw);
    return { ok: !!r.ok, result: r.result, error: r.error, logs: r.logs ?? [], ms: r.ms, pid };
  }
  if (!attachedPids().includes(pid)) throw new Error(`Roblox pid ${pid} closed or Byte detached while waiting.`);
  throw new Error(
    `No reply from Byte within ${timeout} ms. Most likely you are on the Roblox home screen (scripts only run inside a game), ` +
      `the Byte license session is not live, or the script yields longer than the timeout (raise timeout_ms).`
  );
}

// Byte's own output pane: out.log lines "LEVEL|message".
export function readOutLog(pid: number, tailBytes = 64 * 1024): string {
  const f = join(COM_ROOT, String(pid), "out.log");
  if (!existsSync(f)) return "";
  const size = statSync(f).size;
  const start = Math.max(0, size - tailBytes);
  const fd = openSync(f, "r");
  try {
    const buf = Buffer.alloc(size - start);
    readSync(fd, buf, 0, buf.length, start);
    return buf.toString("utf8");
  } finally {
    closeSync(fd);
  }
}

// ---------- workspace + Byte folders on disk ----------

// Files any connected AI must never read: license keys, session tokens,
// Roblox cookies. Prompt injection from game content could otherwise ask for them.
const SECRET_NAMES = new Set([
  "auth.txt",
  "launcher-key.txt",
  "account.json",
  "discord-link.json",
  "robloxcookies.dat",
  "mcp-token.txt",
]);

export function isSecretPath(p: string): boolean {
  const lower = p.toLowerCase();
  const base = lower.split(/[\\/]/).pop() ?? "";
  if (SECRET_NAMES.has(base)) return true;
  if (lower.includes("\\webview2\\") || lower.includes("\\uiprofile\\")) return true;
  if (lower.includes("\\roblox\\localstorage\\")) return true;
  return false;
}

export function insideRoot(root: string, p: string): string {
  const full = isAbsolute(p) ? resolve(p) : resolve(root, p);
  const rel = relative(root, full);
  if (rel.startsWith("..") || isAbsolute(rel)) throw new Error(`Path escapes ${root}`);
  if (isSecretPath(full)) throw new Error("That file holds credentials and is off limits.");
  return full;
}

export function listDir(root: string, sub = "", recursive = false, limit = 500) {
  const base = insideRoot(root, sub);
  const out: { path: string; dir: boolean; size: number; modified: string }[] = [];
  const walk = (d: string) => {
    for (const name of readdirSync(d)) {
      if (out.length >= limit) return;
      const p = join(d, name);
      if (isSecretPath(p)) continue;
      let st;
      try {
        st = statSync(p);
      } catch {
        continue;
      }
      out.push({ path: relative(root, p), dir: st.isDirectory(), size: st.size, modified: st.mtime.toISOString() });
      if (recursive && st.isDirectory() && !/byte-mcp[\\/]res$/.test(p)) walk(p);
    }
  };
  walk(base);
  return out;
}

export function readText(root: string, p: string, maxBytes = 512 * 1024) {
  const f = insideRoot(root, p);
  const size = statSync(f).size;
  const fd = openSync(f, "r");
  try {
    const buf = Buffer.alloc(Math.min(size, maxBytes));
    readSync(fd, buf, 0, buf.length, 0);
    return { path: f, size, truncated: size > maxBytes, content: buf.toString("utf8") };
  } finally {
    closeSync(fd);
  }
}

export function writeText(root: string, p: string, content: string) {
  const f = insideRoot(root, p);
  mkdirSync(dirname(f), { recursive: true });
  writeFileSync(f, content, "utf8");
  return { path: f, bytes: Buffer.byteLength(content) };
}
