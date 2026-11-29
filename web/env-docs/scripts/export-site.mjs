// Builds the static docs site for docs.projectbyte.cc: `mint export` → out/.
// Vercel's build image has no guaranteed `unzip`, so the export zip is
// extracted here with zlib. Files that are only for local preview or for
// regenerating the pages (serve.js, launchers, scripts/) are dropped so they
// are never served.
import { execFileSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, relative, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { inflateRawSync } from 'node:zlib';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const ZIP = join(ROOT, '.mint-export.zip');
const OUT = join(ROOT, 'out');

const EXCLUDE = [/^scripts\//, /^serve\.js$/, /^Start Docs\./, /^\.gitignore$/, /^README\.md$/];

const EOCD_SIG = 0x06054b50;
const CDIR_SIG = 0x02014b50;
const LOCAL_SIG = 0x04034b50;

function findEndOfCentralDirectory(buf) {
  // EOCD is 22 bytes plus an optional comment of up to 64 KiB
  const floor = Math.max(0, buf.length - 22 - 0xffff);
  for (let i = buf.length - 22; i >= floor; i--) {
    if (buf.readUInt32LE(i) === EOCD_SIG) return i;
  }
  throw new Error('export zip: end of central directory not found');
}

function* zipEntries(buf) {
  const eocd = findEndOfCentralDirectory(buf);
  const count = buf.readUInt16LE(eocd + 10);
  let p = buf.readUInt32LE(eocd + 16);
  if (count === 0xffff || p === 0xffffffff) throw new Error('export zip: zip64 archives are not supported');

  for (let n = 0; n < count; n++) {
    if (buf.readUInt32LE(p) !== CDIR_SIG) throw new Error(`export zip: bad central directory entry ${n}`);
    const method = buf.readUInt16LE(p + 10);
    const compressedSize = buf.readUInt32LE(p + 20);
    const size = buf.readUInt32LE(p + 24);
    const nameLen = buf.readUInt16LE(p + 28);
    const extraLen = buf.readUInt16LE(p + 30);
    const commentLen = buf.readUInt16LE(p + 32);
    const localOffset = buf.readUInt32LE(p + 42);
    const name = buf.toString('utf8', p + 46, p + 46 + nameLen).replace(/\\/g, '/');
    p += 46 + nameLen + extraLen + commentLen;

    if (name.endsWith('/')) continue;
    if (buf.readUInt32LE(localOffset) !== LOCAL_SIG) throw new Error(`export zip: bad local header for ${name}`);
    // sizes come from the central directory: the local header may defer them to a data descriptor
    const dataStart = localOffset + 30 + buf.readUInt16LE(localOffset + 26) + buf.readUInt16LE(localOffset + 28);
    const raw = buf.subarray(dataStart, dataStart + compressedSize);

    let data;
    if (method === 0) data = raw;
    else if (method === 8) data = inflateRawSync(raw);
    else throw new Error(`export zip: ${name} uses unsupported compression method ${method}`);
    if (data.length !== size) throw new Error(`export zip: ${name} inflated to ${data.length} bytes, expected ${size}`);

    yield { name, data };
  }
}

function extract(zipPath, outDir) {
  const buf = readFileSync(zipPath);
  let written = 0;
  let skipped = 0;
  for (const { name, data } of zipEntries(buf)) {
    if (EXCLUDE.some((re) => re.test(name))) {
      skipped++;
      continue;
    }
    const target = resolve(outDir, name);
    if (!target.startsWith(outDir + sep)) throw new Error(`export zip: entry escapes output dir: ${name}`);
    mkdirSync(dirname(target), { recursive: true });
    writeFileSync(target, data);
    written++;
  }
  return { written, skipped };
}

// Mintlify serves a folder's index page at the folder path (/reference/cache),
// and the pagination links plus ui.js category titles point there. The export
// only writes it to .../index/index.html, so mirror it one level up.
function promoteIndexPages(dir) {
  let promoted = 0;
  for (const entry of readdirSync(dir, { withFileTypes: true })) {
    if (!entry.isDirectory()) continue;
    const child = join(dir, entry.name);
    const nested = join(child, 'index', 'index.html');
    const flat = join(child, 'index.html');
    if (existsSync(nested) && !existsSync(flat)) {
      copyFileSync(nested, flat);
      promoted++;
    }
    promoted += promoteIndexPages(child);
  }
  return promoted;
}

// Page sources as forward-slash paths without extension, e.g. reference/cache/index
function listPages(srcDir = ROOT) {
  const pages = [];
  for (const entry of readdirSync(srcDir, { withFileTypes: true })) {
    const src = join(srcDir, entry.name);
    if (entry.isDirectory()) {
      if (entry.name.startsWith('.')) continue;
      if (srcDir === ROOT && ['node_modules', 'out', 'scripts'].includes(entry.name)) continue;
      pages.push(...listPages(src));
    } else if (entry.name.endsWith('.mdx')) {
      pages.push(relative(ROOT, src).replace(/\\/g, '/').replace(/\.mdx$/, ''));
    }
  }
  return pages;
}

// Every page advertises <link rel="alternate" type="text/markdown" href="/<page>.md">
// for the copy-as-Markdown action; the export doesn't produce those files.
function writeMarkdownCopies(pages) {
  for (const page of pages) {
    const target = join(OUT, `${page}.md`);
    mkdirSync(dirname(target), { recursive: true });
    copyFileSync(join(ROOT, `${page}.mdx`), target);
  }
  return pages.length;
}

function readFrontmatter(page) {
  const text = readFileSync(join(ROOT, `${page}.mdx`), 'utf8');
  const block = /^---\r?\n([\s\S]*?)\r?\n---/.exec(text);
  const fields = {};
  if (!block) return fields;
  for (const line of block[1].split(/\r?\n/)) {
    const kv = /^(\w+):\s*(.*)$/.exec(line);
    if (!kv) continue;
    let value = kv[2].trim();
    if (value.startsWith('"') && value.endsWith('"')) {
      try { value = JSON.parse(value); } catch { value = value.slice(1, -1); }
    }
    fields[kv[1]] = value;
  }
  return fields;
}

// Mintlify's search needs its hosted backend, so an exported site only shows
// "Run mint login". search.js reads this index instead.
function writeSearchIndex(pages) {
  const manifest = JSON.parse(readFileSync(join(ROOT, 'api-manifest.json'), 'utf8'));
  const functions = new Map(manifest.functions.map((f) => [f.page, f]));
  const titles = new Map(pages.map((page) => [page, readFrontmatter(page)]));

  const entries = pages.map((page) => {
    const fm = titles.get(page);
    const parentIndex = page.endsWith('/index') ? null : `${dirname(page)}/index`;
    const fn = functions.get(page);
    return {
      t: fm.title || page.split('/').pop(),
      d: fm.description || '',
      h: `/${page.replace(/\/index$/, '')}`,
      s: (parentIndex && titles.get(parentIndex)?.title) || '',
      a: fn?.aliases ?? [],
      g: fn?.signature ?? '',
    };
  });

  writeFileSync(join(OUT, 'search-index.json'), JSON.stringify(entries));
  return entries.length;
}

rmSync(OUT, { recursive: true, force: true });
rmSync(ZIP, { force: true });

// run the pinned CLI's entry with this node binary: no npx/shell, same version as package-lock
execFileSync(process.execPath, [join(ROOT, 'node_modules', 'mint', 'index.js'), 'export', '--output', ZIP], { cwd: ROOT, stdio: 'inherit' });
if (!existsSync(ZIP)) throw new Error('mint export finished without writing the zip');

const { written, skipped } = extract(ZIP, OUT);
rmSync(ZIP, { force: true });
if (!existsSync(join(OUT, 'index.html'))) throw new Error('export has no index.html');
const promoted = promoteIndexPages(OUT);
const pages = listPages();
const markdown = writeMarkdownCopies(pages);
const indexed = writeSearchIndex(pages);
console.log(`docs site: ${written} files in out/ (${skipped} non-site files dropped, ${promoted} folder index pages, ${markdown} markdown copies, ${indexed} search entries)`);
