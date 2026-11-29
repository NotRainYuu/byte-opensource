// Everything about the Roblox install on disk: version folders under
// %LocalAppData%\Roblox, ClientAppSettings.json overrides, log files,
// crash dumps. Read-only unless a tool explicitly opts in.

import {
  existsSync,
  statSync,
  readFileSync,
  readdirSync,
  openSync,
  readSync,
  closeSync,
} from "node:fs";
import { join, basename } from "node:path";

const LOCAL = process.env.LOCALAPPDATA ?? "";
const APPDATA = process.env.APPDATA ?? "";
const ROBLOX_ROOT = join(LOCAL, "Roblox");
const ROBLOX_ROAMING = join(APPDATA, "Roblox");
const VERSIONS_ROOT = join(ROBLOX_ROOT, "Versions");
const LOGS_ROOT = join(ROBLOX_ROOT, "logs");
const CLIENT_SETTINGS_ROOT = join(ROBLOX_ROOT, "ClientSettings");
const DOWNLOADS_ROOT = join(ROBLOX_ROOT, "Downloads");

export function installRoots() {
  return {
    local: ROBLOX_ROOT,
    roaming: ROBLOX_ROAMING,
    versions: VERSIONS_ROOT,
    logs: LOGS_ROOT,
    clientSettings: CLIENT_SETTINGS_ROOT,
    downloads: DOWNLOADS_ROOT,
    exists: {
      local: existsSync(ROBLOX_ROOT),
      versions: existsSync(VERSIONS_ROOT),
      logs: existsSync(LOGS_ROOT),
      clientSettings: existsSync(CLIENT_SETTINGS_ROOT),
    },
  };
}

export interface VersionEntry {
  folder: string;
  path: string;
  hasPlayer: boolean;
  hasStudio: boolean;
  hasHyperion: boolean;
  size: number;
  modifiedMs: number;
}

export function listVersions(): VersionEntry[] {
  if (!existsSync(VERSIONS_ROOT)) return [];
  return readdirSync(VERSIONS_ROOT)
    .filter((n) => n.startsWith("version-"))
    .map((folder) => {
      const p = join(VERSIONS_ROOT, folder);
      let hasPlayer = false;
      let hasStudio = false;
      let hasHyperion = false;
      let size = 0;
      let modifiedMs = 0;
      try {
        const items = readdirSync(p, { withFileTypes: true });
        for (const it of items) {
          if (!it.isFile()) continue;
          if (it.name === "RobloxPlayerBeta.exe") hasPlayer = true;
          if (it.name === "RobloxStudioBeta.exe") hasStudio = true;
          if (it.name.toLowerCase().includes("hyperion")) hasHyperion = true;
          try {
            const st = statSync(join(p, it.name));
            size += st.size;
            if (st.mtimeMs > modifiedMs) modifiedMs = st.mtimeMs;
          } catch {}
        }
      } catch {}
      return { folder, path: p, hasPlayer, hasStudio, hasHyperion, size, modifiedMs };
    })
    .sort((a, b) => b.modifiedMs - a.modifiedMs);
}

export function latestPlayerVersion(): VersionEntry | null {
  return listVersions().find((v) => v.hasPlayer) ?? null;
}

export function latestStudioVersion(): VersionEntry | null {
  return listVersions().find((v) => v.hasStudio) ?? null;
}

export interface LogFile {
  name: string;
  path: string;
  size: number;
  modifiedMs: number;
}

export function listLogs(limit = 25): LogFile[] {
  if (!existsSync(LOGS_ROOT)) return [];
  const files = readdirSync(LOGS_ROOT)
    .map((name) => {
      const p = join(LOGS_ROOT, name);
      try {
        const st = statSync(p);
        return {
          name,
          path: p,
          size: st.size,
          modifiedMs: st.mtimeMs,
        };
      } catch {
        return null;
      }
    })
    .filter((x): x is LogFile => x !== null)
    .sort((a, b) => b.modifiedMs - a.modifiedMs);
  return files.slice(0, limit);
}

export function readLog(path: string, tailBytes = 65536): string {
  const st = statSync(path);
  if (st.size <= tailBytes) return readFileSync(path, "utf8");
  const fd = openSync(path, "r");
  try {
    const buf = Buffer.alloc(tailBytes);
    readSync(fd, buf, 0, tailBytes, st.size - tailBytes);
    return buf.toString("utf8");
  } finally {
    closeSync(fd);
  }
}

export function readClientSettings(): { path: string; content: any } | null {
  if (!existsSync(CLIENT_SETTINGS_ROOT)) return null;
  const candidates = readdirSync(CLIENT_SETTINGS_ROOT).filter((n) =>
    n.toLowerCase().endsWith(".json")
  );
  for (const c of candidates) {
    const p = join(CLIENT_SETTINGS_ROOT, c);
    try {
      const raw = readFileSync(p, "utf8");
      return { path: p, content: JSON.parse(raw) };
    } catch {}
  }
  return null;
}

// Enumerate Downloads/ contents — RBXM/PACK/etc.
export function listDownloads(limit = 200) {
  if (!existsSync(DOWNLOADS_ROOT)) return [];
  return readdirSync(DOWNLOADS_ROOT)
    .slice(0, limit)
    .map((n) => {
      const p = join(DOWNLOADS_ROOT, n);
      try {
        const st = statSync(p);
        return {
          name: n,
          path: p,
          isDirectory: st.isDirectory(),
          size: st.size,
          modifiedMs: st.mtimeMs,
        };
      } catch {
        return { name: n, path: p, isDirectory: false, size: 0, modifiedMs: 0 };
      }
    });
}

// Read a file under Roblox's install/roaming/logs tree. Refuses anything else
// so the tool can't be nudged into a general filesystem read.
export function readRobloxFile(path: string, maxBytes = 1024 * 1024): string {
  const norm = path.toLowerCase().replace(/\//g, "\\");
  const roots = [
    ROBLOX_ROOT.toLowerCase(),
    ROBLOX_ROAMING.toLowerCase(),
  ];
  if (!roots.some((r) => norm.startsWith(r))) {
    throw new Error(
      `Refusing to read outside Roblox directories. Allowed roots: ${roots.join(", ")}`
    );
  }
  const st = statSync(path);
  if (st.size > maxBytes) {
    const fd = openSync(path, "r");
    try {
      const buf = Buffer.alloc(maxBytes);
      readSync(fd, buf, 0, maxBytes, 0);
      return buf.toString("utf8") + `\n… [truncated at ${maxBytes} bytes, file is ${st.size}]`;
    } finally {
      closeSync(fd);
    }
  }
  return readFileSync(path, "utf8");
}

export function findRecent(name: string, limit = 10) {
  const hits: { path: string; modifiedMs: number }[] = [];
  const walk = (dir: string, depth: number) => {
    if (depth > 3) return;
    let entries: any[];
    try { entries = readdirSync(dir, { withFileTypes: true }); } catch { return; }
    for (const e of entries) {
      const p = join(dir, e.name);
      if (e.isDirectory()) { walk(p, depth + 1); continue; }
      if (e.name.toLowerCase().includes(name.toLowerCase())) {
        try {
          const st = statSync(p);
          hits.push({ path: p, modifiedMs: st.mtimeMs });
        } catch {}
      }
    }
  };
  walk(ROBLOX_ROOT, 0);
  return hits.sort((a, b) => b.modifiedMs - a.modifiedMs).slice(0, limit);
}

export function basenameOf(p: string) {
  return basename(p);
}
