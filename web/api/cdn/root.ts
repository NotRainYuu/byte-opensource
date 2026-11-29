import type { VercelRequest, VercelResponse } from '@vercel/node';
import { head } from '@vercel/blob';
import { Readable } from 'node:stream';
import { enforceCdnHost, applyBaseHeaders } from './_guard.js';
import { readManifest } from './_store.js';

// Named-alias dispatcher for cdn.projectbyte.cc. Every request to the cdn host
// except /api/cdn/* is rewritten here (see vercel.json). The dispatcher reads
// the first path segment and streams the matching installer payload from the
// committed manifest. Host-locked to cdn.projectbyte.cc via enforceCdnHost
// (localhost / .vercel.app allowed in non-production for preview deploys).

// Public alias -> canonical manifest entry name. Keep tight; unknown aliases
// 404 rather than falling back to the website.
const ALIAS: Record<string, string> = {
  module: 'module',
  injector: 'byte-injector',
  'byte-injector': 'byte-injector',
  ui: 'ui',
  exe: 'byte-exe',
  'byte-exe': 'byte-exe',
  'byte-installer': 'byte-installer',
  installer: 'byte-installer',
  roblox: 'roblox',
  robloxplayer: 'roblox',
  robloxplayerbeta: 'roblox',
  mcp: 'byte-mcp',
  'byte-mcp': 'byte-mcp',
};

// Display filename for Content-Disposition. Falls back to the manifest key.
const DISPLAY_FILENAME: Record<string, string> = {
  module: 'Module.dll',
  'byte-injector': 'Byte-Injector.exe',
  'byte-exe': 'Byte.exe',
  'byte-installer': 'ByteInstaller.exe',
  ui: 'ui.zip',
  roblox: 'RobloxPlayerBeta.dll',
  'byte-mcp': 'byte-mcp.zip',
};

const SEG_RE = /^[a-z0-9][a-z0-9-]{0,31}$/;

function requestedPath(req: VercelRequest): string {
  const raw = typeof req.url === 'string' ? req.url : '/';
  const q = raw.indexOf('?');
  const bare = q === -1 ? raw : raw.slice(0, q);
  return bare || '/';
}

function firstSegment(path: string): string {
  const stripped = path.replace(/^\/+/, '').replace(/\/+$/, '');
  if (stripped === '') return '';
  const first = stripped.split('/')[0] ?? '';
  return first.toLowerCase();
}

export default async function handler(req: VercelRequest, res: VercelResponse): Promise<void> {
  if (!enforceCdnHost(req, res)) return;
  applyBaseHeaders(res);

  if (req.method !== 'GET' && req.method !== 'HEAD') {
    res.status(405).end();
    return;
  }

  const path = requestedPath(req);
  const seg = firstSegment(path);

  // Bare domain and unknown-shape segments: deliberate 404.
  if (seg === '') {
    res.status(404).end();
    return;
  }
  if (!SEG_RE.test(seg)) {
    res.status(404).end();
    return;
  }

  const name = ALIAS[seg];
  if (!name) {
    res.status(404).end();
    return;
  }

  const manifest = await readManifest();
  const entry = manifest.entries[name];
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

  const filename = DISPLAY_FILENAME[name] ?? name;

  // Metadata-only response for HEAD.
  if (req.method === 'HEAD') {
    res.setHeader('Content-Type', 'application/octet-stream');
    res.setHeader('Content-Disposition', `attachment; filename="${filename}"`);
    res.setHeader('Content-Length', String(entry.size));
    res.setHeader('X-Content-Sha256', entry.sha256);
    res.setHeader('X-Byte-Alias', seg);
    res.setHeader('X-Byte-Name', name);
    res.setHeader('X-Byte-Filename', filename);
    res.setHeader('X-Byte-Version', entry.version);
    res.status(200).end();
    return;
  }

  const upstream = await fetch(blobUrl);
  if (!upstream.ok || !upstream.body) {
    res.status(502).end();
    return;
  }

  res.setHeader('Content-Type', 'application/octet-stream');
  res.setHeader('Content-Disposition', `attachment; filename="${filename}"`);
  res.setHeader('Content-Length', String(entry.size));
  res.setHeader('X-Content-Sha256', entry.sha256);
  res.setHeader('X-Byte-Alias', seg);
  res.setHeader('X-Byte-Name', name);
  res.setHeader('X-Byte-Filename', filename);
  res.setHeader('X-Byte-Version', entry.version);

  const nodeStream = Readable.fromWeb(upstream.body as unknown as import('node:stream/web').ReadableStream);
  nodeStream.on('error', () => {
    try { res.end(); } catch { /* already closed */ }
  });
  nodeStream.pipe(res);
}
