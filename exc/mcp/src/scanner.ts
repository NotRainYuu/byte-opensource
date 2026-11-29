// AOB pattern scanner with '?' / '??' wildcard bytes. Scans either a single
// module's image range or every readable region in the process.
//
// Reading is chunked: for each region we call ReadProcessMemory in slabs
// (default 4 MB) and match Boyer-Moore-Horspool style — for wildcards we fall
// back to per-position matching. Roblox binaries are on the order of tens of
// MB so a full-module scan lands in tens of milliseconds via bulk reads.

import { readProcessMemory } from "./win32.js";
import { requireAttached, findModule } from "./process.js";
import { iterReadableRegions } from "./memory.js";

export interface CompiledPattern {
  bytes: number[]; // 0-255 for literal bytes; -1 for wildcard
  size: number;
}

export function parsePattern(pattern: string): CompiledPattern {
  const toks = pattern
    .replace(/\s+/g, " ")
    .trim()
    .split(" ")
    .filter((s) => s.length > 0);
  const bytes = toks.map((tok) => {
    if (tok === "?" || tok === "??") return -1;
    if (/^[0-9a-fA-F]{2}$/.test(tok)) return parseInt(tok, 16);
    if (/^\?[0-9a-fA-F]$/.test(tok) || /^[0-9a-fA-F]\?$/.test(tok)) return -1;
    throw new Error(`Bad pattern token: '${tok}'`);
  });
  if (bytes.length === 0) throw new Error("Empty pattern");
  return { bytes, size: bytes.length };
}

export function matchAt(buf: Buffer, off: number, pat: CompiledPattern): boolean {
  if (off + pat.size > buf.length) return false;
  for (let i = 0; i < pat.size; i++) {
    const p = pat.bytes[i];
    if (p === -1) continue;
    if (buf[off + i] !== p) return false;
  }
  return true;
}

export interface ScanResult {
  address: string; // "0x..."
  region: string;  // "module:offset" or "0x..."
}

export interface ScanOptions {
  module?: string; // limit to this module's image range
  maxResults?: number;
  chunkSize?: number;
  writableOnly?: boolean;
  executableOnly?: boolean;
}

const PAGE_EXECUTE_MASK = 0xf0;
const PAGE_WRITE_MASK = 0x0c | 0xc0;

export function scanPattern(pattern: string, opts: ScanOptions = {}): ScanResult[] {
  const pat = parsePattern(pattern);
  const t = requireAttached();
  const maxResults = opts.maxResults ?? 128;
  const chunk = Math.max(pat.size * 2, opts.chunkSize ?? 4 * 1024 * 1024);
  const results: ScanResult[] = [];

  const scanRange = (start: bigint, size: bigint, label: string) => {
    let cursor = start;
    const end = start + size;
    let carry: Buffer | null = null;
    let carryAddr = 0n;
    while (cursor < end && results.length < maxResults) {
      const want = Number(end - cursor < BigInt(chunk) ? end - cursor : BigInt(chunk));
      let buf: Buffer;
      try {
        buf = readProcessMemory(t.handle, cursor, want);
      } catch {
        // Skip unreadable slab and advance by chunk.
        cursor += BigInt(want);
        carry = null;
        continue;
      }
      let joined = buf;
      let joinedStart = cursor;
      if (carry && carryAddr + BigInt(carry.length) === cursor) {
        joined = Buffer.concat([carry, buf]);
        joinedStart = carryAddr;
      }
      const stopAt = joined.length - pat.size + 1;
      for (let i = 0; i < stopAt; i++) {
        if (matchAt(joined, i, pat)) {
          const addr = joinedStart + BigInt(i);
          results.push({
            address: "0x" + addr.toString(16),
            region: label,
          });
          if (results.length >= maxResults) return;
        }
      }
      // Keep last (pat.size - 1) bytes as carry for cross-slab matches.
      const carryLen = Math.min(pat.size - 1, joined.length);
      carry = joined.subarray(joined.length - carryLen);
      carryAddr = joinedStart + BigInt(joined.length - carryLen);
      cursor += BigInt(buf.length);
      if (buf.length === 0) break;
    }
  };

  if (opts.module) {
    const mod = findModule(opts.module);
    if (!mod) throw new Error(`Module not found: ${opts.module}`);
    scanRange(mod.baseAddress, BigInt(mod.size), `${mod.baseName}+0`);
    return results;
  }

  for (const mbi of iterReadableRegions()) {
    if (opts.executableOnly && (mbi.protect & PAGE_EXECUTE_MASK) === 0) continue;
    if (opts.writableOnly && (mbi.protect & PAGE_WRITE_MASK) === 0) continue;
    scanRange(mbi.baseAddress, mbi.regionSize, "0x" + mbi.baseAddress.toString(16));
    if (results.length >= maxResults) break;
  }
  return results;
}
