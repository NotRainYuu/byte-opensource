import type { VercelRequest, VercelResponse } from '@vercel/node';
import { head } from '@vercel/blob';
import { Readable } from 'node:stream';
import { enforceCdnHost, applyBaseHeaders, clientIp } from './_guard.js';
import { verifyToken, consumeWorkerToken } from './_auth.js';
import { readManifest, entryFor } from './_store.js';

// Download flow:
//   1. GET /api/cdn/download?t=<token>&f=<name>&v=<version>
//   2. Verify HMAC locally against CDN_TOKEN_SECRET (shared with worker).
//   3. Cross-check f/v when the client sent them (defence-in-depth).
//   4. Resolve the blob pathname from the committed manifest.
//   5. Burn the nonce at the worker (/v1/cdn/consume). If the worker says 410
//      — token already consumed or expired — we stop here and never stream.
//   6. head() the blob to get a signed URL, stream to client.

export default async function handler(req: VercelRequest, res: VercelResponse): Promise<void> {
  if (!enforceCdnHost(req, res)) return;
  applyBaseHeaders(res);

  if (req.method !== 'GET') {
    res.status(405).end();
    return;
  }

  const t = typeof req.query.t === 'string' ? req.query.t : '';
  if (!t) {
    res.status(400).end();
    return;
  }

  const claims = verifyToken(t);
  if (!claims) {
    res.status(410).end();
    return;
  }

  const qf = typeof req.query.f === 'string' ? req.query.f : '';
  const qv = typeof req.query.v === 'string' ? req.query.v : '';
  if ((qf && qf !== claims.f) || (qv && qv !== claims.v)) {
    res.status(400).end();
    return;
  }

  const manifest = await readManifest();
  const entry = entryFor(manifest, claims.f, claims.v);
  if (!entry) {
    res.status(404).end();
    return;
  }

  const consume = await consumeWorkerToken(t, clientIp(req));
  if (!consume.ok) {
    if (consume.retry_after) res.setHeader('Retry-After', String(consume.retry_after));
    res.status(consume.status).end();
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
  res.setHeader('Content-Disposition', `attachment; filename="${claims.f}"`);
  res.setHeader('Content-Length', String(entry.size));
  res.setHeader('X-Content-Sha256', entry.sha256);

  const nodeStream = Readable.fromWeb(upstream.body as unknown as import('node:stream/web').ReadableStream);
  nodeStream.on('error', () => {
    try { res.end(); } catch { /* already closed */ }
  });
  nodeStream.pipe(res);
}
