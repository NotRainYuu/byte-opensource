// Vercel-side CDN auth. The worker (src/cdn.js in byte-license) is the
// license authority and the sole owner of nonces; this module only verifies
// HMAC tokens locally and proxies license checks + nonce consumption to it.
//
// Shared with the worker:
//   CDN_TOKEN_SECRET   — HMAC key for `v1.<payload>.<sig>` tokens
//   CDN_SHARED_SECRET  — bearer-style header the worker trusts

import { createHmac, timingSafeEqual } from 'node:crypto';

const CDN_TOKEN_SECRET = process.env.CDN_TOKEN_SECRET ?? '';
const CDN_SHARED_SECRET = process.env.CDN_SHARED_SECRET ?? '';
const WORKER_URL = process.env.WORKER_URL ?? '';

export interface Claims {
  f: string;    // file name
  v: string;    // version
  n: string;    // nonce (hex)
  exp: number;  // unix seconds
  kh: string;   // 'ticket' for installer tickets, otherwise sha256(key).slice(0,32)
}

function b64urlDecode(s: string): Buffer {
  const pad = (4 - (s.length % 4)) % 4;
  return Buffer.from(s.replace(/-/g, '+').replace(/_/g, '/') + '='.repeat(pad), 'base64');
}

function hmacB64Url(payload: string): string {
  if (!CDN_TOKEN_SECRET) throw new Error('CDN_TOKEN_SECRET not set');
  return createHmac('sha256', CDN_TOKEN_SECRET)
    .update(payload)
    .digest('base64')
    .replace(/\+/g, '-')
    .replace(/\//g, '_')
    .replace(/=+$/, '');
}

/**
 * Verify a `v1.<payload>.<sig>` token locally. Matches the worker's
 * verifyCdnToken contract byte-for-byte: same HMAC input (the payload
 * segment), same base64url encoding, same shape checks.
 *
 * Returns the claims on success, null on any failure. Never calls out.
 */
export function verifyToken(token: string): Claims | null {
  if (typeof token !== 'string' || token.length > 1024) return null;
  const parts = token.split('.');
  if (parts.length !== 3 || parts[0] !== 'v1') return null;
  const [, payload, sig] = parts;
  if (!payload || !sig) return null;

  let expect: string;
  try { expect = hmacB64Url(payload); } catch { return null; }
  const a = Buffer.from(sig);
  const b = Buffer.from(expect);
  if (a.length !== b.length) return null;
  if (!timingSafeEqual(a, b)) return null;

  let claims: Claims;
  try {
    claims = JSON.parse(b64urlDecode(payload).toString('utf8')) as Claims;
  } catch {
    return null;
  }
  if (!claims || typeof claims.f !== 'string' || typeof claims.v !== 'string') return null;
  if (typeof claims.n !== 'string' || !/^[a-f0-9]{32}$/.test(claims.n)) return null;
  if (typeof claims.exp !== 'number' || claims.exp * 1000 <= Date.now()) return null;
  return claims;
}

/** Common header shape used on both proxied calls. */
function workerHeaders(clientIp: string): Record<string, string> {
  return {
    'content-type': 'application/json',
    'x-byte-cdn-secret': CDN_SHARED_SECRET,
    'x-byte-cdn-client-ip': clientIp.slice(0, 64),
    'user-agent': 'byte-cdn-vercel/1.0',
  };
}

export type MintResult =
  | { ok: true; tokens: Record<string, string>; expires_at: string }
  | { ok: false; status: number; error: string; retry_after?: number };

/**
 * Ask the worker to validate the license + HWID and mint one HMAC token per
 * requested file. The CDN never sees the license status directly — the worker
 * decides and the CDN forwards the decision.
 */
export async function requestWorkerTokens(input: {
  key: string;
  hwid_hash: string;
  files: { name: string; version: string }[];
  clientIp: string;
}): Promise<MintResult> {
  if (!WORKER_URL || !CDN_SHARED_SECRET) {
    return { ok: false, status: 503, error: 'cdn_not_configured' };
  }
  let r: Response;
  try {
    r = await fetch(`${WORKER_URL.replace(/\/$/, '')}/v1/cdn/token`, {
      method: 'POST',
      headers: workerHeaders(input.clientIp),
      body: JSON.stringify({ key: input.key, hwid_hash: input.hwid_hash, files: input.files }),
    });
  } catch {
    return { ok: false, status: 502, error: 'worker_unreachable' };
  }

  const data = (await r.json().catch(() => null)) as Record<string, unknown> | null;
  if (!r.ok) {
    const retryAfter = Number(r.headers.get('retry-after')) || undefined;
    return {
      ok: false,
      status: r.status,
      error: typeof data?.error === 'string' ? data.error : 'worker_error',
      ...(retryAfter ? { retry_after: retryAfter } : {}),
    };
  }
  const tokens = data?.tokens;
  const expires_at = data?.expires_at;
  if (typeof tokens !== 'object' || tokens === null || typeof expires_at !== 'string') {
    return { ok: false, status: 502, error: 'worker_bad_shape' };
  }
  return { ok: true, tokens: tokens as Record<string, string>, expires_at };
}

export type ConsumeResult =
  | { ok: true; file: string; version: string }
  | { ok: false; status: number; error: string; retry_after?: number };

/**
 * Burn the nonce at the worker. The worker returns 410 if the token has
 * already been used or expired, which this surface forwards as 410 Gone.
 */
export async function consumeWorkerToken(token: string, clientIp: string): Promise<ConsumeResult> {
  if (!WORKER_URL || !CDN_SHARED_SECRET) {
    return { ok: false, status: 503, error: 'cdn_not_configured' };
  }
  let r: Response;
  try {
    r = await fetch(`${WORKER_URL.replace(/\/$/, '')}/v1/cdn/consume`, {
      method: 'POST',
      headers: workerHeaders(clientIp),
      body: JSON.stringify({ token }),
    });
  } catch {
    return { ok: false, status: 502, error: 'worker_unreachable' };
  }

  const data = (await r.json().catch(() => null)) as Record<string, unknown> | null;
  if (!r.ok) {
    const retryAfter = Number(r.headers.get('retry-after')) || undefined;
    return {
      ok: false,
      status: r.status,
      error: typeof data?.error === 'string' ? data.error : 'worker_error',
      ...(retryAfter ? { retry_after: retryAfter } : {}),
    };
  }
  const file = data?.file;
  const version = data?.version;
  if (typeof file !== 'string' || typeof version !== 'string') {
    return { ok: false, status: 502, error: 'worker_bad_shape' };
  }
  return { ok: true, file, version };
}
