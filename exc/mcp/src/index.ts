#!/usr/bin/env node
// roblox-mcp — MCP server bridging Claude to the local Roblox client.
//
// Transport: stdio. Tools cover: process discovery + attach, module
// enumeration, external memory read/write, typed reads, pointer chains,
// AOB scans, Roblox install/logs/settings on disk, anti-cheat surface,
// and public Roblox web APIs. Everything is external-only — no injection.

import { Server } from "@modelcontextprotocol/sdk/server/index.js";
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";
import {
  CallToolRequestSchema,
  ListToolsRequestSchema,
} from "@modelcontextprotocol/sdk/types.js";
import { z } from "zod";

import {
  listRobloxProcesses,
  attach,
  detach,
  currentTarget,
  requireAttached,
  currentModules,
  findModule,
} from "./process.js";
import {
  readBytes,
  writeBytes,
  readTyped,
  resolveChain,
  iterReadableRegions,
  PrimitiveType,
} from "./memory.js";
import { scanPattern } from "./scanner.js";
import {
  installRoots,
  listVersions,
  latestPlayerVersion,
  latestStudioVersion,
  listLogs,
  readLog,
  readClientSettings,
  listDownloads,
  readRobloxFile,
  findRecent,
} from "./files.js";
import {
  gameInfo,
  gameServers,
  gameVotes,
  universeIdForPlace,
  usersById,
  usersByName,
  presence,
  badgesForGame,
  assetInfo,
  authedUser,
  versionHash,
} from "./webapi.js";
import { classifyModules, hyperionReport } from "./anticheat.js";
import { StreamableHTTPServerTransport } from "@modelcontextprotocol/sdk/server/streamableHttp.js";
import { createServer } from "node:http";
import { randomBytes, timingSafeEqual } from "node:crypto";
import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { gameTools } from "./gametools.js";
import { attachedPids, BYTE_ROOT } from "./byte.js";
import { setup, status, aiPrompt, manualConfig, launchCommand } from "./setup.js";

const VERSION = "2.0.0";

// ---------- address parsing ----------

function parseAddr(v: string | number): bigint {
  if (typeof v === "number") return BigInt(v);
  const s = v.trim();
  if (s.startsWith("0x") || s.startsWith("0X")) return BigInt(s);
  if (/^[0-9]+$/.test(s)) return BigInt(s);
  return BigInt("0x" + s);
}

function parseOffsets(list: (string | number)[]): bigint[] {
  return list.map((x) => {
    const s = typeof x === "number" ? x.toString() : x.trim();
    if (typeof x === "number") return BigInt(x);
    const neg = s.startsWith("-");
    const body = neg ? s.slice(1) : s;
    const val =
      body.startsWith("0x") || body.startsWith("0X")
        ? BigInt(body)
        : /^[0-9]+$/.test(body)
        ? BigInt(body)
        : BigInt("0x" + body);
    return neg ? -val : val;
  });
}

// ---------- tool schemas ----------

const tools = [
  {
    name: "roblox_status",
    description:
      "Report which Roblox processes are running, the currently attached target (if any), and Roblox install roots.",
    schema: z.object({}),
    handler: async () => {
      const running = listRobloxProcesses();
      const target = currentTarget();
      return {
        running,
        attached: target
          ? {
              pid: target.pid,
              path: target.path,
              is32Bit: target.is32Bit,
              attachedAt: new Date(target.attachedAt).toISOString(),
            }
          : null,
        installRoots: installRoots(),
        latestPlayerVersion: latestPlayerVersion()?.folder ?? null,
        latestStudioVersion: latestStudioVersion()?.folder ?? null,
      };
    },
  },

  {
    name: "list_roblox_processes",
    description:
      "Enumerate all running Roblox processes (Player, Studio, launcher, crash handler).",
    schema: z.object({}),
    handler: async () => ({ processes: listRobloxProcesses() }),
  },

  {
    name: "attach_process",
    description:
      "Open a handle to a Roblox process for external memory reads (and optionally writes). Required before read_memory, read_typed, resolve_pointer_chain, scan_pattern, list_modules. If a target is already attached, it is released first. Fails with Win32 error 5 if access is denied.",
    schema: z.object({
      pid: z.number().int().positive(),
      writable: z.boolean().optional().default(false),
    }),
    handler: async (a: any) => {
      const t = attach(a.pid, !!a.writable);
      return {
        pid: t.pid,
        path: t.path,
        is32Bit: t.is32Bit,
        writable: !!a.writable,
        accessMask: "0x" + t.access.toString(16),
      };
    },
  },

  {
    name: "detach_process",
    description: "Close the currently attached process handle.",
    schema: z.object({}),
    handler: async () => ({ detached: detach() }),
  },

  {
    name: "list_modules",
    description:
      "Enumerate all modules (DLLs and the main image) loaded in the attached process. Returns base address, size, and full path.",
    schema: z.object({
      filter: z.string().optional().describe("Substring filter over baseName."),
    }),
    handler: async (a: any) => {
      let mods = currentModules();
      if (a.filter) {
        const needle = a.filter.toLowerCase();
        mods = mods.filter(
          (m) =>
            m.baseName.toLowerCase().includes(needle) ||
            m.fileName.toLowerCase().includes(needle)
        );
      }
      return {
        count: mods.length,
        modules: mods.map((m) => ({
          baseName: m.baseName,
          fileName: m.fileName,
          baseAddress: "0x" + m.baseAddress.toString(16),
          size: m.size,
          entryPoint: "0x" + m.entryPoint.toString(16),
        })),
      };
    },
  },

  {
    name: "find_module",
    description: "Find a specific module by name (case-insensitive).",
    schema: z.object({ name: z.string() }),
    handler: async (a: any) => {
      const m = findModule(a.name);
      if (!m) return { found: false };
      return {
        found: true,
        baseName: m.baseName,
        fileName: m.fileName,
        baseAddress: "0x" + m.baseAddress.toString(16),
        size: m.size,
        entryPoint: "0x" + m.entryPoint.toString(16),
      };
    },
  },

  {
    name: "read_memory",
    description:
      "Read raw bytes from the attached process. Returns hex + optional ASCII rendering.",
    schema: z.object({
      address: z.union([z.string(), z.number()]),
      size: z.number().int().positive().max(1024 * 1024),
      ascii: z.boolean().optional().default(true),
    }),
    handler: async (a: any) => {
      const addr = parseAddr(a.address);
      const buf = readBytes(addr, a.size);
      return {
        address: "0x" + addr.toString(16),
        readSize: buf.length,
        hex: buf.toString("hex"),
        ascii: a.ascii
          ? Array.from(buf)
              .map((b) => (b >= 0x20 && b < 0x7f ? String.fromCharCode(b) : "."))
              .join("")
          : undefined,
      };
    },
  },

  {
    name: "read_typed",
    description:
      "Read a typed value (u8/i8/u16/i16/u32/i32/u64/i64/f32/f64/ptr/bool/cstr/wstr) at an address.",
    schema: z.object({
      address: z.union([z.string(), z.number()]),
      type: z.enum([
        "u8", "i8", "u16", "i16",
        "u32", "i32", "u64", "i64",
        "f32", "f64", "ptr", "bool", "cstr", "wstr",
      ]),
      maxLen: z.number().int().positive().max(8192).optional(),
    }),
    handler: async (a: any) => {
      const addr = parseAddr(a.address);
      const value = readTyped(addr, a.type as PrimitiveType, { maxLen: a.maxLen });
      return { address: "0x" + addr.toString(16), type: a.type, value };
    },
  },

  {
    name: "write_memory",
    description:
      "Write bytes to the attached process. Requires the process to have been attached with writable=true. Guarded by an explicit confirm flag.",
    schema: z.object({
      address: z.union([z.string(), z.number()]),
      hex: z.string().regex(/^[0-9a-fA-F\s]+$/),
      confirm: z.literal(true),
    }),
    handler: async (a: any) => {
      const t = requireAttached();
      if ((t.access & 0x0020) === 0) {
        throw new Error("Attached without write access. Re-attach with writable=true.");
      }
      const clean = a.hex.replace(/\s+/g, "");
      if (clean.length % 2 !== 0) throw new Error("Hex length must be even.");
      const buf = Buffer.from(clean, "hex");
      const addr = parseAddr(a.address);
      const written = writeBytes(addr, buf);
      return { address: "0x" + addr.toString(16), written };
    },
  },

  {
    name: "resolve_pointer_chain",
    description:
      "Resolve a pointer chain: base + offsets[0] is dereferenced, then + offsets[1] dereferenced, ..., final offset added but not dereferenced. Returns the resolved address.",
    schema: z.object({
      base: z.union([z.string(), z.number()]),
      offsets: z.array(z.union([z.string(), z.number()])).min(1),
    }),
    handler: async (a: any) => {
      const base = parseAddr(a.base);
      const offs = parseOffsets(a.offsets);
      const addr = resolveChain(base, offs);
      return {
        base: "0x" + base.toString(16),
        resolved: "0x" + addr.toString(16),
      };
    },
  },

  {
    name: "scan_pattern",
    description:
      "AOB scan for a byte pattern with '?' or '??' wildcards. Optionally scoped to a module by name.",
    schema: z.object({
      pattern: z.string(),
      module: z.string().optional(),
      maxResults: z.number().int().positive().max(4096).optional(),
      executableOnly: z.boolean().optional(),
      writableOnly: z.boolean().optional(),
    }),
    handler: async (a: any) => {
      const results = scanPattern(a.pattern, {
        module: a.module,
        maxResults: a.maxResults,
        executableOnly: a.executableOnly,
        writableOnly: a.writableOnly,
      });
      return { pattern: a.pattern, count: results.length, results };
    },
  },

  {
    name: "list_readable_regions",
    description:
      "Enumerate committed, readable virtual memory regions in the attached process. Useful before broad scans.",
    schema: z.object({
      max: z.number().int().positive().max(20000).optional().default(200),
    }),
    handler: async (a: any) => {
      const out: any[] = [];
      let i = 0;
      for (const r of iterReadableRegions()) {
        out.push({
          base: "0x" + r.baseAddress.toString(16),
          size: r.regionSize.toString(),
          protect: "0x" + r.protect.toString(16),
        });
        if (++i >= a.max) break;
      }
      return { count: out.length, regions: out };
    },
  },

  // ---------- files ----------

  {
    name: "list_installed_versions",
    description:
      "List all Roblox version folders under %LocalAppData%\\Roblox\\Versions with size, mtime, and whether Player/Studio/Hyperion binaries are present.",
    schema: z.object({}),
    handler: async () => ({ versions: listVersions() }),
  },

  {
    name: "list_logs",
    description:
      "List the most recently modified files in %LocalAppData%\\Roblox\\logs.",
    schema: z.object({ limit: z.number().int().positive().max(200).optional().default(25) }),
    handler: async (a: any) => ({ logs: listLogs(a.limit) }),
  },

  {
    name: "read_log",
    description:
      "Read the tail of a Roblox log file (default last 64 KB). Path must be under the Roblox logs directory.",
    schema: z.object({
      path: z.string(),
      tailBytes: z.number().int().positive().max(4 * 1024 * 1024).optional().default(65536),
    }),
    handler: async (a: any) => ({ path: a.path, content: readLog(a.path, a.tailBytes) }),
  },

  {
    name: "read_client_settings",
    description:
      "Return contents of any FFlag / DFFlag override JSON under %LocalAppData%\\Roblox\\ClientSettings.",
    schema: z.object({}),
    handler: async () => {
      const s = readClientSettings();
      return s ?? { path: null, content: null };
    },
  },

  {
    name: "list_downloads",
    description:
      "Enumerate %LocalAppData%\\Roblox\\Downloads (cached RBXM/pack/etc).",
    schema: z.object({ limit: z.number().int().positive().max(2000).optional().default(200) }),
    handler: async (a: any) => ({ items: listDownloads(a.limit) }),
  },

  {
    name: "read_roblox_file",
    description:
      "Read a file under the Roblox install or roaming tree. Refuses paths outside Roblox directories.",
    schema: z.object({
      path: z.string(),
      maxBytes: z.number().int().positive().max(16 * 1024 * 1024).optional().default(1024 * 1024),
    }),
    handler: async (a: any) => ({ path: a.path, content: readRobloxFile(a.path, a.maxBytes) }),
  },

  {
    name: "find_recent_files",
    description:
      "Recursively find recent files under %LocalAppData%\\Roblox whose name contains a substring.",
    schema: z.object({
      name: z.string(),
      limit: z.number().int().positive().max(200).optional().default(20),
    }),
    handler: async (a: any) => ({ hits: findRecent(a.name, a.limit) }),
  },

  // ---------- anti-cheat ----------

  {
    name: "anticheat_status",
    description:
      "Comprehensive anti-cheat surface report for the attached process: Hyperion/Byfron in memory, matching AC modules, on-disk Hyperion artifacts, and any loaded AC-related kernel drivers on the system.",
    schema: z.object({}),
    handler: async () => hyperionReport(),
  },

  {
    name: "classify_modules",
    description:
      "Return every loaded module in the attached process labeled by category (anticheat / telemetry / engine / graphics / os / unknown).",
    schema: z.object({}),
    handler: async () => ({ modules: classifyModules() }),
  },

  // ---------- web api ----------

  {
    name: "game_info",
    description:
      "Fetch public game metadata for one or more universeIds (name, description, playing, favorites, genre, creator).",
    schema: z.object({ universeIds: z.array(z.number().int().positive()).min(1) }),
    handler: async (a: any) => gameInfo(a.universeIds),
  },

  {
    name: "universe_id_for_place",
    description: "Resolve a placeId to its universeId.",
    schema: z.object({ placeId: z.number().int().positive() }),
    handler: async (a: any) => ({ universeId: await universeIdForPlace(a.placeId) }),
  },

  {
    name: "game_votes",
    description: "Fetch up/down vote counts for one or more universeIds.",
    schema: z.object({ universeIds: z.array(z.number().int().positive()).min(1) }),
    handler: async (a: any) => gameVotes(a.universeIds),
  },

  {
    name: "game_servers",
    description: "List a page of public servers for a place.",
    schema: z.object({
      placeId: z.number().int().positive(),
      cursor: z.string().optional().default(""),
    }),
    handler: async (a: any) => gameServers(a.placeId, a.cursor),
  },

  {
    name: "users_by_id",
    description: "Batch fetch user info by IDs.",
    schema: z.object({ ids: z.array(z.number().int().positive()).min(1).max(100) }),
    handler: async (a: any) => usersById(a.ids),
  },

  {
    name: "users_by_name",
    description: "Batch fetch user info by usernames.",
    schema: z.object({ names: z.array(z.string()).min(1).max(100) }),
    handler: async (a: any) => usersByName(a.names),
  },

  {
    name: "presence",
    description: "Batch fetch presence (in-game/website/studio/offline) for user IDs.",
    schema: z.object({ userIds: z.array(z.number().int().positive()).min(1).max(100) }),
    handler: async (a: any) => presence(a.userIds),
  },

  {
    name: "badges_for_game",
    description: "List badges available for a universeId.",
    schema: z.object({ universeId: z.number().int().positive() }),
    handler: async (a: any) => badgesForGame(a.universeId),
  },

  {
    name: "asset_info",
    description: "Fetch asset details for an assetId (via economy v2).",
    schema: z.object({ assetId: z.number().int().positive() }),
    handler: async (a: any) => assetInfo(a.assetId),
  },

  {
    name: "authed_user",
    description:
      "Return the currently authenticated Roblox user (requires ROBLOSECURITY env var to be set).",
    schema: z.object({}),
    handler: async () => authedUser(),
  },

  {
    name: "latest_client_version",
    description: "Fetch the latest Windows Player client version from Roblox settings CDN.",
    schema: z.object({}),
    handler: async () => versionHash(),
  },
];


// ---------- wire up MCP ----------

const allTools: { name: string; description: string; schema: z.ZodTypeAny; handler: (a: any) => Promise<any> }[] = [
  ...gameTools,
  ...tools,
];

const INSTRUCTIONS = `Byte MCP: live access to the user's Roblox client through the Byte executor (injected into Roblox).
Always call byte_status first; it tells you whether scripts can run and why not.
In-game tools (need Roblox in a game + Byte attached): game_overview, explore, inspect, find_instances, list_remotes, list_scripts, decompile_script, script_env, gc_search, get_connections, remote_spy, dev_console, screenshot, save_place, run_lua (any Luau with the full executor API, see byte_api_reference).
Disk: byte_files (Byte workspace/autoexec), read_local_file, list_logs/read_log (Roblox logs), read_client_settings.
External process tools (attach_process, read_memory, read_typed, resolve_pointer_chain, scan_pattern, list_modules) read Roblox's memory from outside: attach_process(pid) first, read-only by default. Use them for raw structures/offsets; use the in-game tools for anything at the Lua/Instance level.
Detection: reading is safe (explore, inspect, find, decompile, gc_search, consoles, screenshots), but hooks are visible to game anticheats. Never call hookmetamethod/hookfunction or remote_spy unless the user explicitly asks after you warn them it can get them kicked or banned; a BAC anticheat kicked the user within seconds of a __namecall hook. Keep run_lua snippets small, pcall risky code, and do not fire remotes that spend currency or teleport/kick unless the user asks.`;

function zodToJsonSchema(zt: z.ZodTypeAny): any {
  // Small hand-rolled converter — the tools use a bounded set of Zod
  // features and shipping a full converter isn't worth the surface area.
  const desc = zt.description ? { description: zt.description } : {};
  if (zt instanceof z.ZodObject) {
    const shape = zt.shape as Record<string, z.ZodTypeAny>;
    const properties: any = {};
    const required: string[] = [];
    for (const [k, v] of Object.entries(shape)) {
      properties[k] = zodToJsonSchema(v);
      if (!(v instanceof z.ZodOptional) && !(v instanceof z.ZodDefault)) required.push(k);
    }
    return { type: "object", properties, required, additionalProperties: false, ...desc };
  }
  if (zt instanceof z.ZodDefault) return { ...zodToJsonSchema(zt._def.innerType), ...desc };
  if (zt instanceof z.ZodOptional) return { ...zodToJsonSchema(zt._def.innerType), ...desc };
  if (zt instanceof z.ZodArray) return { type: "array", items: zodToJsonSchema(zt._def.type), ...desc };
  if (zt instanceof z.ZodString) return { type: "string", ...desc };
  if (zt instanceof z.ZodNumber) return { type: (zt as any).isInt ? "integer" : "number", ...desc };
  if (zt instanceof z.ZodBoolean) return { type: "boolean", ...desc };
  if (zt instanceof z.ZodLiteral) return { const: (zt as any)._def.value, ...desc };
  if (zt instanceof z.ZodEnum) return { type: "string", enum: (zt as any)._def.values, ...desc };
  if (zt instanceof z.ZodRecord) return { type: "object", additionalProperties: true, ...desc };
  if (zt instanceof z.ZodUnion) {
    return { anyOf: (zt as any)._def.options.map((o: any) => zodToJsonSchema(o)), ...desc };
  }
  return { ...desc };
}

// Keep tool output a size an AI context can take.
const MAX_TEXT = 200_000;

function makeServer() {
  const server = new Server(
    { name: "byte", version: VERSION },
    { capabilities: { tools: {} }, instructions: INSTRUCTIONS }
  );

  server.setRequestHandler(ListToolsRequestSchema, async () => ({
    tools: allTools.map((t) => ({
      name: t.name,
      description: t.description,
      inputSchema: zodToJsonSchema(t.schema),
    })),
  }));

  server.setRequestHandler(CallToolRequestSchema, async (req) => {
    const name = req.params.name;
    const tool = allTools.find((t) => t.name === name);
    if (!tool) throw new Error(`Unknown tool: ${name}`);
    const parsed = tool.schema.safeParse(req.params.arguments ?? {});
    if (!parsed.success) {
      return {
        isError: true,
        content: [{ type: "text", text: `Invalid arguments: ${parsed.error.message}` }],
      };
    }
    try {
      const result = await tool.handler(parsed.data);
      if (result && typeof result === "object" && Array.isArray(result.__content)) return { content: result.__content };
      let text = typeof result === "string" ? result : JSON.stringify(result, null, 1);
      if (text.length > MAX_TEXT)
        text = text.slice(0, MAX_TEXT) + `\n...[truncated ${text.length - MAX_TEXT} chars; narrow the query or use limits]`;
      return { content: [{ type: "text", text }] };
    } catch (e: any) {
      return {
        isError: true,
        content: [{ type: "text", text: e?.message ?? String(e) }],
      };
    }
  });
  return server;
}

// ---------- local HTTP (Streamable HTTP) for clients that take a URL ----------

function loadToken(): string {
  const f = join(BYTE_ROOT, "mcp-token.txt");
  if (existsSync(f)) {
    const t = readFileSync(f, "utf8").trim();
    if (t.length >= 32) return t;
  }
  mkdirSync(BYTE_ROOT, { recursive: true });
  const t = randomBytes(24).toString("hex");
  writeFileSync(f, t);
  return t;
}

async function serveHttp(port: number) {
  const token = loadToken();
  const sessions = new Map<string, StreamableHTTPServerTransport>();
  const http = createServer(async (req, res) => {
    // Loopback only, and only for callers holding the token. The Host check
    // stops DNS rebinding from a web page.
    const host = (req.headers.host ?? "").toLowerCase();
    if (host !== `127.0.0.1:${port}` && host !== `localhost:${port}`) {
      res.writeHead(403).end("bad host");
      return;
    }
    const url = new URL(req.url ?? "/", `http://${host}`);
    if (url.pathname !== "/mcp") {
      res.writeHead(404).end("not found");
      return;
    }
    const auth = req.headers.authorization ?? "";
    const given = auth.startsWith("Bearer ") ? auth.slice(7) : "";
    if (given.length !== token.length || !timingSafeEqual(Buffer.from(given), Buffer.from(token))) {
      res.writeHead(401).end("unauthorized");
      return;
    }
    const sid = req.headers["mcp-session-id"] as string | undefined;
    let transport = sid ? sessions.get(sid) : undefined;
    if (!transport) {
      const t: StreamableHTTPServerTransport = new StreamableHTTPServerTransport({
        sessionIdGenerator: () => randomBytes(16).toString("hex"),
        onsessioninitialized: (id) => {
          sessions.set(id, t);
        },
      });
      t.onclose = () => {
        if (t.sessionId) sessions.delete(t.sessionId);
      };
      await makeServer().connect(t);
      transport = t;
    }
    await transport.handleRequest(req, res);
  });
  http.listen(port, "127.0.0.1", () => {
    process.stderr.write(`byte mcp listening on http://127.0.0.1:${port}/mcp\n`);
  });
}

// ---------- CLI ----------

async function main() {
  const argv = process.argv.slice(2);
  const cmd = argv[0];
  const flag = (n: string) => argv.includes(n);
  const val = (n: string) => {
    const i = argv.indexOf(n);
    return i >= 0 ? argv[i + 1] : undefined;
  };
  const print = (o: unknown) => process.stdout.write((typeof o === "string" ? o : JSON.stringify(o, null, 2)) + "\n");

  if (cmd === "setup") {
    const only = val("--client")?.split(",").filter(Boolean);
    const r = setup({ only, remove: flag("--remove") });
    if (flag("--json")) return print({ ok: true, clients: r });
    for (const c of r)
      print(`${c.error ? "[fail]" : flag("--remove") ? "[removed]" : c.configured ? "[ok]  " : "[--]  "} ${c.name}${c.error ? "  " + c.error : ""}${!c.detected ? "  (not installed)" : ""}`);
    print("\nRestart the AI apps (or reload MCP servers) so they pick up Byte.");
    return;
  }
  if (cmd === "status") return print({ ok: true, version: VERSION, launch: launchCommand(), byteAttached: attachedPids(), clients: status() });
  if (cmd === "prompt") return print(flag("--json") ? { ok: true, prompt: aiPrompt() } : aiPrompt());
  if (cmd === "config") {
    const port = val("--port") ?? "8735";
    return print({ ...manualConfig(), http: { url: `http://127.0.0.1:${port}/mcp`, headers: { Authorization: `Bearer ${loadToken()}` } } });
  }
  if (cmd === "tools") return print(allTools.map((t) => t.name));
  if (cmd === "http") return serveHttp(Number(val("--port") ?? 8735));
  if (cmd === "version" || cmd === "--version") return print(VERSION);

  const transport = new StdioServerTransport();
  await makeServer().connect(transport);
  // Deliberately no stderr banner: any stdout/stderr chatter would break the
  // stdio JSON-RPC framing on some clients.
}

main().catch((e) => {
  // MCP clients read stderr as diagnostics; safe to log there.
  process.stderr.write(`byte mcp fatal: ${e?.stack ?? e}\n`);
  process.exit(1);
});
