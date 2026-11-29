#!/usr/bin/env node
// cdn-publish — publish, list, or rollback artifacts tracked in cdn/manifest.latest.json
//
// Usage:
//   node scripts/cdn-publish.mjs publish  --name <name> --file <path> --version <x.y.z> [--restricted] [--no-git]
//   node scripts/cdn-publish.mjs list
//   node scripts/cdn-publish.mjs rollback --name <name> --to <x.y.z>
//
// Env required: BLOB_READ_WRITE_TOKEN, CDN_HMAC_SECRET
// Immutable versioning: a published (name, version) pair cannot be overwritten; bump the version instead.

import { readFile, writeFile } from 'node:fs/promises';
import { createReadStream, statSync, existsSync } from 'node:fs';
import { createHash, createHmac } from 'node:crypto';
import { basename, join, resolve } from 'node:path';
import { execFileSync } from 'node:child_process';
import { put } from '@vercel/blob';

const ROOT = process.cwd();
const MANIFEST_PATH = join(ROOT, 'api', 'cdn', 'manifest.latest.json');
const MANIFEST_SCHEMA = '1';

function parseArgs(argv) {
  const out = { _: [] };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a.startsWith('--')) {
      const key = a.slice(2);
      const peek = argv[i + 1];
      if (peek && !peek.startsWith('--')) { out[key] = peek; i++; }
      else out[key] = true;
    } else {
      out._.push(a);
    }
  }
  return out;
}

function sh(cmd, args) {
  return execFileSync(cmd, args, { stdio: ['ignore', 'pipe', 'inherit'] }).toString().trim();
}

async function sha256File(path) {
  return new Promise((resolveP, rejectP) => {
    const h = createHash('sha256');
    const s = createReadStream(path);
    s.on('data', (c) => h.update(c));
    s.on('end', () => resolveP(h.digest('hex')));
    s.on('error', rejectP);
  });
}

async function readManifest() {
  if (!existsSync(MANIFEST_PATH)) {
    return { version: MANIFEST_SCHEMA, signedAt: new Date().toISOString(), entries: {}, history: {}, sig: null };
  }
  return JSON.parse(await readFile(MANIFEST_PATH, 'utf8'));
}

function signManifest(m) {
  const secret = process.env.CDN_HMAC_SECRET;
  if (!secret) return null;
  const { sig: _ignored, ...rest } = m;
  const canonical = JSON.stringify(rest);
  return createHmac('sha256', secret).update(canonical).digest('hex');
}

async function writeManifest(m) {
  m.signedAt = new Date().toISOString();
  m.sig = signManifest(m);
  const body = JSON.stringify(m, null, 2) + '\n';
  await writeFile(MANIFEST_PATH, body);
}

async function cmdPublish(args) {
  const name = args.name;
  const file = args.file;
  const version = args.version;
  const restricted = !!args.restricted;
  const noGit = !!args['no-git'];

  if (!name || !file || !version) throw new Error('publish needs --name, --file, --version');
  if (!/^[a-zA-Z0-9_.-]{1,64}$/.test(name)) throw new Error('--name has illegal chars (allowed: [a-zA-Z0-9_.-])');
  if (!/^[0-9]+\.[0-9]+\.[0-9]+$/.test(version)) throw new Error('--version must be x.y.z');

  const absFile = resolve(file);
  if (!existsSync(absFile)) throw new Error(`file not found: ${absFile}`);
  const stat = statSync(absFile);
  const sha = await sha256File(absFile);

  const manifest = await readManifest();

  const hist = manifest.history?.[name] ?? [];
  const cur = manifest.entries[name];
  if (cur?.version === version || hist.some((e) => e.version === version)) {
    throw new Error(`${name}@${version} already published — bump the version (versions are immutable)`);
  }

  const blobToken = process.env.BLOB_READ_WRITE_TOKEN;
  if (!blobToken) throw new Error('BLOB_READ_WRITE_TOKEN not set');

  const basePath = `cdn/${name}/${version}/${basename(absFile)}`;

  console.log(`[publish] ${name}@${version}  size=${stat.size}  sha256=${sha}`);
  console.log(`[publish] uploading to blob: ${basePath}`);

  const stream = createReadStream(absFile);
  const uploaded = await put(basePath, stream, {
    access: 'public',
    token: blobToken,
    addRandomSuffix: true,
    contentType: 'application/octet-stream',
  });

  const entry = {
    name,
    version,
    size: stat.size,
    sha256: sha,
    blobPathname: uploaded.pathname,
    uploadedAt: new Date().toISOString(),
    ...(restricted ? { restricted: true } : {}),
  };

  if (manifest.entries[name]) {
    manifest.history = manifest.history ?? {};
    manifest.history[name] = [...(manifest.history[name] ?? []), manifest.entries[name]];
  }
  manifest.entries[name] = entry;

  await writeManifest(manifest);

  if (!noGit) {
    try {
      sh('git', ['add', 'cdn/manifest.latest.json']);
      sh('git', ['commit', '-m', `cdn: publish ${name}@${version} (sha256:${sha.slice(0, 12)})`]);
      try { sh('git', ['push']); console.log('[publish] pushed'); }
      catch { console.warn('[publish] push failed — push manually'); }
    } catch (e) {
      console.warn('[publish] git commit skipped: ' + (e?.message ?? e));
    }
  }

  console.log(`[publish] done: ${name}@${version}`);
  console.log(JSON.stringify(entry, null, 2));
}

async function cmdList() {
  const m = await readManifest();
  const rows = Object.values(m.entries).map((e) => ({
    name: e.name,
    version: e.version,
    size: e.size,
    sha256: e.sha256.slice(0, 16) + '…',
    uploaded: e.uploadedAt,
    restricted: e.restricted ? 'yes' : '',
  }));
  if (!rows.length) { console.log('(manifest is empty)'); return; }
  console.table(rows);
  const histCount = Object.values(m.history ?? {}).reduce((n, arr) => n + arr.length, 0);
  console.log(`history entries: ${histCount}`);
}

async function cmdRollback(args) {
  const name = args.name;
  const to = args.to;
  if (!name || !to) throw new Error('rollback needs --name and --to');

  const m = await readManifest();
  const cur = m.entries[name];
  if (!cur) throw new Error(`no current entry for ${name}`);
  const hist = m.history?.[name] ?? [];
  const target = hist.find((e) => e.version === to);
  if (!target) throw new Error(`no history entry ${name}@${to}`);

  m.history[name] = hist.filter((e) => e.version !== to).concat(cur);
  m.entries[name] = target;

  await writeManifest(m);

  try {
    sh('git', ['add', 'cdn/manifest.latest.json']);
    sh('git', ['commit', '-m', `cdn: rollback ${name} -> ${to}`]);
    try { sh('git', ['push']); console.log('[rollback] pushed'); }
    catch { console.warn('[rollback] push failed — push manually'); }
  } catch (e) {
    console.warn('[rollback] git commit skipped: ' + (e?.message ?? e));
  }

  console.log(`[rollback] ${name} now at ${to}`);
}

const parsed = parseArgs(process.argv.slice(2));
const sub = parsed._[0];

try {
  if (sub === 'publish') await cmdPublish(parsed);
  else if (sub === 'list') await cmdList();
  else if (sub === 'rollback') await cmdRollback(parsed);
  else {
    console.error('Usage:');
    console.error('  cdn-publish publish  --name <name> --file <path> --version <x.y.z> [--restricted] [--no-git]');
    console.error('  cdn-publish list');
    console.error('  cdn-publish rollback --name <name> --to <x.y.z>');
    process.exit(2);
  }
} catch (e) {
  console.error(String(e?.message ?? e));
  process.exit(1);
}
