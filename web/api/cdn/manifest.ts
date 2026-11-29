import type { VercelRequest, VercelResponse } from '@vercel/node';
import { enforceCdnHost, applyBaseHeaders } from './_guard.js';
import { readManifest } from './_store.js';

export default async function handler(req: VercelRequest, res: VercelResponse): Promise<void> {
  if (!enforceCdnHost(req, res)) return;
  applyBaseHeaders(res);

  if (req.method !== 'GET') {
    res.status(405).end();
    return;
  }

  const m = await readManifest();

  // Public manifest: omit blobPathname and strip restricted entries.
  // blobPathname is a server-side secret — exposing it would let anyone with
  // the Blob public URL bypass the token gate.
  const safe: Record<string, { version: string; size: number; sha256: string; uploadedAt: string }> = {};
  for (const [name, e] of Object.entries(m.entries)) {
    if (e.restricted) continue;
    safe[name] = { version: e.version, size: e.size, sha256: e.sha256, uploadedAt: e.uploadedAt };
  }

  res.status(200).json({
    version: m.version,
    signedAt: m.signedAt,
    entries: safe,
  });
}
