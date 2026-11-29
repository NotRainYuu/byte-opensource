// Thin, opinionated koffi wrapper around the Win32 surface we use to inspect
// a running Roblox process from the outside: OpenProcess, ReadProcessMemory,
// EnumProcessModulesEx, GetModuleInformation, VirtualQueryEx, and friends.
//
// Everything here is external-only — we never inject, we never load into the
// target process. That keeps the MCP compatible with the current Hyperion
// posture: attempts against a hardened Roblox process will still fail at
// OpenProcess (ERROR_ACCESS_DENIED, 5) or return short reads, and that's
// surfaced to the caller as-is instead of pretending it worked.

import { createRequire } from "node:module";
import { isSea } from "node:sea";
import { dirname, join } from "node:path";

// koffi is a native addon, so the packaged byte-mcp.exe can't embed it; it
// ships in node_modules next to the exe and is loaded from there.
const koffi: any = createRequire(
  isSea() ? join(dirname(process.execPath), "byte-mcp.js") : import.meta.url
)("koffi");

const kernel32 = koffi.load("kernel32.dll");
const psapi = koffi.load("psapi.dll");
// advapi32/ntdll available if we ever need them; not loaded eagerly.

// ---------- primitive aliases ----------
export const HANDLE = "void*";
export const DWORD = "uint32";
export const SIZE_T = "size_t";
export const BOOL = "int32";
export const LPVOID = "void*";
export const LPCVOID = "void*";
export const HMODULE = "void*";

// ---------- structs ----------
// MODULEINFO — psapi.h. Pointer fields declared as uint64 so koffi returns
// them as plain numbers/BigInts we can arithmetic on, not opaque handles.
const MODULEINFO = koffi.struct("MODULEINFO", {
  lpBaseOfDll: "uint64",
  SizeOfImage: "uint32",
  __pad: "uint32",
  EntryPoint: "uint64",
});

// MEMORY_BASIC_INFORMATION — winnt.h (x64 layout)
const MEMORY_BASIC_INFORMATION = koffi.struct("MEMORY_BASIC_INFORMATION", {
  BaseAddress: "uint64",
  AllocationBase: "uint64",
  AllocationProtect: "uint32",
  __alignment1: "uint32",
  RegionSize: "uint64",
  State: "uint32",
  Protect: "uint32",
  Type: "uint32",
  __alignment2: "uint32",
});

// ---------- kernel32 ----------
export const OpenProcess = kernel32.func(
  "void* __stdcall OpenProcess(uint32 dwDesiredAccess, int32 bInheritHandle, uint32 dwProcessId)"
);

export const CloseHandle = kernel32.func(
  "int32 __stdcall CloseHandle(void* hObject)"
);

export const GetLastError = kernel32.func(
  "uint32 __stdcall GetLastError()"
);

export const ReadProcessMemory = kernel32.func(
  "int32 __stdcall ReadProcessMemory(void* hProcess, void* lpBaseAddress, _Out_ void* lpBuffer, size_t nSize, _Out_ size_t* lpNumberOfBytesRead)"
);

export const WriteProcessMemory = kernel32.func(
  "int32 __stdcall WriteProcessMemory(void* hProcess, void* lpBaseAddress, void* lpBuffer, size_t nSize, _Out_ size_t* lpNumberOfBytesWritten)"
);

export const VirtualQueryEx = kernel32.func(
  `size_t __stdcall VirtualQueryEx(
    void* hProcess,
    void* lpAddress,
    _Out_ MEMORY_BASIC_INFORMATION* lpBuffer,
    size_t dwLength
  )`
);

export const IsWow64Process = kernel32.func(
  "int32 __stdcall IsWow64Process(void* hProcess, _Out_ int32* Wow64Process)"
);

export const QueryFullProcessImageNameW = kernel32.func(
  "int32 __stdcall QueryFullProcessImageNameW(void* hProcess, uint32 dwFlags, _Out_ char16* lpExeName, _Inout_ uint32* lpdwSize)"
);

// ---------- psapi ----------
export const EnumProcessModulesEx = psapi.func(
  "int32 __stdcall EnumProcessModulesEx(void* hProcess, _Out_ void** lphModule, uint32 cb, _Out_ uint32* lpcbNeeded, uint32 dwFilterFlag)"
);

export const GetModuleFileNameExW = psapi.func(
  "uint32 __stdcall GetModuleFileNameExW(void* hProcess, void* hModule, _Out_ char16* lpFilename, uint32 nSize)"
);

export const GetModuleBaseNameW = psapi.func(
  "uint32 __stdcall GetModuleBaseNameW(void* hProcess, void* hModule, _Out_ char16* lpBaseName, uint32 nSize)"
);

export const GetModuleInformation = psapi.func(
  "int32 __stdcall GetModuleInformation(void* hProcess, void* hModule, _Out_ MODULEINFO* lpmodinfo, uint32 cb)"
);

// ---------- access rights ----------
export const PROCESS_QUERY_INFORMATION = 0x0400;
export const PROCESS_QUERY_LIMITED_INFORMATION = 0x1000;
export const PROCESS_VM_READ = 0x0010;
export const PROCESS_VM_WRITE = 0x0020;
export const PROCESS_VM_OPERATION = 0x0008;
export const PROCESS_ALL_ACCESS = 0x001fffff;

export const LIST_MODULES_ALL = 0x03;
export const LIST_MODULES_32BIT = 0x01;
export const LIST_MODULES_64BIT = 0x02;

// ---------- memory protect ----------
export const MEM_COMMIT = 0x1000;
export const MEM_RESERVE = 0x2000;
export const MEM_FREE = 0x10000;

export const PAGE_NOACCESS = 0x01;
export const PAGE_GUARD = 0x100;
export const PAGE_READONLY = 0x02;
export const PAGE_READWRITE = 0x04;
export const PAGE_WRITECOPY = 0x08;
export const PAGE_EXECUTE = 0x10;
export const PAGE_EXECUTE_READ = 0x20;
export const PAGE_EXECUTE_READWRITE = 0x40;
export const PAGE_EXECUTE_WRITECOPY = 0x80;

export const READABLE_PROTECTS =
  PAGE_READONLY |
  PAGE_READWRITE |
  PAGE_WRITECOPY |
  PAGE_EXECUTE_READ |
  PAGE_EXECUTE_READWRITE |
  PAGE_EXECUTE_WRITECOPY;

export interface Mbi {
  baseAddress: bigint;
  allocationBase: bigint;
  allocationProtect: number;
  regionSize: bigint;
  state: number;
  protect: number;
  type: number;
}

// Query a virtual region's info. Returns null when VirtualQueryEx fails
// (typically because the address is above the process's max user address).
export function virtualQuery(hProcess: any, address: bigint): Mbi | null {
  const buf: any = {};
  const size = koffi.sizeof(MEMORY_BASIC_INFORMATION);
  const written = VirtualQueryEx(hProcess, address, buf, size);
  if (!written) return null;
  return {
    baseAddress: BigInt(buf.BaseAddress),
    allocationBase: BigInt(buf.AllocationBase),
    allocationProtect: buf.AllocationProtect,
    regionSize: BigInt(buf.RegionSize),
    state: buf.State,
    protect: buf.Protect,
    type: buf.Type,
  };
}

// Read up to `size` bytes from `address` in the target. Returns a Buffer of
// the actual read length (may be short at region boundaries) or throws with
// the Win32 error code appended to the message.
export function readProcessMemory(
  hProcess: any,
  address: bigint,
  size: number
): Buffer {
  const buf = Buffer.alloc(size);
  const readOut: any = [0n];
  const ok = ReadProcessMemory(
    hProcess,
    address,
    buf,
    BigInt(size),
    readOut
  );
  if (!ok) {
    const err = GetLastError();
    throw new Error(`ReadProcessMemory failed at 0x${address.toString(16)} size ${size}: Win32 error ${err}`);
  }
  const read = Number(readOut[0]);
  return buf.subarray(0, read);
}

export function writeProcessMemory(
  hProcess: any,
  address: bigint,
  data: Buffer
): number {
  const writtenOut: any = [0n];
  const ok = WriteProcessMemory(
    hProcess,
    address,
    data,
    BigInt(data.length),
    writtenOut
  );
  if (!ok) {
    const err = GetLastError();
    throw new Error(`WriteProcessMemory failed at 0x${address.toString(16)} size ${data.length}: Win32 error ${err}`);
  }
  return Number(writtenOut[0]);
}

// Get a UTF-16 string out of a koffi char16 buffer, respecting written length.
export function readWStringBuffer(buf: Buffer, chars: number): string {
  // koffi puts UTF-16LE code units at 2 bytes each; strip after a NUL.
  const view = buf.subarray(0, chars * 2);
  const nul = view.indexOf(0x00, 0);
  const end = nul >= 0 && nul % 2 === 0 ? nul : view.length;
  return view.subarray(0, end).toString("utf16le");
}

export function getProcessImagePath(hProcess: any): string | null {
  const buf = Buffer.alloc(2 * 32768);
  const sizeInOut: any = [32768];
  const ok = QueryFullProcessImageNameW(hProcess, 0, buf, sizeInOut);
  if (!ok) return null;
  return readWStringBuffer(buf, Number(sizeInOut[0]));
}

export function isWow64(hProcess: any): boolean {
  const out: any = [0];
  const ok = IsWow64Process(hProcess, out);
  if (!ok) return false;
  return Number(out[0]) !== 0;
}

export interface ModuleEntry {
  handle: bigint;
  baseAddress: bigint;
  size: number;
  entryPoint: bigint;
  baseName: string;
  fileName: string;
}

export function enumModules(hProcess: any): ModuleEntry[] {
  // Two-pass: first query needed size, then fetch handles.
  const capacityBytes = 4 * 8192; // room for 8192 modules — Roblox is well under this.
  const handles = Buffer.alloc(capacityBytes * 2); // over-allocate to be safe.
  const neededOut: any = [0];
  const ok = EnumProcessModulesEx(
    hProcess,
    handles,
    handles.length,
    neededOut,
    LIST_MODULES_ALL
  );
  if (!ok) {
    const err = GetLastError();
    throw new Error(`EnumProcessModulesEx failed: Win32 error ${err}`);
  }
  const needed = Number(neededOut[0]);
  const count = Math.min(needed / 8, handles.length / 8);
  const modules: ModuleEntry[] = [];
  for (let i = 0; i < count; i++) {
    const h = handles.readBigUInt64LE(i * 8);
    if (h === 0n) continue;
    const nameBuf = Buffer.alloc(2 * 260);
    const baseNameChars = GetModuleBaseNameW(hProcess, h, nameBuf, 260);
    const baseName = baseNameChars ? readWStringBuffer(nameBuf, baseNameChars) : "";
    const pathBuf = Buffer.alloc(2 * 32768);
    const pathChars = GetModuleFileNameExW(hProcess, h, pathBuf, 32768);
    const fileName = pathChars ? readWStringBuffer(pathBuf, pathChars) : "";
    const info: any = {};
    const okInfo = GetModuleInformation(
      hProcess,
      h,
      info,
      koffi.sizeof(MODULEINFO)
    );
    modules.push({
      handle: h,
      baseAddress: okInfo ? BigInt(info.lpBaseOfDll) : 0n,
      size: okInfo ? info.SizeOfImage : 0,
      entryPoint: okInfo ? BigInt(info.EntryPoint) : 0n,
      baseName,
      fileName,
    });
  }
  return modules;
}
