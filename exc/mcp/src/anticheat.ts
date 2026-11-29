// Anti-cheat surface introspection. We report what we can see from outside
// the process — module names, on-disk artifacts, kernel driver services —
// and label modules against known AC/telemetry markers.

import { execSync } from "node:child_process";
import { existsSync, readdirSync } from "node:fs";
import { join } from "node:path";
import { currentModules, requireAttached } from "./process.js";

interface Marker {
  name: string;
  pattern: RegExp;
  kind: "anticheat" | "telemetry" | "sandbox" | "engine" | "graphics" | "os";
  note: string;
}

const MARKERS: Marker[] = [
  { name: "Hyperion (Roblox)", pattern: /RobloxPlayerBeta_hyperion|hyperion/i, kind: "anticheat", note: "Roblox's user-mode Byfron-based protection." },
  { name: "Byfron", pattern: /byfron/i, kind: "anticheat", note: "Byfron protection runtime; Roblox's Hyperion is built on it." },
  { name: "Playertwo/Hyperion drop", pattern: /playerhyperion/i, kind: "anticheat", note: "Auxiliary Hyperion module." },
  { name: "EasyAntiCheat", pattern: /EasyAntiCheat|EAC/i, kind: "anticheat", note: "Epic's EAC runtime." },
  { name: "BattlEye", pattern: /BEClient|BEService|battleye/i, kind: "anticheat", note: "BattlEye AC runtime." },
  { name: "Vanguard", pattern: /vgc|vgk|vanguard/i, kind: "anticheat", note: "Riot Vanguard (kernel + user)." },
  { name: "nProtect GameGuard", pattern: /npgg|GameGuard/i, kind: "anticheat", note: "INCA nProtect GameGuard." },
  { name: "Denuvo", pattern: /denuvo/i, kind: "anticheat", note: "Denuvo AC/AT runtime." },
  { name: "Roblox core", pattern: /RobloxPlayerBeta\.exe|RobloxStudioBeta\.exe|Roblox\.exe/i, kind: "engine", note: "Roblox main image." },
  { name: "V8 / node runtime", pattern: /v8_libbase|node\.exe/i, kind: "engine", note: "" },
  { name: "d3d/graphics", pattern: /d3d\d+|dxgi|nvcuda|nvoglv|amdvlk|dxcore/i, kind: "graphics", note: "" },
  { name: "Windows APIs", pattern: /^(kernel32|user32|ntdll|kernelbase|advapi32|combase|ole32|shell32|shcore|msvcp|vcruntime|ucrtbase)\.dll$/i, kind: "os", note: "" },
];

export interface ClassifiedModule {
  baseName: string;
  fileName: string;
  baseAddress: string;
  size: number;
  category: Marker["kind"] | "unknown";
  label?: string;
  note?: string;
}

export function classifyModules(): ClassifiedModule[] {
  const mods = currentModules();
  return mods.map((m) => {
    const hit = MARKERS.find((mk) => mk.pattern.test(m.baseName) || mk.pattern.test(m.fileName));
    return {
      baseName: m.baseName,
      fileName: m.fileName,
      baseAddress: "0x" + m.baseAddress.toString(16),
      size: m.size,
      category: hit?.kind ?? "unknown",
      label: hit?.name,
      note: hit?.note,
    };
  });
}

export interface HyperionReport {
  attached: boolean;
  hyperionPresent: boolean;
  hyperionModules: { baseName: string; fileName: string; baseAddress: string; size: number }[];
  anticheatModules: ClassifiedModule[];
  onDisk: { path: string; name: string }[];
  drivers: { name: string; state: string; path?: string }[];
}

const LOCAL = process.env.LOCALAPPDATA ?? "";
const VERSIONS_ROOT = join(LOCAL, "Roblox", "Versions");

function findOnDiskHyperion(): { path: string; name: string }[] {
  const found: { path: string; name: string }[] = [];
  if (!existsSync(VERSIONS_ROOT)) return found;
  for (const v of readdirSync(VERSIONS_ROOT)) {
    const dir = join(VERSIONS_ROOT, v);
    try {
      for (const f of readdirSync(dir)) {
        if (/hyperion|byfron/i.test(f)) {
          found.push({ path: join(dir, f), name: f });
        }
      }
    } catch {}
  }
  return found;
}

function listSuspiciousDrivers(): { name: string; state: string; path?: string }[] {
  // Enumerate loaded/registered kernel services that look AC-related.
  // Ignore errors — this call is best-effort.
  try {
    const out = execSync(
      `powershell -NoProfile -Command "Get-CimInstance Win32_SystemDriver | Where-Object { $_.Name -match 'hyperion|byfron|vgk|vgc|eac|BEDaisy|BEService|GameGuard|nprotect|denuvo' } | Select-Object Name,State,PathName | ConvertTo-Json -Compress"`,
      { encoding: "utf8", timeout: 5000 }
    ).trim();
    if (!out) return [];
    const parsed = JSON.parse(out);
    const arr = Array.isArray(parsed) ? parsed : [parsed];
    return arr.map((d: any) => ({ name: d.Name, state: d.State, path: d.PathName }));
  } catch {
    return [];
  }
}

export function hyperionReport(): HyperionReport {
  const t = requireAttached();
  const modules = classifyModules();
  const hyperionModules = modules
    .filter((m) => /hyperion|byfron/i.test(m.baseName + " " + m.fileName))
    .map(({ baseName, fileName, baseAddress, size }) => ({
      baseName, fileName, baseAddress, size,
    }));
  return {
    attached: !!t,
    hyperionPresent: hyperionModules.length > 0,
    hyperionModules,
    anticheatModules: modules.filter((m) => m.category === "anticheat"),
    onDisk: findOnDiskHyperion(),
    drivers: listSuspiciousDrivers(),
  };
}
