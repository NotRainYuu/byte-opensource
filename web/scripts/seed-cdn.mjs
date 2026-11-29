#!/usr/bin/env node
// One-shot CDN bootstrap. Uploads 5 payload files direct to Vercel Blob
// through the /api/seed handleUpload endpoint (bypasses the 4.5 MB function
// body cap). Writes cdn/manifest.latest.json with the resulting entries.
//
// Usage:
//   node scripts/seed-cdn.mjs [seed-dir] [manifest-out]
//
// Env:
//   SEED_SECRET  (default: the bootstrap value set on the Vercel project)
//   SEED_URL     (default: https://projectbyte.cc/api/seed)

import fs from 'node:fs';
import { createHash } from 'node:crypto';
import { upload } from '@vercel/blob/client';

const SEED_SECRET = process.env.SEED_SECRET || 'temp-seed-20261024-byte-cdn-bootstrap-xM3jR9k2';
const SEED_URL = process.env.SEED_URL || 'https://projectbyte.cc/api/seed';

const SEED_DIR = process.argv[2]
  || 'C:/Users/user/AppData/Local/Temp/claude/C--Users-user-AppData-Roaming-Claude-scratch-workspaces-fd99ae4e-c12c-4770-b83d-bbeb4cdc7469-4f3fcf17-e095-4b0c-94eb-00a7ba5e37fc-scratch-2026-10-24-6cf8af/ad0c59df-8173-4c3f-a382-a4c8c0eec4f8/scratchpad/cdn-seed';
const MANIFEST_OUT = process.argv[3] || 'api/cdn/manifest.latest.json';

const files = [
  { name: 'module',         version: '1.0.0',  basename: 'Module.dll',       disk: `${SEED_DIR}/module.bin` },
  { name: 'byte-exe',       version: '1.0.0',  basename: 'Byte.exe',         disk: `${SEED_DIR}/byte-exe.bin` },
  { name: 'byte-injector',  version: '1.0.0',  basename: 'Byte-Injector.exe',disk: `${SEED_DIR}/byte-injector.bin` },
  { name: 'ui',             version: '1.0.0',  basename: 'ui.zip',           disk: `${SEED_DIR}/ui.zip` },
  { name: 'byte-installer', version: '1.0.18', basename: 'ByteInstaller.exe',disk: `${SEED_DIR}/byte-installer.bin` },
];

async function waitSeedReady() {
  const deadline = Date.now() + 10 * 60 * 1000;
  while (Date.now() < deadline) {
    try {
      const r = await fetch(SEED_URL, {
        method: 'POST',
        headers: { 'content-type': 'application/json' },
        body: JSON.stringify({ type: 'blob.generate-client-token', payload: {} }),
      });
      if (r.status === 400 || r.status === 403 || r.status === 503) {
        console.log(`[ready] seed endpoint responding (HTTP ${r.status})`);
        return;
      }
      console.log(`[wait] HTTP ${r.status} — not yet, retrying in 10s`);
    } catch (e) {
      console.log(`[wait] fetch failed: ${e.message} — retrying in 10s`);
    }
    await new Promise((r) => setTimeout(r, 10_000));
  }
  throw new Error('seed endpoint not ready after 10 minutes');
}

async function publishOne(f) {
  const bytes = fs.readFileSync(f.disk);
  const sha256 = createHash('sha256').update(bytes).digest('hex');
  const pathname = `cdn/${f.name}/${f.version}/${f.basename}`;

  const blob = await upload(pathname, bytes, {
    access: 'public',
    handleUploadUrl: SEED_URL,
    contentType: 'application/octet-stream',
    clientPayload: JSON.stringify({
      secret: SEED_SECRET,
      name: f.name,
      version: f.version,
    }),
  });

  return {
    name: f.name,
    version: f.version,
    size: bytes.length,
    sha256,
    blobPathname: blob.pathname,
    uploadedAt: new Date().toISOString(),
  };
}

(async () => {
  await waitSeedReady();
  const entries = {};
  for (const f of files) {
    const kb = (fs.statSync(f.disk).size / 1024).toFixed(0);
    console.log(`[seed] ${f.name}@${f.version} (${kb} KB)`);
    const e = await publishOne(f);
    entries[e.name] = e;
    console.log(`       sha256=${e.sha256.slice(0, 16)}  blobPathname=${e.blobPathname}`);
  }
  const manifest = {
    version: '1',
    signedAt: new Date().toISOString(),
    entries,
    history: {},
    sig: null,
  };
  fs.writeFileSync(MANIFEST_OUT, JSON.stringify(manifest, null, 2) + '\n');
  console.log(`[done] manifest written to ${MANIFEST_OUT}`);
})().catch((e) => { console.error('FATAL', e); process.exit(1); });
