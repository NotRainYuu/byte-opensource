// One-shot CDN seed endpoint, using the @vercel/blob/client handleUpload
// pattern so the client can push files larger than Vercel's 4.5 MB body cap
// directly to blob.vercel-storage.com. The function only mediates: it issues
// a short-lived client token after SEED_SECRET auth, then observes the
// completion callback. Delete after seeding.

import type { VercelRequest, VercelResponse } from '@vercel/node';
import { handleUpload, type HandleUploadBody } from '@vercel/blob/client';

const SEED_SECRET = process.env.SEED_SECRET ?? '';

const NAME_RE = /^[a-z0-9][a-z0-9-]{0,31}$/;
const VERSION_RE = /^[0-9]+\.[0-9]+\.[0-9]+$/;

export default async function handler(req: VercelRequest, res: VercelResponse): Promise<void> {
  if (req.method !== 'POST') {
    res.status(405).json({ error: 'method_not_allowed' });
    return;
  }
  if (!SEED_SECRET) {
    res.status(503).json({ error: 'disabled' });
    return;
  }

  const body = (typeof req.body === 'object' && req.body !== null) ? (req.body as HandleUploadBody) : null;
  if (!body) {
    res.status(400).json({ error: 'bad_body' });
    return;
  }

  try {
    const jsonResponse = await handleUpload({
      body,
      request: req as unknown as Request,
      onBeforeGenerateToken: async (_pathname, clientPayloadRaw) => {
        let payload: { secret?: string; name?: string; version?: string } = {};
        try {
          payload = clientPayloadRaw ? JSON.parse(clientPayloadRaw) : {};
        } catch {
          throw new Error('bad_client_payload');
        }
        if (!payload.secret || payload.secret !== SEED_SECRET) throw new Error('forbidden');
        if (!payload.name || !NAME_RE.test(payload.name)) throw new Error('bad_name');
        if (!payload.version || !VERSION_RE.test(payload.version)) throw new Error('bad_version');

        return {
          allowedContentTypes: ['application/octet-stream'],
          addRandomSuffix: true,
          maximumSizeInBytes: 200 * 1024 * 1024,
          tokenPayload: JSON.stringify({ name: payload.name, version: payload.version }),
        };
      },
      onUploadCompleted: async () => {
        // No-op: the client echoes blob.pathname back and writes the manifest locally.
      },
    });
    res.status(200).json(jsonResponse);
  } catch (e) {
    const msg = e instanceof Error ? e.message : String(e);
    const code = /forbidden/.test(msg) ? 403 : 400;
    res.status(code).json({ error: msg });
  }
}
