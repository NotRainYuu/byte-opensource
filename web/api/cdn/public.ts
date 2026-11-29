import type { VercelRequest, VercelResponse } from '@vercel/node';
import { head } from '@vercel/blob';
import { Readable } from 'node:stream';
import { enforceCdnHost, applyBaseHeaders } from './_guard.js';
import { readManifest, entryFor } from './_store.js';

// Unauthenticated installer-payload fetch. Host-locked to cdn.projectbyte.cc.
//
// ByteInstaller runs without a license context in-process (the license is
// entered later in Byte itself), so the HMAC-token flow in /api/cdn/download
// is not viable for it. The GitHub source it previously used
// (raw.githubusercontent.com/user9127/byte-exec-public) had the same posture
// — anyone with the URL could download — so routing to this endpoint keeps
// parity while cutting the GitHub dependency and letting the manifest be the
// single source of truth for versioning.
//
// Private authenticated flows (updates, module hot-swap, etc.) continue to
// use /api/cdn/token + /api/cdn/download.

const NAME_RE = /^[a-z0-9][a-z0-9-]{0,31}$/;
const VERSION_RE = /^(current|\d+\.\d+\.\d+)$/;

export default async function handler(req: VercelRequest, res: VercelResponse): Promise<void> {
  if (!enforceCdnHost(req, res)) return;
  applyBaseHeaders(res);

  if (req.method !== 'GET') {
    res.status(405).end();
    return;
  }

  const f = typeof req.query.f === 'string' ? req.query.f : '';
  const v = typeof req.query.v === 'string' ? req.query.v : 'current';
  if (!NAME_RE.test(f) || !VERSION_RE.test(v)) {
    res.status(400).end();
    return;
  }

  // Aliases let older installers that ask for a legacy key still resolve the
  // current manifest entry (the RobloxPlayerBeta payload is stored as "roblox").
  const ALIASES: Record<string, string> = { 'roblox-player-beta': 'roblox', 'robloxplayerbeta': 'roblox' };
  const key = ALIASES[f] ?? f;

  const manifest = await readManifest();
  const entry = v === 'current' ? manifest.entries[key] : entryFor(manifest, key, v);
  if (!entry || entry.restricted) {
    res.status(404).end();
    return;
  }

  let blobUrl: string | null = null;
  try {
    const h = await head(entry.blobPathname);
    blobUrl = h.url ?? null;
  } catch {
    res.status(404).end();
    return;
  }
  if (!blobUrl) {
    res.status(404).end();
    return;
  }

  const upstream = await fetch(blobUrl);
  if (!upstream.ok || !upstream.body) {
    res.status(502).end();
    return;
  }

  res.setHeader('Content-Type', 'application/octet-stream');
  res.setHeader('Content-Disposition', `attachment; filename="${f}"`);
  res.setHeader('Content-Length', String(entry.size));
  res.setHeader('X-Content-Sha256', entry.sha256);

  const nodeStream = Readable.fromWeb(upstream.body as unknown as import('node:stream/web').ReadableStream);
  nodeStream.on('error', () => {
    try { res.end(); } catch { /* already closed */ }
  });
  nodeStream.pipe(res);
}
