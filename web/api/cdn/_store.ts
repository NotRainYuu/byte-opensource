import { head } from '@vercel/blob';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

// Manifest loader. The manifest is colocated at api/cdn/manifest.latest.json
// and shipped alongside every api/cdn/*.ts function via vercel.json
// functions.includeFiles. We read it lazily with fs on first use rather than
// through a static JSON import because Vercel's bundler does not reliably
// inline JSON imports into the ESM function bundle (verified: static import
// crashed every store-dependent handler with FUNCTION_INVOCATION_FAILED).

export interface ManifestEntry {
  name: string;
  version: string;
  size: number;
  sha256: string;
  blobPathname: string;
  uploadedAt: string;
  restricted?: boolean;
}

export interface Manifest {
  version: string;
  signedAt: string;
  entries: Record<string, ManifestEntry>;
  history?: Record<string, ManifestEntry[]>;
  sig?: string | null;
}

const HERE = dirname(fileURLToPath(import.meta.url));
const MANIFEST_PATH = join(HERE, 'manifest.latest.json');

const EMPTY_MANIFEST: Manifest = {
  version: '0',
  signedAt: new Date(0).toISOString(),
  entries: {},
  history: {},
  sig: null,
};

let cached: Manifest | null = null;

export async function readManifest(): Promise<Manifest> {
  if (cached) return cached;
  try {
    const raw = await readFile(MANIFEST_PATH, 'utf8');
    const parsed = JSON.parse(raw) as Manifest;
    cached = parsed;
    return parsed;
  } catch {
    return EMPTY_MANIFEST;
  }
}

export function entryFor(m: Manifest, name: string, version: string): ManifestEntry | null {
  const cur = m.entries[name];
  if (cur && cur.version === version) return cur;
  const hist = m.history?.[name] ?? [];
  return hist.find((e) => e.version === version) ?? null;
}

export async function blobSignedUrl(pathname: string): Promise<string | null> {
  try {
    const h = await head(pathname);
    return h.url ?? null;
  } catch {
    return null;
  }
}
