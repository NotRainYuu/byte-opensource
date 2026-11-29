// Typed reads, pointer chains, region enumeration. Sits on top of process.ts.

import {
  MEM_COMMIT,
  READABLE_PROTECTS,
  Mbi,
  readProcessMemory,
  virtualQuery,
  writeProcessMemory,
} from "./win32.js";
import { requireAttached } from "./process.js";

export type PrimitiveType =
  | "u8"
  | "i8"
  | "u16"
  | "i16"
  | "u32"
  | "i32"
  | "u64"
  | "i64"
  | "f32"
  | "f64"
  | "ptr"
  | "bool"
  | "cstr"
  | "wstr";

export function readBytes(address: bigint, size: number): Buffer {
  const t = requireAttached();
  return readProcessMemory(t.handle, address, size);
}

export function writeBytes(address: bigint, data: Buffer): number {
  const t = requireAttached();
  return writeProcessMemory(t.handle, address, data);
}

export function readTyped(address: bigint, type: PrimitiveType, opts?: { maxLen?: number }): any {
  const t = requireAttached();
  switch (type) {
    case "u8":
      return readProcessMemory(t.handle, address, 1).readUInt8(0);
    case "i8":
      return readProcessMemory(t.handle, address, 1).readInt8(0);
    case "u16":
      return readProcessMemory(t.handle, address, 2).readUInt16LE(0);
    case "i16":
      return readProcessMemory(t.handle, address, 2).readInt16LE(0);
    case "u32":
      return readProcessMemory(t.handle, address, 4).readUInt32LE(0);
    case "i32":
      return readProcessMemory(t.handle, address, 4).readInt32LE(0);
    case "u64":
      return "0x" + readProcessMemory(t.handle, address, 8).readBigUInt64LE(0).toString(16);
    case "i64":
      return readProcessMemory(t.handle, address, 8).readBigInt64LE(0).toString();
    case "f32":
      return readProcessMemory(t.handle, address, 4).readFloatLE(0);
    case "f64":
      return readProcessMemory(t.handle, address, 8).readDoubleLE(0);
    case "ptr":
      return "0x" + readProcessMemory(t.handle, address, t.is32Bit ? 4 : 8)
        .readBigUInt64LE(0)
        .toString(16);
    case "bool":
      return readProcessMemory(t.handle, address, 1).readUInt8(0) !== 0;
    case "cstr": {
      const max = Math.min(opts?.maxLen ?? 512, 8192);
      const buf = readProcessMemory(t.handle, address, max);
      const nul = buf.indexOf(0);
      return buf.subarray(0, nul >= 0 ? nul : buf.length).toString("utf8");
    }
    case "wstr": {
      const max = Math.min(opts?.maxLen ?? 512, 8192);
      const buf = readProcessMemory(t.handle, address, max * 2);
      let end = buf.length;
      for (let i = 0; i + 1 < buf.length; i += 2) {
        if (buf.readUInt16LE(i) === 0) { end = i; break; }
      }
      return buf.subarray(0, end).toString("utf16le");
    }
  }
  throw new Error(`Unknown type: ${type}`);
}

// Follow: (((base + off[0]) -> ptr) + off[1] -> ptr) ... + off[n]
// The final offset is *not* dereferenced — it's returned as an address.
export function resolveChain(base: bigint, offsets: bigint[]): bigint {
  const t = requireAttached();
  if (offsets.length === 0) return base;
  let cur = base;
  const ptrSize = t.is32Bit ? 4 : 8;
  for (let i = 0; i < offsets.length - 1; i++) {
    const addr = cur + offsets[i];
    const buf = readProcessMemory(t.handle, addr, ptrSize);
    cur = t.is32Bit
      ? BigInt(buf.readUInt32LE(0))
      : buf.readBigUInt64LE(0);
    if (cur === 0n) {
      throw new Error(`Pointer chain null at step ${i} (addr 0x${addr.toString(16)})`);
    }
  }
  return cur + offsets[offsets.length - 1];
}

// Enumerate committed, readable regions across the target's address space.
export function* iterReadableRegions(maxRegionBytes = 512 * 1024 * 1024): Generator<Mbi> {
  const t = requireAttached();
  let addr = 0n;
  const limit = t.is32Bit ? 0x7fff_0000n : 0x7fff_ffff_0000n;
  while (addr < limit) {
    const mbi = virtualQuery(t.handle, addr);
    if (!mbi) break;
    const next = mbi.baseAddress + mbi.regionSize;
    if (
      mbi.state === MEM_COMMIT &&
      (mbi.protect & READABLE_PROTECTS) !== 0 &&
      (mbi.protect & 0x100) === 0 && // no PAGE_GUARD
      mbi.regionSize <= BigInt(maxRegionBytes)
    ) {
      yield mbi;
    }
    if (next <= addr) break;
    addr = next;
  }
}
