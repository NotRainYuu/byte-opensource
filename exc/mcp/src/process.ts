// Process attachment layer. Holds one active handle at a time (the "current
// target") so tools don't need to pass a handle each call, and enumerates
// Roblox processes on the system.
//
// If a call fails because Roblox tightened its posture between attach and
// use — Hyperion revoking VM_READ, the process exiting, whatever — the error
// bubbles up untouched so the caller can decide what to do about it.

import { spawnSync } from "node:child_process";
import {
  CloseHandle,
  OpenProcess,
  PROCESS_QUERY_LIMITED_INFORMATION,
  PROCESS_VM_READ,
  PROCESS_VM_WRITE,
  PROCESS_VM_OPERATION,
  enumModules,
  getProcessImagePath,
  isWow64,
  GetLastError,
  ModuleEntry,
} from "./win32.js";

export interface RobloxProcess {
  pid: number;
  name: string;
  path: string;
  sessionId?: number;
  parentPid?: number;
}

export interface AttachedTarget {
  pid: number;
  handle: any; // koffi opaque
  path: string;
  is32Bit: boolean;
  access: number;
  attachedAt: number;
}

let current: AttachedTarget | null = null;

export const ROBLOX_PROCESS_NAMES = new Set([
  "RobloxPlayerBeta.exe",
  "RobloxStudioBeta.exe",
  "RobloxPlayerLauncher.exe",
  "RobloxCrashHandler.exe",
  "Windows10Universal.exe", // UWP wrapper for the Store build
]);

// Use PowerShell CIM to enumerate processes rather than an entire tlhelp32
// binding — costs ~80ms per call but sidesteps another chunk of Win32.
export function listRobloxProcesses(): RobloxProcess[] {
  const script = `
    $names = @('RobloxPlayerBeta','RobloxStudioBeta','RobloxPlayerLauncher','RobloxCrashHandler','Windows10Universal')
    Get-CimInstance Win32_Process | Where-Object { $names -contains $_.Name.Replace('.exe','') } |
      Select-Object ProcessId, Name, ExecutablePath, SessionId, ParentProcessId |
      ConvertTo-Json -Compress
  `;
  const res = spawnSync("powershell.exe", ["-NoProfile", "-Command", script], {
    encoding: "utf8",
  });
  if (res.status !== 0) return [];
  const raw = res.stdout.trim();
  if (!raw) return [];
  const parsed = JSON.parse(raw);
  const arr = Array.isArray(parsed) ? parsed : [parsed];
  return arr.map((p: any) => ({
    pid: p.ProcessId,
    name: p.Name,
    path: p.ExecutablePath,
    sessionId: p.SessionId,
    parentPid: p.ParentProcessId,
  }));
}

export function attach(pid: number, writable = false): AttachedTarget {
  const desired =
    PROCESS_QUERY_LIMITED_INFORMATION |
    PROCESS_VM_READ |
    (writable ? PROCESS_VM_WRITE | PROCESS_VM_OPERATION : 0);
  const h = OpenProcess(desired, 0, pid);
  if (!h) {
    const err = GetLastError();
    throw new Error(
      `OpenProcess(pid=${pid}, access=0x${desired.toString(16)}) failed: Win32 error ${err}${
        err === 5 ? " (ACCESS_DENIED — likely Hyperion-hardened; try Studio or an unhardened build)" : ""
      }`
    );
  }
  const path = getProcessImagePath(h) ?? "";
  const wow64 = isWow64(h);
  const target: AttachedTarget = {
    pid,
    handle: h,
    path,
    is32Bit: wow64,
    access: desired,
    attachedAt: Date.now(),
  };
  if (current) {
    CloseHandle(current.handle);
  }
  current = target;
  return target;
}

export function detach(): boolean {
  if (!current) return false;
  CloseHandle(current.handle);
  current = null;
  return true;
}

export function requireAttached(): AttachedTarget {
  if (!current) {
    throw new Error(
      "No process attached. Call list_roblox_processes then attach_process first."
    );
  }
  return current;
}

export function currentTarget(): AttachedTarget | null {
  return current;
}

export function currentModules(): ModuleEntry[] {
  const t = requireAttached();
  return enumModules(t.handle);
}

export function findModule(name: string): ModuleEntry | null {
  const mods = currentModules();
  const needle = name.toLowerCase();
  return (
    mods.find(
      (m) => m.baseName.toLowerCase() === needle
    ) ??
    mods.find((m) => m.baseName.toLowerCase().includes(needle)) ??
    null
  );
}
