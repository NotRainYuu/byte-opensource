// One-command hookup of Byte MCP into every AI client found on this PC.
// Each client keeps MCP servers in its own JSON/TOML file; we add (or remove)
// a "byte" entry, back the file up once, and never rewrite a file we can't parse.

import { existsSync, mkdirSync, readFileSync, writeFileSync, copyFileSync, readdirSync, rmSync } from "node:fs";
import { join, dirname, resolve } from "node:path";
import { homedir } from "node:os";
import { execFileSync } from "node:child_process";
import { fileURLToPath } from "node:url";

export const SERVER_NAME = "byte";

const HOME = homedir();
const APPDATA = process.env.APPDATA ?? join(HOME, "AppData", "Roaming");
const LOCAL = process.env.LOCALAPPDATA ?? join(HOME, "AppData", "Local");

// How a client should start us. A packaged byte-mcp.exe runs on its own;
// the dev build runs under the same node.exe that is running us now.
export function launchCommand(): { command: string; args: string[] } {
  const exe = process.execPath;
  const isNode = /[\\/]node(\.exe)?$/i.test(exe);
  if (!isNode) return { command: exe, args: [] };
  const entry = resolve(dirname(fileURLToPath(import.meta.url)), "index.js");
  return { command: exe, args: [entry] };
}

type Kind = "json" | "toml-codex" | "cli-claude" | "yaml-file";

type Entry = (command: string, args: string[]) => unknown;

interface Client {
  id: string;
  name: string;
  kind: Kind;
  file?: string;
  key?: string; // json: top-level object that holds the servers
  entry?: Entry; // json: shape of our server entry
  detect: () => boolean;
}

const std: Entry = (command, args) => ({ command, args });
const vsStyle: Entry = (command, args) => ({ type: "stdio", command, args });

function claudeCli(): string | null {
  try {
    const out = execFileSync("where.exe", ["claude"], { encoding: "utf8", windowsHide: true, stdio: ["ignore", "pipe", "ignore"] });
    const first = out.split(/\r?\n/).find((l) => /\.(cmd|exe)$/i.test(l.trim())) ?? out.split(/\r?\n/)[0];
    return first?.trim() || null;
  } catch {
    return null;
  }
}

function claudeDesktopDirs(): string[] {
  const dirs = [join(APPDATA, "Claude")];
  // Microsoft Store build keeps a virtualised copy.
  const pk = join(LOCAL, "Packages");
  try {
    for (const n of readdirSync(pk)) if (/^(AnthropicPBC\.)?Claude/i.test(n)) dirs.push(join(pk, n, "LocalCache", "Roaming", "Claude"));
  } catch {}
  return dirs.filter((d) => existsSync(d));
}

const has = (...p: string[]) => () => existsSync(join(...p));

// VS Code-family editors share extension ids; list each extension per editor.
function vsExtensions(editor: string, editorName: string, userDir: string): Client[] {
  const gs = join(userDir, "globalStorage");
  const ext = (id: string, name: string, extId: string, file: string): Client => ({
    id: `${id}-${editor}`,
    name: `${name} (${editorName})`,
    kind: "json",
    key: "mcpServers",
    entry: std,
    file: join(gs, extId, "settings", file),
    detect: has(gs, extId),
  });
  return [
    ext("cline", "Cline", "saoudrizwan.claude-dev", "cline_mcp_settings.json"),
    ext("roo", "Roo Code", "rooveterinaryinc.roo-cline", "mcp_settings.json"),
    ext("kilo", "Kilo Code", "kilocode.kilo-code", "mcp_settings.json"),
  ];
}

export function clients(): Client[] {
  const desktop = claudeDesktopDirs();
  const list: Client[] = desktop.map((d, i) => ({
    id: i === 0 ? "claude-desktop" : `claude-desktop-${i + 1}`,
    name: /[\\/]Packages[\\/]/i.test(d) ? "Claude Desktop (Microsoft Store)" : "Claude Desktop",
    kind: "json" as Kind,
    key: "mcpServers",
    entry: std,
    file: join(d, "claude_desktop_config.json"),
    detect: () => true,
  }));
  if (!desktop.length)
    list.push({ id: "claude-desktop", name: "Claude Desktop", kind: "json", key: "mcpServers", entry: std, file: join(APPDATA, "Claude", "claude_desktop_config.json"), detect: () => false });

  const vsc = join(APPDATA, "Code", "User");
  const vscI = join(APPDATA, "Code - Insiders", "User");
  const cursorUser = join(APPDATA, "Cursor", "User");
  const windsurfUser = join(APPDATA, "Windsurf", "User");
  list.push(
    { id: "claude-code", name: "Claude Code", kind: "cli-claude", detect: () => !!claudeCli() },
    // OpenAI / Google / Moonshot / Alibaba agent CLIs
    { id: "codex", name: "OpenAI Codex (CLI, IDE extension, app)", kind: "toml-codex", file: join(HOME, ".codex", "config.toml"), detect: has(HOME, ".codex") },
    { id: "gemini-cli", name: "Gemini CLI / Gemini Code Assist", kind: "json", key: "mcpServers", entry: std, file: join(HOME, ".gemini", "settings.json"), detect: has(HOME, ".gemini") },
    { id: "kimi-code", name: "Kimi Code CLI", kind: "json", key: "mcpServers", entry: std, file: join(process.env.KIMI_CODE_HOME ?? join(HOME, ".kimi-code"), "mcp.json"), detect: () => existsSync(process.env.KIMI_CODE_HOME ?? join(HOME, ".kimi-code")) },
    { id: "qwen-code", name: "Qwen Code", kind: "json", key: "mcpServers", entry: std, file: join(HOME, ".qwen", "settings.json"), detect: has(HOME, ".qwen") },
    {
      id: "copilot-cli",
      name: "GitHub Copilot CLI",
      kind: "json",
      key: "mcpServers",
      entry: (command, args) => ({ type: "local", command, args, tools: ["*"] }),
      file: join(HOME, ".copilot", "mcp-config.json"),
      detect: has(HOME, ".copilot"),
    },
    {
      id: "opencode",
      name: "opencode",
      kind: "json",
      key: "mcp",
      entry: (command, args) => ({ type: "local", command: [command, ...args], enabled: true }),
      // opencode reads either; edit the one the user already has
      file: existsSync(join(HOME, ".config", "opencode", "opencode.jsonc"))
        ? join(HOME, ".config", "opencode", "opencode.jsonc")
        : join(HOME, ".config", "opencode", "opencode.json"),
      detect: has(HOME, ".config", "opencode"),
    },
    // Editors
    { id: "vscode", name: "VS Code (Copilot agent mode)", kind: "json", key: "servers", entry: vsStyle, file: join(vsc, "mcp.json"), detect: () => existsSync(vsc) },
    { id: "vscode-insiders", name: "VS Code Insiders", kind: "json", key: "servers", entry: vsStyle, file: join(vscI, "mcp.json"), detect: () => existsSync(vscI) },
    ...vsExtensions("vscode", "VS Code", vsc),
    ...vsExtensions("cursor", "Cursor", cursorUser),
    ...vsExtensions("windsurf", "Windsurf", windsurfUser),
    { id: "cursor", name: "Cursor", kind: "json", key: "mcpServers", entry: std, file: join(HOME, ".cursor", "mcp.json"), detect: has(HOME, ".cursor") },
    { id: "windsurf", name: "Windsurf", kind: "json", key: "mcpServers", entry: std, file: join(HOME, ".codeium", "windsurf", "mcp_config.json"), detect: has(HOME, ".codeium", "windsurf") },
    { id: "trae", name: "Trae", kind: "json", key: "mcpServers", entry: std, file: join(APPDATA, "Trae", "User", "mcp.json"), detect: has(APPDATA, "Trae") },
    { id: "kiro", name: "Kiro", kind: "json", key: "mcpServers", entry: std, file: join(HOME, ".kiro", "settings", "mcp.json"), detect: has(HOME, ".kiro") },
    {
      id: "zed",
      name: "Zed",
      kind: "json",
      key: "context_servers",
      entry: (command, args) => ({ source: "custom", command, args, env: {} }),
      file: join(APPDATA, "Zed", "settings.json"),
      detect: has(APPDATA, "Zed"),
    },
    {
      id: "visual-studio",
      name: "Visual Studio 2022",
      kind: "json",
      key: "servers",
      entry: vsStyle,
      file: join(HOME, ".mcp.json"),
      detect: () => existsSync(join(process.env.ProgramFiles ?? "C:\\Program Files", "Microsoft Visual Studio", "2022")),
    },
    { id: "junie", name: "JetBrains Junie", kind: "json", key: "mcpServers", entry: std, file: join(HOME, ".junie", "mcp", "mcp.json"), detect: has(HOME, ".junie") },
    { id: "amazon-q", name: "Amazon Q Developer", kind: "json", key: "mcpServers", entry: std, file: join(HOME, ".aws", "amazonq", "mcp.json"), detect: has(HOME, ".aws", "amazonq") },
    { id: "continue", name: "Continue", kind: "yaml-file", file: join(HOME, ".continue", "mcpServers", "byte.yaml"), detect: has(HOME, ".continue") },
    // Local model apps
    { id: "lmstudio", name: "LM Studio", kind: "json", key: "mcpServers", entry: std, file: join(HOME, ".lmstudio", "mcp.json"), detect: has(HOME, ".lmstudio") }
  );
  return list;
}

function readJson(file: string): any {
  if (!existsSync(file)) return {};
  const raw = readFileSync(file, "utf8").replace(/^\uFEFF/, "");
  if (!raw.trim()) return {};
  return JSON.parse(raw); // throws on JSONC; apply() then edits the text in place
}

// JSONC (Zed, some VS Code files): drop comments and trailing commas, for reading only.
export function stripJsonc(text: string): string {
  let out = "";
  let inStr = false;
  for (let i = 0; i < text.length; i++) {
    const c = text[i];
    if (inStr) {
      out += c;
      if (c === "\\") out += text[++i] ?? "";
      else if (c === '"') inStr = false;
    } else if (c === '"') {
      inStr = true;
      out += c;
    } else if (c === "/" && text[i + 1] === "/") {
      while (i < text.length && text[i] !== "\n") i++;
      out += "\n";
    } else if (c === "/" && text[i + 1] === "*") {
      i = text.indexOf("*/", i + 2);
      if (i < 0) break;
      i++;
    } else out += c;
  }
  return out.replace(/,(\s*[}\]])/g, "$1");
}

function readJsonLoose(file: string): any {
  try {
    return readJson(file);
  } catch {
    return JSON.parse(stripJsonc(readFileSync(file, "utf8").replace(/^﻿/, "")));
  }
}

// Index just past the "}" closing the "{" at `open`, skipping strings.
function closeBrace(text: string, open: number): number {
  let depth = 0;
  let inStr = false;
  for (let i = open; i < text.length; i++) {
    const c = text[i];
    if (inStr) {
      if (c === "\\") i++;
      else if (c === '"') inStr = false;
    } else if (c === '"') inStr = true;
    else if (c === "{") depth++;
    else if (c === "}" && --depth === 0) return i + 1;
  }
  return -1;
}

// Add or remove our entry in a JSONC file without touching anything else, so
// the user's comments survive.
export function editJsoncText(text: string, key: string, entry: unknown, remove: boolean): string {
  const ours = new RegExp(`"${SERVER_NAME}"\\s*:\\s*\\{`);
  const keyRe = new RegExp(`"${key}"\\s*:\\s*\\{`);
  const km = keyRe.exec(text);
  if (km) {
    const open = km.index + km[0].length - 1;
    const inner = text.slice(open, closeBrace(text, open));
    const om = ours.exec(inner);
    if (om) {
      let s = open + om.index;
      let e = closeBrace(text, s + om[0].length - 1);
      // take the indentation and line break in front of it too
      const lead = /\r?\n[ \t]*$/.exec(text.slice(0, s));
      if (lead) s -= lead[0].length;
      const after = /^\s*,/.exec(text.slice(e));
      if (after) e += after[0].length;
      text = text.slice(0, s) + text.slice(e);
    }
  }
  if (remove) return text;
  const body = `"${SERVER_NAME}": ${JSON.stringify(entry)}`;
  const km2 = keyRe.exec(text);
  if (km2) {
    const at = km2.index + km2[0].length;
    const inner = stripJsonc(text.slice(at, closeBrace(text, at - 1) - 1)).trim();
    return text.slice(0, at) + "\n    " + body + (inner ? "," : "") + text.slice(at);
  }
  const top = text.indexOf("{");
  if (top < 0) throw new Error("not a JSON object");
  const rest = stripJsonc(text.slice(top + 1)).trim();
  return text.slice(0, top + 1) + `\n  "${key}": { ${body} }` + (rest.startsWith("}") ? "" : ",") + text.slice(top + 1);
}

function backup(file: string) {
  const bak = file + ".bak-bytemcp";
  if (existsSync(file) && !existsSync(bak)) copyFileSync(file, bak);
}

function tomlStr(s: string) {
  return "'" + s.replace(/'/g, "''") + "'"; // literal string, no escapes needed for Windows paths
}

const yamlStr = (s: string) => "'" + s.replace(/'/g, "''") + "'";

const CODEX_BEGIN = "# >>> byte mcp >>>";
const CODEX_END = "# <<< byte mcp <<<";

export interface ClientState {
  id: string;
  name: string;
  detected: boolean;
  configured: boolean;
  file?: string;
  error?: string;
}

function isConfigured(c: Client): boolean {
  try {
    if (c.kind === "cli-claude") {
      const cli = claudeCli();
      if (!cli) return false;
      const out = execFileSync(cli, ["mcp", "get", SERVER_NAME], { encoding: "utf8", windowsHide: true, stdio: ["ignore", "pipe", "pipe"], shell: /\.cmd$/i.test(cli), timeout: 20000 });
      return /byte/i.test(out);
    }
    if (!c.file || !existsSync(c.file)) return false;
    if (c.kind === "toml-codex") return readFileSync(c.file, "utf8").includes(CODEX_BEGIN);
    if (c.kind === "yaml-file") return true;
    return !!readJsonLoose(c.file)[c.key!]?.[SERVER_NAME];
  } catch {
    return false;
  }
}

export function status(): ClientState[] {
  return clients().map((c) => {
    const detected = c.detect();
    return { id: c.id, name: c.name, detected, configured: detected && isConfigured(c), file: c.file };
  });
}

function apply(c: Client, remove: boolean) {
  const { command, args } = launchCommand();
  if (c.kind === "cli-claude") {
    const cli = claudeCli();
    if (!cli) throw new Error("claude CLI not found");
    const shell = /\.cmd$/i.test(cli);
    try {
      execFileSync(cli, ["mcp", "remove", SERVER_NAME, "--scope", "user"], { windowsHide: true, stdio: "ignore", shell, timeout: 20000 });
    } catch {}
    if (remove) return;
    const json = JSON.stringify({ type: "stdio", command, args, env: {} });
    // cmd.exe needs the JSON quoted as one argument
    const jsonArg = shell ? `"${json.replace(/"/g, '\\"')}"` : json;
    execFileSync(cli, ["mcp", "add-json", SERVER_NAME, jsonArg, "--scope", "user"], { windowsHide: true, stdio: "pipe", shell, timeout: 20000 });
    return;
  }
  const file = c.file!;
  mkdirSync(dirname(file), { recursive: true });
  if (c.kind === "yaml-file") {
    // Continue reads every block file in ~/.continue/mcpServers; this one is ours alone.
    if (remove) return rmSync(file, { force: true });
    const argList = args.length ? "\n" + args.map((a) => `      - ${yamlStr(a)}`).join("\n") : " []";
    writeFileSync(
      file,
      `name: Byte\nversion: 0.0.1\nschema: v1\nmcpServers:\n  - name: byte\n    command: ${yamlStr(command)}\n    args:${argList}\n`
    );
    return;
  }
  if (c.kind === "toml-codex") {
    let text = existsSync(file) ? readFileSync(file, "utf8") : "";
    const s = text.indexOf(CODEX_BEGIN);
    const e = text.indexOf(CODEX_END);
    if (s >= 0 && e > s) text = text.slice(0, s) + text.slice(e + CODEX_END.length).replace(/^\r?\n/, "");
    if (!remove) {
      if (text.length && !text.endsWith("\n")) text += "\n";
      text += `${CODEX_BEGIN}\n[mcp_servers.${SERVER_NAME}]\ncommand = ${tomlStr(command)}\nargs = [${args.map(tomlStr).join(", ")}]\nstartup_timeout_sec = 30\ntool_timeout_sec = 300\n${CODEX_END}\n`;
    }
    backup(file);
    writeFileSync(file, text);
    return;
  }
  const key = c.key!;
  let j: any;
  try {
    j = readJson(file);
  } catch {
    // JSONC: edit the text, then make sure the result still parses.
    const edited = editJsoncText(readFileSync(file, "utf8"), key, c.entry!(command, args), remove);
    const check = JSON.parse(stripJsonc(edited.replace(/^﻿/, "")));
    if (!remove && !check[key]?.[SERVER_NAME]) throw new Error(`could not add Byte to ${file}; add it by hand`);
    backup(file);
    writeFileSync(file, edited);
    return;
  }
  j[key] = j[key] ?? {};
  if (remove) delete j[key][SERVER_NAME];
  else j[key][SERVER_NAME] = c.entry!(command, args);
  backup(file);
  writeFileSync(file, JSON.stringify(j, null, 2) + "\n");
}

export function setup(opts: { only?: string[]; remove?: boolean } = {}): ClientState[] {
  const out: ClientState[] = [];
  for (const c of clients()) {
    if (opts.only?.length && !opts.only.includes(c.id)) continue;
    const detected = c.detect();
    const st: ClientState = { id: c.id, name: c.name, detected, configured: false, file: c.file };
    if (detected || opts.only?.includes(c.id)) {
      try {
        apply(c, !!opts.remove);
        st.configured = !opts.remove;
      } catch (e: any) {
        st.error = /JSON/.test(String(e?.message)) ? `could not parse ${c.file}, left it untouched` : String(e?.message ?? e).split("\n")[0];
        st.configured = isConfigured(c);
      }
    }
    out.push(st);
  }
  return out;
}

export function manualConfig() {
  const { command, args } = launchCommand();
  return {
    mcpServers: { [SERVER_NAME]: { command, args } },
  };
}

// Text the user pastes into an AI. Agentic AIs (Claude Code, Codex, Cursor
// agent, Gemini CLI) can run the setup line themselves; chat apps need the
// MCP added in their settings, which the Byte app's Connect button does.
export function aiPrompt(): string {
  const { command, args } = launchCommand();
  const cmdline = [command, ...args].map((p) => (p.includes(" ") ? `"${p}"` : p)).join(" ");
  return [
    "You have (or are about to have) the Byte MCP server: live access to my Roblox client through the Byte executor.",
    "",
    "If the `byte` MCP tools (byte_status, run_lua, game_overview, explore, inspect, ...) are NOT available to you yet and you can run shell commands, connect yourself by running:",
    `  ${cmdline} setup`,
    "then tell me to restart / reload MCP servers in this app. If you cannot run commands, tell me to open Byte > AI Connect and press Connect all.",
    "",
    "How to work with it:",
    "1. Call byte_status first. If ready is false, read the hint and tell me what to do (open Roblox, join a game, inject Byte).",
    "2. Get your bearings with game_overview, then explore / find_instances / inspect to map the game.",
    "3. list_remotes, list_scripts, decompile_script, script_env and gc_search show how the game works; remote_spy start/read records the network traffic while I play.",
    "4. dev_console reads the F9 console, screenshot shows you my screen.",
    "5. run_lua executes any Luau in the game with Byte's full executor API (byte_api_reference lists it). `return` a value to get it back as JSON.",
    "",
    "Rules: reading the game is safe, but hooks (remote_spy, hookmetamethod, hookfunction) can be detected by the game's anticheat and get me kicked or banned, so never use them unless I ask and you warned me first. Keep run_lua snippets small and wrap risky parts in pcall, because a bad loop can freeze my game. save_place is heavy and can lag or freeze big games for minutes. Do not teleport, kick, or fire remotes that spend currency unless I ask. Explain what you found in plain language.",
    "",
    "Now call byte_status and tell me what game I'm in.",
  ].join("\n");
}
