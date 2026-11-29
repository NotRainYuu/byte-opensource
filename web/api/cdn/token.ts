import type { VercelRequest, VercelResponse } from '@vercel/node';
import { enforceCdnHost, applyBaseHeaders, clientIp } from './_guard.js';
import { requestWorkerTokens } from './_auth.js';

// Token issuance proxy. Vercel is stateless here: the worker owns the license
// decision and the nonce DB. We forward the installer's { key, hwid_hash,
// files } request and relay the worker's response verbatim.

const NAME_RE = /^[a-z0-9][a-z0-9-]{0,31}$/;
const VERSION_RE = /^(current|\d+\.\d+\.\d+)$/;
const MAX_FILES = 16;

export default async function handler(req: VercelRequest, res: VercelResponse): Promise<void> {
  if (!enforceCdnHost(req, res)) return;
  applyBaseHeaders(res);

  if (req.method !== 'POST') {
    res.status(405).json({ error: 'method_not_allowed' });
    return;
  }

  const body = typeof req.body === 'object' && req.body !== null ? (req.body as Record<string, unknown>) : {};
  const key = typeof body.key === 'string' ? body.key.trim() : '';
  const hwid_hash = typeof body.hwid_hash === 'string' ? body.hwid_hash.trim() : '';
  const files = Array.isArray(body.files) ? body.files : null;

  if (!key || !hwid_hash || !files || files.length === 0 || files.length > MAX_FILES) {
    res.status(400).json({ error: 'bad_request' });
    return;
  }
  for (const f of files) {
    const file = f as { name?: unknown; version?: unknown } | null;
    if (!file || typeof file.name !== 'string' || typeof file.version !== 'string') {
      res.status(400).json({ error: 'bad_request' });
      return;
    }
    if (!NAME_RE.test(file.name) || !VERSION_RE.test(file.version)) {
      res.status(400).json({ error: 'bad_request' });
      return;
    }
  }

  const result = await requestWorkerTokens({
    key,
    hwid_hash,
    files: files as { name: string; version: string }[],
    clientIp: clientIp(req),
  });

  if (!result.ok) {
    if (result.retry_after) res.setHeader('Retry-After', String(result.retry_after));
    res.status(result.status).json({ error: result.error });
    return;
  }
  res.status(200).json({ tokens: result.tokens, expires_at: result.expires_at });
}
