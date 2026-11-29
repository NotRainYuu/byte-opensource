// In-game tools. Every one of these runs Luau inside Roblox through Byte
// (see byte.ts) and returns structured JSON. Needs: Roblox in a game, Byte
// attached, license session live.

import { z } from "zod";
import { execFile } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, writeFileSync, statSync, readdirSync } from "node:fs";
import { join } from "node:path";
import {
  attachedPids,
  runLua,
  readOutLog,
  pickPid,
  BYTE_ROOT,
  WORKSPACE,
  AUTOEXEC,
  listDir,
  readText,
  writeText,
  insideRoot,
} from "./byte.js";
import { listRobloxProcesses } from "./process.js";

export interface Tool {
  name: string;
  description: string;
  schema: z.ZodObject<any>;
  handler: (a: any) => Promise<any>;
}

// Pass tool arguments into Lua as a decoded JSON table `A`.
function withArgs(args: unknown, body: string): string {
  const json = JSON.stringify(args ?? {});
  let eq = "";
  while (json.includes("]" + eq + "]")) eq += "=";
  return `local A = game:GetService("HttpService"):JSONDecode([${eq}[${json}]${eq}])\n${body}`;
}

async function lua(code: string, args: unknown, opts: { pid?: number; timeoutMs?: number; depth?: number; budget?: number } = {}) {
  const r = await runLua(withArgs(args, code), opts);
  if (!r.ok) throw new Error(r.error ?? "script failed");
  if (r.logs.length) return { ...(r.result as any), _logs: r.logs };
  return r.result;
}

const pidArg = z.number().int().positive().optional().describe("Roblox pid. Omit to use the most recently attached client.");

// ---------- Roblox API dump (for full property lists) ----------

const CACHE_DIR = join(BYTE_ROOT, "byte-mcp-cache");
const DUMP_URL = "https://raw.githubusercontent.com/MaximumADHD/Roblox-Client-Tracker/roblox/Mini-API-Dump.json";
let classProps: Map<string, { super: string; props: string[] }> | null = null;

async function loadApiDump() {
  if (classProps) return classProps;
  mkdirSync(CACHE_DIR, { recursive: true });
  const file = join(CACHE_DIR, "api-dump.json");
  let raw: string | null = null;
  const fresh = existsSync(file) && Date.now() - statSync(file).mtimeMs < 3 * 86400_000;
  if (!fresh) {
    try {
      const res = await fetch(DUMP_URL);
      if (res.ok) {
        raw = await res.text();
        writeFileSync(file, raw);
      }
    } catch {}
  }
  if (!raw && existsSync(file)) raw = readFileSync(file, "utf8");
  const map = new Map<string, { super: string; props: string[] }>();
  if (raw) {
    const dump = JSON.parse(raw);
    for (const c of dump.Classes ?? []) {
      const props: string[] = [];
      for (const m of c.Members ?? []) {
        if (m.MemberType !== "Property") continue;
        const tags: string[] = m.Tags ?? [];
        if (tags.includes("Deprecated")) continue;
        props.push(m.Name);
      }
      map.set(c.Name, { super: c.Superclass, props });
    }
  }
  classProps = map;
  return map;
}

async function propsFor(className: string): Promise<string[]> {
  const map = await loadApiDump();
  const out: string[] = [];
  let c: string | undefined = className;
  const seen = new Set<string>();
  while (c && map.has(c) && !seen.has(c)) {
    seen.add(c);
    const e: { super: string; props: string[] } = map.get(c)!;
    for (const p of e.props) if (!out.includes(p)) out.push(p);
    c = e.super;
  }
  return out;
}

// ---------- screenshot ----------

const SHOT_PS = String.raw`
param([int]$TargetPid, [int]$MaxW)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class W {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, System.Text.StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  public static IntPtr Find(uint want) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p);
      if (p != want || !IsWindowVisible(h)) return true;
      var sb = new System.Text.StringBuilder(64); GetClassName(h, sb, 64);
      if (sb.ToString() == "WINDOWSCLIENT") { found = h; return false; } return true; }, IntPtr.Zero);
    return found;
  }
}
"@
[W]::SetProcessDPIAware() | Out-Null
$h = [W]::Find([uint32]$TargetPid)
if ($h -eq [IntPtr]::Zero) { Write-Error "no Roblox window for pid $TargetPid"; exit 2 }
$r = New-Object W+RECT; [W]::GetClientRect($h, [ref]$r) | Out-Null
$w = $r.R - $r.L; $hh = $r.B - $r.T
if ($w -le 0 -or $hh -le 0) { Write-Error "Roblox window is minimized"; exit 3 }
$bmp = New-Object System.Drawing.Bitmap $w, $hh
$g = [System.Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc()
[W]::PrintWindow($h, $dc, 3) | Out-Null
$g.ReleaseHdc($dc); $g.Dispose()
if ($w -gt $MaxW) {
  $nh = [int]($hh * $MaxW / $w)
  $s = New-Object System.Drawing.Bitmap $MaxW, $nh
  $g2 = [System.Drawing.Graphics]::FromImage($s)
  $g2.InterpolationMode = 'HighQualityBicubic'; $g2.DrawImage($bmp, 0, 0, $MaxW, $nh); $g2.Dispose()
  $bmp.Dispose(); $bmp = $s
}
$ms = New-Object System.IO.MemoryStream
$bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Jpeg)
[Convert]::ToBase64String($ms.ToArray())
`;

function screenshot(pid: number, maxWidth: number): Promise<string> {
  mkdirSync(CACHE_DIR, { recursive: true });
  const script = join(CACHE_DIR, "shot.ps1");
  writeFileSync(script, SHOT_PS);
  return new Promise((resolve, reject) => {
    execFile(
      "powershell.exe",
      ["-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", script, "-TargetPid", String(pid), "-MaxW", String(maxWidth)],
      { maxBuffer: 64 * 1024 * 1024, windowsHide: true, timeout: 20000 },
      (err, stdout, stderr) => {
        if (err) return reject(new Error((stderr || err.message).trim()));
        resolve(stdout.trim());
      }
    );
  });
}

// ---------- tool list ----------

export const gameTools: Tool[] = [
  {
    name: "byte_status",
    description:
      "START HERE. Shows whether Roblox is running, which clients Byte is attached to, and whether scripts actually run (probes the live game: place, job, local player). Call this first and whenever another in-game tool fails.",
    schema: z.object({ pid: pidArg }),
    handler: async (a) => {
      const procs = listRobloxProcesses();
      const roblox = procs.filter((p) => /RobloxPlayerBeta/i.test(p.name)).map((p) => p.pid);
      const attached = attachedPids();
      const out: any = { robloxPids: roblox, byteAttached: attached, byteFolder: BYTE_ROOT };
      if (!attached.length) {
        out.ready = false;
        out.hint = roblox.length ? "Roblox is open but Byte is not attached. Inject from the Byte app." : "Open Roblox, join a game, attach Byte.";
        return out;
      }
      try {
        out.game = await lua(
          `local p = game:GetService("Players").LocalPlayer
           return { placeId = game.PlaceId, gameId = game.GameId, jobId = game.JobId, placeVersion = game.PlaceVersion,
             localPlayer = p and p.Name, userId = p and p.UserId, players = #game:GetService("Players"):GetPlayers(),
             executor = identifyexecutor and table.concat({identifyexecutor()}, " ") or "Byte",
             identity = getthreadidentity and getthreadidentity() }`,
          {},
          { pid: a.pid, timeoutMs: 4000 }
        );
        out.ready = true;
      } catch (e: any) {
        out.ready = false;
        out.hint = e.message;
      }
      return out;
    },
  },

  {
    name: "run_lua",
    description:
      "Run arbitrary Luau inside the live Roblox game with Byte's full executor environment (getgc, getsenv, hookfunction, hookmetamethod, getconnections, decompile, firesignal-style helpers, Drawing, request, filesystem, etc). `return` values come back as JSON (Instances become {class,name,path}). print/warn output is captured into _logs. Helpers available in scope: resolve('Workspace.Map.Part') -> Instance, ser(value, depth) -> JSON-safe table. Globals you assign persist across calls (stored in getgenv()). The script may yield (task.wait); raise timeout_ms for long jobs.",
    schema: z.object({
      code: z.string().describe("Luau source. Use `return` to send data back."),
      timeout_ms: z.number().int().positive().max(300000).optional().describe("Default 15000."),
      depth: z.number().int().min(1).max(12).optional().describe("Max table depth when serializing the return value. Default 6."),
      pid: pidArg,
    }),
    handler: async (a) => {
      const r = await runLua(a.code, { pid: a.pid, timeoutMs: a.timeout_ms, depth: a.depth });
      return r;
    },
  },

  {
    name: "game_overview",
    description:
      "Snapshot of the current game: place/universe ids, place name, server job id, every player with team/health/position, local character state, camera, and the top-level children of key services. Good first look after joining a game.",
    schema: z.object({ pid: pidArg }),
    handler: async (a) => {
      const res: any = await lua(
        `local P = game:GetService("Players")
         local lp = P.LocalPlayer
         local function charinfo(pl)
           local c = pl.Character
           if not c then return nil end
           local h = c:FindFirstChildOfClass("Humanoid")
           local r = c:FindFirstChild("HumanoidRootPart") or c.PrimaryPart
           return { health = h and h.Health, maxHealth = h and h.MaxHealth, walkSpeed = h and h.WalkSpeed,
             jumpPower = h and (h.UseJumpPower and h.JumpPower or h.JumpHeight), state = h and tostring(h:GetState()),
             position = r and r.Position }
         end
         local players = {}
         for _, pl in ipairs(P:GetPlayers()) do
           players[#players+1] = { name = pl.Name, display = pl.DisplayName, userId = pl.UserId,
             team = pl.Team and pl.Team.Name, character = charinfo(pl) }
         end
         local function kids(s, n)
           local t = {}
           for i, c in ipairs(s:GetChildren()) do if i > n then t[#t+1] = "..." break end t[#t+1] = c.Name .. " (" .. c.ClassName .. ")" end
           return t
         end
         local name
         pcall(function() name = game:GetService("MarketplaceService"):GetProductInfo(game.PlaceId).Name end)
         local cam = workspace.CurrentCamera
         return { placeId = game.PlaceId, gameId = game.GameId, placeName = name, jobId = game.JobId,
           placeVersion = game.PlaceVersion, maxPlayers = P.MaxPlayers, localPlayer = lp and lp.Name,
           players = players,
           camera = cam and { cframe = cam.CFrame, fov = cam.FieldOfView, subject = cam.CameraSubject },
           workspace = kids(workspace, 60),
           replicatedStorage = kids(game:GetService("ReplicatedStorage"), 60),
           localPlayerGui = lp and lp:FindFirstChild("PlayerGui") and kids(lp.PlayerGui, 40),
           starterGui = kids(game:GetService("StarterGui"), 40) }`,
        {},
        { pid: a.pid, depth: 5 }
      );
      return res;
    },
  },

  {
    name: "explore",
    description:
      "Walk the instance tree from a path (e.g. 'Workspace', 'ReplicatedStorage.Remotes', 'Players.LocalPlayer.PlayerGui'). Returns name/class/child count per node up to `depth` levels. Includes nil-parented instances when path is 'nil'.",
    schema: z.object({
      path: z.string().optional().describe("Instance path. Default 'game'. Use 'nil' for getnilinstances()."),
      depth: z.number().int().min(1).max(5).optional().describe("Default 2."),
      max_children: z.number().int().min(1).max(500).optional().describe("Per node. Default 60."),
      pid: pidArg,
    }),
    handler: async (a) =>
      lua(
        `local depth, maxc = A.depth or 2, A.max_children or 60
         local function node(i, d)
           local ch = i:GetChildren()
           local n = { name = i.Name, class = i.ClassName, children = #ch }
           if d > 0 and #ch > 0 then
             n.kids = {}
             for k, c in ipairs(ch) do
               if k > maxc then n.kids[#n.kids+1] = { name = "...", more = #ch - maxc } break end
               n.kids[#n.kids+1] = node(c, d - 1)
             end
           end
           return n
         end
         if A.path == "nil" then
           local list = {}
           for k, i in ipairs(getnilinstances()) do if k > maxc then break end list[#list+1] = node(i, depth - 1) end
           return { path = "nil", count = #getnilinstances(), kids = list }
         end
         local root = resolve(A.path)
         local r = node(root, depth)
         r.path = root:GetFullName()
         return r`,
        a,
        { pid: a.pid, depth: 14, budget: 8000 }
      ),
  },

  {
    name: "inspect",
    description:
      "Read every property of an instance (full list from the Roblox API dump, hidden properties via gethiddenproperty), plus attributes, CollectionService tags, children and, for scripts, basic script info. Use `properties` to read only specific ones.",
    schema: z.object({
      path: z.string(),
      properties: z.array(z.string()).optional(),
      pid: pidArg,
    }),
    handler: async (a) => {
      const cls: any = await lua(`return { class = resolve(A.path).ClassName }`, a, { pid: a.pid });
      const names = a.properties?.length ? a.properties : await propsFor(cls.class);
      return lua(
        `local i = resolve(A.path)
         local props, hidden, failed = {}, {}, {}
         for _, n in ipairs(A.names) do
           local ok, v = pcall(function() return i[n] end)
           if ok then props[n] = ser(v, 2)
           elseif gethiddenproperty then
             local ok2, v2 = pcall(gethiddenproperty, i, n)
             if ok2 then hidden[n] = ser(v2, 2) else failed[#failed+1] = n end
           else failed[#failed+1] = n end
         end
         local attrs = {}
         for k, v in pairs(i:GetAttributes()) do attrs[k] = ser(v, 2) end
         local tags = game:GetService("CollectionService"):GetTags(i)
         local kids = {}
         for k, c in ipairs(i:GetChildren()) do if k > 80 then kids[#kids+1] = "..." break end kids[#kids+1] = c.Name .. " (" .. c.ClassName .. ")" end
         local out = { path = i:GetFullName(), class = i.ClassName, properties = props, hiddenProperties = hidden,
           unreadable = failed, attributes = attrs, tags = tags, children = kids }
         if i:IsA("LuaSourceContainer") then
           out.script = { hash = getscripthash and select(2, pcall(getscripthash, i)) or nil,
             running = i:IsA("BaseScript") and not i.Disabled or nil }
         end
         return out`,
        { path: a.path, names },
        { pid: a.pid, depth: 5, budget: 8000 }
      );
    },
  },

  {
    name: "find_instances",
    description:
      "Search descendants of a root for instances by name (substring, case-insensitive, or a Lua pattern if `pattern` is true), exact ClassName, IsA type, attribute name, or tag. Returns paths. Use this to locate coins, NPCs, remotes, GUIs, values etc.",
    schema: z.object({
      root: z.string().optional().describe("Default 'game'."),
      name: z.string().optional(),
      pattern: z.boolean().optional(),
      class: z.string().optional().describe("Exact ClassName."),
      is_a: z.string().optional().describe("IsA() check, e.g. 'BasePart', 'ValueBase', 'GuiObject'."),
      attribute: z.string().optional(),
      tag: z.string().optional(),
      limit: z.number().int().min(1).max(2000).optional().describe("Default 200."),
      pid: pidArg,
    }),
    handler: async (a) =>
      lua(
        `local root = resolve(A.root)
         local limit = A.limit or 200
         local needle = A.name and (A.pattern and A.name or A.name:lower())
         local hits, scanned = {}, 0
         local list = A.tag and game:GetService("CollectionService"):GetTagged(A.tag) or root:GetDescendants()
         for _, d in ipairs(list) do
           scanned += 1
           local ok = true
           if needle then
             if A.pattern then ok = string.find(d.Name, needle) ~= nil else ok = string.find(d.Name:lower(), needle, 1, true) ~= nil end
           end
           if ok and A.class then ok = d.ClassName == A.class end
           if ok and A.is_a then ok = d:IsA(A.is_a) end
           if ok and A.attribute then ok = d:GetAttribute(A.attribute) ~= nil end
           if ok then
             local h = { path = d:GetFullName(), class = d.ClassName }
             if d:IsA("ValueBase") then h.value = ser(d.Value, 1) end
             if A.attribute then h.attribute = ser(d:GetAttribute(A.attribute), 1) end
             hits[#hits+1] = h
             if #hits >= limit then break end
           end
         end
         return { scanned = scanned, count = #hits, truncated = #hits >= limit, hits = hits }`,
        a,
        { pid: a.pid, depth: 4, budget: 12000 }
      ),
  },

  {
    name: "list_remotes",
    description:
      "List every RemoteEvent, UnreliableRemoteEvent, RemoteFunction, BindableEvent and BindableFunction in the game (including nil-parented ones), with full paths. The usual first step when reverse engineering how a game talks to its server.",
    schema: z.object({
      include_bindables: z.boolean().optional(),
      filter: z.string().optional().describe("Case-insensitive substring on path."),
      pid: pidArg,
    }),
    handler: async (a) =>
      lua(
        `local kinds = { RemoteEvent = true, UnreliableRemoteEvent = true, RemoteFunction = true }
         if A.include_bindables then kinds.BindableEvent = true kinds.BindableFunction = true end
         local out, seen = {}, {}
         local f = A.filter and A.filter:lower()
         local function add(d, isNil)
           if kinds[d.ClassName] and not seen[d] then
             seen[d] = true
             local p = isNil and ("nil." .. d.Name) or d:GetFullName()
             if not f or p:lower():find(f, 1, true) then out[#out+1] = { path = p, class = d.ClassName } end
           end
         end
         for _, d in ipairs(game:GetDescendants()) do add(d) end
         if getnilinstances then for _, d in ipairs(getnilinstances()) do add(d, true) end end
         table.sort(out, function(x, y) return x.path < y.path end)
         return { count = #out, remotes = out }`,
        a,
        { pid: a.pid, depth: 4, budget: 12000 }
      ),
  },

  {
    name: "list_scripts",
    description:
      "List client-visible scripts: 'running' (getrunningscripts), 'loaded_modules' (getloadedmodules) or 'all' (getscripts). Returns path, class and script hash.",
    schema: z.object({
      kind: z.enum(["all", "running", "loaded_modules"]).optional(),
      filter: z.string().optional(),
      limit: z.number().int().min(1).max(3000).optional(),
      pid: pidArg,
    }),
    handler: async (a) =>
      lua(
        `local fnmap = { all = getscripts, running = getrunningscripts, loaded_modules = getloadedmodules }
         local fn = fnmap[A.kind or "running"]
         if not fn then error("this executor does not expose that list") end
         local f = A.filter and A.filter:lower()
         local out, limit = {}, A.limit or 500
         for _, s in ipairs(fn()) do
           local p = s:GetFullName()
           if not f or p:lower():find(f, 1, true) then
             local h
             if getscripthash then pcall(function() h = getscripthash(s) end) end
             out[#out+1] = { path = p, class = s.ClassName, hash = h }
             if #out >= limit then break end
           end
         end
         table.sort(out, function(x, y) return x.path < y.path end)
         return { count = #out, scripts = out }`,
        a,
        { pid: a.pid, depth: 4, budget: 12000 }
      ),
  },

  {
    name: "decompile_script",
    description:
      "Decompile a LocalScript or ModuleScript to Luau source with Byte's decompiler. Long output is saved to the Byte workspace too (decompiled/<name>.lua) so you can page through it with byte_files.",
    schema: z.object({
      path: z.string().describe("Script path, e.g. 'Players.LocalPlayer.PlayerScripts.Client'."),
      max_chars: z.number().int().min(100).max(400000).optional().describe("Default 60000."),
      pid: pidArg,
    }),
    handler: async (a) => {
      const r: any = await lua(
        `local s = resolve(A.path)
         if not s:IsA("LuaSourceContainer") then error(s:GetFullName() .. " is a " .. s.ClassName .. ", not a script") end
         local ok, src = pcall(decompile, s)
         if not ok or type(src) ~= "string" then error("decompile failed: " .. tostring(src)) end
         if src:find("^%-%- failed to read script bytecode") then
           error(s:GetFullName() .. " has no bytecode on the client" ..
             (s.ClassName == "Script" and s.RunContext ~= Enum.RunContext.Client and " (server Script, its code never reaches you)" or ""))
         end
         local file = "byte-mcp/decompiled/" .. s:GetFullName():gsub("[^%w%._-]", "_") .. ".lua"
         pcall(writefile, file, src)
         local maxc = A.max_chars or 60000
         return { path = s:GetFullName(), class = s.ClassName, length = #src, savedTo = file,
           truncated = #src > maxc, source = src:sub(1, maxc) }`,
        a,
        { pid: a.pid, timeoutMs: 60000 }
      );
      return r;
    },
  },

  {
    name: "script_env",
    description:
      "Dump the environment (getsenv) of a running LocalScript or the return value of a ModuleScript (require). Shows its top-level functions and values so you can call or patch them from run_lua.",
    schema: z.object({ path: z.string(), depth: z.number().int().min(1).max(6).optional(), pid: pidArg }),
    handler: async (a) =>
      lua(
        `local s = resolve(A.path)
         local env
         if s:IsA("ModuleScript") then
           local ok, v = pcall(require, s)
           if not ok then error("require failed: " .. tostring(v)) end
           env = v
         else
           env = getsenv(s)
         end
         return { path = s:GetFullName(), kind = s:IsA("ModuleScript") and "module export" or "script env", value = ser(env, A.depth or 2, 3000) }`,
        a,
        { pid: a.pid, depth: 10 }
      ),
  },

  {
    name: "gc_search",
    description:
      "Search the Lua garbage collector (getgc) for game functions or tables. Find functions by name, by a constant they use (debug.getconstants), by upvalue name, or by owning script; find tables that contain a given key. This is how you locate things like damage handlers, cooldowns, currency tables and anti-cheat checks.",
    schema: z.object({
      type: z.enum(["function", "table"]),
      name: z.string().optional().describe("Function name (debug.info 'n') substring."),
      constant: z.string().optional().describe("A string/number constant the function uses."),
      script: z.string().optional().describe("Substring of the owning script's path (debug.info 's')."),
      key: z.string().optional().describe("For tables: a key the table must contain."),
      limit: z.number().int().min(1).max(500).optional().describe("Default 50."),
      pid: pidArg,
    }),
    handler: async (a) =>
      lua(
        `local limit = A.limit or 50
         local out, scanned = {}, 0
         local needName = A.name and A.name:lower()
         local needScript = A.script and A.script:lower()
         for _, v in ipairs(getgc(A.type == "table")) do
           if #out >= limit then break end
           if A.type == "function" and type(v) == "function" and islclosure(v) and not isexecutorclosure(v) then
             scanned += 1
             local ok = true
             local n, src, line = "", "", 0
             pcall(function() n = debug.info(v, "n") src, line = debug.info(v, "sl") end)
             if needName then ok = n:lower():find(needName, 1, true) ~= nil end
             if ok and needScript then ok = tostring(src):lower():find(needScript, 1, true) ~= nil end
             local consts
             if ok and A.constant then
               ok = false
               local okc, cs = pcall(debug.getconstants, v)
               if okc then
                 for _, c in pairs(cs) do if tostring(c) == A.constant then ok = true break end end
                 consts = cs
               end
             end
             if ok then
               local ups = {}
               pcall(function() for i, u in pairs(debug.getupvalues(v)) do ups[tostring(i)] = ser(u, 1) end end)
               out[#out+1] = { name = n ~= "" and n or "anonymous", source = src, line = line, upvalues = ups,
                 constants = consts and ser(consts, 1, 60) or nil }
             end
           elseif A.type == "table" and type(v) == "table" then
             scanned += 1
             if A.key and rawget(v, A.key) ~= nil then
               out[#out+1] = { sample = ser(v, 1, 40) }
             end
           end
         end
         return { scanned = scanned, count = #out, results = out,
           hint = "To modify a hit, re-find it in run_lua with the same filter and use hookfunction / debug.setupvalue / rawset." }`,
        a,
        { pid: a.pid, timeoutMs: 45000, depth: 6, budget: 8000 }
      ),
  },

  {
    name: "get_connections",
    description: "List the Lua connections on a signal (getconnections), e.g. path 'Players.LocalPlayer.Character.Humanoid', signal 'Died'. Shows the handler function and its source script.",
    schema: z.object({ path: z.string(), signal: z.string(), pid: pidArg }),
    handler: async (a) =>
      lua(
        `local i = resolve(A.path)
         local sig = i[A.signal]
         local out = {}
         for k, c in ipairs(getconnections(sig)) do
           local f = c.Function
           local info = {}
           if f then pcall(function() info.name = debug.info(f, "n") info.source, info.line = debug.info(f, "sl") end) end
           out[#out+1] = { index = k, enabled = c.Enabled, foreign = c.ForeignState, lua = c.LuaConnection, fn = info }
         end
         return { path = i:GetFullName(), signal = A.signal, count = #out, connections = out }`,
        a,
        { pid: a.pid }
      ),
  },

  {
    name: "remote_spy",
    description:
      "DETECTABLE. Record outgoing remote traffic (FireServer / InvokeServer) with arguments and calling script, using a __namecall hook. Games with an anticheat can see the hook and kick or ban (a BAC-protected game kicked the user during testing). Only use it when the user has explicitly asked for a remote spy in THIS game after you told them about the risk; start requires accept_kick_risk=true. 'start' installs the hook, 'read' returns captured calls (clears them unless keep=true), 'stop' removes the hook completely. Always stop as soon as you have what you need.",
    schema: z.object({
      action: z.enum(["start", "read", "stop"]),
      accept_kick_risk: z.boolean().optional().describe("Must be true for 'start'. Only set it after the user agreed to the detection risk."),
      filter: z.string().optional().describe("Only record remotes whose path contains this."),
      keep: z.boolean().optional(),
      pid: pidArg,
    }),
    handler: async (a) =>
      lua(
        `local G = getgenv()
         G.__bytemcp_spy = G.__bytemcp_spy or { log = {}, enabled = false }
         local S = G.__bytemcp_spy
         if A.action == "start" then
           if A.accept_kick_risk ~= true then
             error("remote_spy start needs accept_kick_risk=true. It hooks __namecall, which anticheats can detect. Ask the user first.", 0)
           end
           S.filter = A.filter and A.filter:lower()
           S.enabled = true
           if not S.hooked then
             S.hooked = true
             local old
             old = hookmetamethod(game, "__namecall", newcclosure(function(self, ...)
               if not S.hooked then return old(self, ...) end
               if S.enabled and not checkcaller() then
                 local m = getnamecallmethod()
                 if m == "FireServer" or m == "InvokeServer" then
                   local args = table.pack(...)
                   task.spawn(function()
                     pcall(function()
                       local p = self:GetFullName()
                       if S.filter and not p:lower():find(S.filter, 1, true) then return end
                       local cs = getcallingscript and getcallingscript()
                       local a2 = {}
                       for i = 1, args.n do a2[i] = getgenv().__bytemcp.ser(args[i], 3, 200) end
                       if #S.log >= 500 then table.remove(S.log, 1) end
                       S.log[#S.log+1] = { t = os.clock(), remote = p, method = m, args = a2, caller = cs and cs:GetFullName() }
                     end)
                   end)
                 end
               end
               return old(self, ...)
             end))
             S.old = old
           end
           return { recording = true, filter = S.filter }
         elseif A.action == "stop" then
           S.enabled = false
           local unhooked = false
           if S.hooked and S.old then
             -- put the original __namecall back so nothing of ours stays in the call path
             unhooked = pcall(hookmetamethod, game, "__namecall", S.old)
             if not unhooked and restorefunction then unhooked = pcall(restorefunction, getrawmetatable(game).__namecall) end
             if unhooked then S.hooked = false S.old = nil end
           end
           return { recording = false, captured = #S.log, unhooked = unhooked or not S.hooked }
         else
           local out = S.log
           if not A.keep then S.log = {} end
           return { recording = S.enabled, count = #out, calls = out }
         end`,
        a,
        { pid: a.pid, depth: 8, budget: 10000 }
      ),
  },

  {
    name: "dev_console",
    description:
      "Read Roblox's own Developer Console (F9) output: every print, warn, error and engine message in this session, via LogService:GetLogHistory(). Use it to read game script errors and output from your own run_lua prints.",
    schema: z.object({
      limit: z.number().int().min(1).max(3000).optional().describe("Newest N lines. Default 200."),
      filter: z.string().optional().describe("Case-insensitive substring."),
      type: z.enum(["all", "output", "info", "warning", "error"]).optional(),
      pid: pidArg,
    }),
    handler: async (a) =>
      lua(
        `local h = game:GetService("LogService"):GetLogHistory()
         local want = A.type and A.type ~= "all" and ("Message" .. A.type:sub(1,1):upper() .. A.type:sub(2))
         local f = A.filter and A.filter:lower()
         local out = {}
         for i = #h, 1, -1 do
           local e = h[i]
           local mt = tostring(e.messageType):gsub("Enum.MessageType.", "")
           if (not want or mt == want) and (not f or e.message:lower():find(f, 1, true)) then
             table.insert(out, 1, { t = e.timestamp, type = mt:gsub("Message", ""), msg = e.message })
             if #out >= (A.limit or 200) then break end
           end
         end
         return { total = #h, count = #out, lines = out }`,
        a,
        { pid: a.pid, depth: 4, budget: 12000 }
      ),
  },

  {
    name: "byte_console",
    description: "Read Byte's own output pane (what the Byte app shows in Console: _byte_write output and script errors from the executor).",
    schema: z.object({ tail_bytes: z.number().int().min(256).max(4 * 1024 * 1024).optional(), pid: pidArg }),
    handler: async (a) => {
      const pid = pickPid(a.pid);
      const text = readOutLog(pid, a.tail_bytes ?? 32768);
      return {
        pid,
        lines: text
          .split(/\r?\n/)
          .filter(Boolean)
          .map((l) => {
            const i = l.indexOf("|");
            return i > 0 ? { level: l.slice(0, i), msg: l.slice(i + 1) } : { level: "info", msg: l };
          }),
      };
    },
  },

  {
    name: "screenshot",
    description: "Capture the Roblox window and return it as an image so you can see exactly what the player sees (works even if Byte or another window is on top, but not when Roblox is minimized).",
    schema: z.object({ max_width: z.number().int().min(320).max(2560).optional().describe("Default 1280."), pid: pidArg }),
    handler: async (a) => {
      let pid = a.pid;
      if (!pid) {
        const att = attachedPids();
        pid = att.length ? att[att.length - 1] : listRobloxProcesses().find((p) => /RobloxPlayerBeta/i.test(p.name))?.pid;
      }
      if (!pid) throw new Error("Roblox is not running.");
      const b64 = await screenshot(pid, a.max_width ?? 1280);
      return { __content: [{ type: "image", data: b64, mimeType: "image/jpeg" }, { type: "text", text: `Roblox pid ${pid}` }] };
    },
  },

  {
    name: "save_place",
    description: "Save the current game (map, models, GUIs, client scripts decompiled) to an .rbxlx you can open in Roblox Studio, using UniversalSynSaveInstance (downloaded from GitHub at run time). The file lands in the Byte workspace; returns its path. Can take a few minutes and briefly freeze the game on big maps.",
    schema: z.object({
      options: z.record(z.any()).optional().describe("USSI options, e.g. {\"noscripts\":true} or {\"mode\":\"optimized\"}. ShowStatus/ReadMe are off by default."),
      timeout_ms: z.number().int().optional().describe("Default 600000."),
      pid: pidArg,
    }),
    handler: async (a) => {
      const before = new Set(existsSync(WORKSPACE) ? readdirSync(WORKSPACE) : []);
      const r: any = await lua(
        `local src = game:HttpGet("https://raw.githubusercontent.com/luau/SynSaveInstance/main/saveinstance.luau", true)
         local save = loadstring(src, "saveinstance")()
         local opts = { ReadMe = false, ShowStatus = false }
         for k, v in pairs(A.options or {}) do opts[k] = v end
         local ok, e = pcall(save, opts)
         if not ok then error("saveinstance failed: " .. tostring(e)) end
         return { ok = true }`,
        a,
        { pid: a.pid, timeoutMs: a.timeout_ms ?? 600000 }
      );
      const added = (existsSync(WORKSPACE) ? readdirSync(WORKSPACE) : []).filter((n) => !before.has(n));
      return { ...r, newFiles: added.map((n) => join(WORKSPACE, n)) };
    },
  },

  {
    name: "byte_files",
    description:
      "Read, write, list or delete files in Byte's folders: 'workspace' (what readfile/writefile see in scripts, saved places, configs, decompiled output) and 'autoexec' (scripts Byte runs automatically on every game join). Credential files are blocked.",
    schema: z.object({
      action: z.enum(["list", "read", "write"]),
      area: z.enum(["workspace", "autoexec"]).optional().describe("Default workspace."),
      path: z.string().optional(),
      content: z.string().optional(),
      recursive: z.boolean().optional(),
    }),
    handler: async (a) => {
      const root = a.area === "autoexec" ? AUTOEXEC : WORKSPACE;
      mkdirSync(root, { recursive: true });
      if (a.action === "list") return { root, entries: listDir(root, a.path ?? "", !!a.recursive) };
      if (!a.path) throw new Error("path is required");
      if (a.action === "read") return readText(root, a.path);
      if (a.content === undefined) throw new Error("content is required for write");
      return writeText(root, a.path, a.content);
    },
  },

  {
    name: "read_local_file",
    description:
      "Read any text file under the Roblox install/log folders or Byte's folder (%LOCALAPPDATA%\\Roblox, %APPDATA%\\Roblox, %LOCALAPPDATA%\\ByteInternal). License keys, session tokens and Roblox cookies are blocked.",
    schema: z.object({ path: z.string(), max_bytes: z.number().int().positive().max(8 * 1024 * 1024).optional() }),
    handler: async (a) => {
      const roots = [
        join(process.env.LOCALAPPDATA ?? "", "Roblox"),
        join(process.env.APPDATA ?? "", "Roblox"),
        BYTE_ROOT,
      ];
      for (const r of roots) {
        try {
          insideRoot(r, a.path);
          return readText(r, a.path, a.max_bytes ?? 1024 * 1024);
        } catch (e: any) {
          if (/credentials/.test(e.message)) throw e;
        }
      }
      throw new Error("Path must be inside one of: " + roots.join(", "));
    },
  },

  {
    name: "byte_api_reference",
    description: "List the executor functions Byte exposes to Luau (what run_lua code can call), grouped by area. Read this before writing non-trivial run_lua code.",
    schema: z.object({ pid: pidArg }),
    handler: async (a) => {
      try {
        // Ground truth: what this Byte build actually registered.
        const live = await lua(
          `local out = { globals = {}, libraries = {} }
           local skip = { __bytemcp = true, __bytemcp_spy = true }
           for k, v in pairs(getgenv()) do
             if type(k) == "string" and not skip[k] then
               if type(v) == "function" then out.globals[#out.globals+1] = k
               elseif type(v) == "table" and k ~= "_G" and k ~= "shared" then
                 local fns = {}
                 for k2, v2 in pairs(v) do if type(v2) == "function" then fns[#fns+1] = tostring(k2) end end
                 if #fns > 0 then table.sort(fns) out.libraries[k] = table.concat(fns, ", ") end
               end
             end
           end
           local dbg = {}
           for k in pairs(debug) do dbg[#dbg+1] = k end
           table.sort(dbg)
           out.libraries.debug = table.concat(dbg, ", ")
           table.sort(out.globals)
           out.globals = table.concat(out.globals, ", ")
           return out`,
          {},
          { pid: a.pid, timeoutMs: 5000, depth: 4, budget: 6000 }
        );
        return { source: "live from the attached client", ...(live as any), grouped: BYTE_API };
      } catch {
        return { source: "static (not in a game right now)", ...BYTE_API };
      }
    },
  },
];

const BYTE_API = {
  note: "All of these are globals inside run_lua. Standard Roblox API (game, workspace, Instance, task, etc.) is also available.",
  closures: "hookfunction(hookfunc, replaceclosure), restorefunction, isfunctionhooked, newcclosure, newlclosure, clonefunction, iscclosure, islclosure, isexecutorclosure(checkclosure, isourclosure), getfunctionhash, checkcaller, loadstring",
  metatables: "getrawmetatable, setrawmetatable, hookmetamethod, getnamecallmethod, setnamecallmethod, setreadonly, isreadonly, makereadonly, makewriteable",
  gc_and_envs: "getgc(includeTables), filtergc, getgenv, getrenv, getreg(getregistry), getsenv(getscriptenv), getmenv(getmoduleenv), gettenv, getscriptclosure(getscriptfunction), getscriptfromthread, getcallingscript",
  scripts: "getscripts, getrunningscripts, getloadedmodules, getscriptbytecode(dumpstring), getscripthash, decompile",
  instances: "getinstances, getnilinstances, cloneref, compareinstances, gethiddenproperty, sethiddenproperty, isscriptable, setscriptable, getcallbackvalue, fireclickdetector, fireproximityprompt, firetouchinterest, saveinstance, gethui",
  signals: "getconnections (Connection: Function, Enabled, Fire, Disable, Enable, Disconnect), firesignal-like via conn:Fire",
  debug: "debug.getconstants, debug.getupvalues, debug.setupvalue and friends (call byte_api_reference while in a game for the exact list)",
  identity: "getthreadidentity(getidentity, getthreadcontext), setthreadidentity(setidentity, setthreadcontext), identifyexecutor, getexecutorname",
  input: "keypress, keyrelease, keytap, keyclick, mousemoverel, mousemoveabs, mousescroll, isrbxactive(iswindowactive, isgameactive)",
  drawing: "Drawing.new('Line'|'Square'|'Circle'|'Text'|'Triangle'|'Quad'|'Image'), cleardrawcache, isrenderobj, getrenderproperty, setrenderproperty",
  filesystem: "readfile, writefile, appendfile, listfiles, isfile, isfolder, makefolder, delfile, delfolder, loadfile, dofile, getcustomasset (root = %LOCALAPPDATA%\\ByteInternal\\Workspace)",
  network: "request(http_request) {Url, Method, Headers, Body}, WebSocket.connect, raknet.send / raknet.add_send_hook (only when the RakNet toggle is on in Byte settings)",
  misc: "setclipboard(toclipboard), setfpscap, getfpscap, getfflag, setfflag, queue_on_teleport, crypt (base64, hash, encrypt, decrypt), messagebox, gethwid",
};
