// Builds the shippable Byte MCP: dist/mcp/byte-mcp.exe (Node single
// executable) + node_modules/koffi (native addon, can't live inside the exe).
// Drop the whole dist/mcp folder next to Byte.exe as "mcp".
//   node scripts/pack.mjs
import { build } from "esbuild";
import { execFileSync } from "node:child_process";
import { copyFileSync, cpSync, mkdirSync, rmSync, writeFileSync, statSync } from "node:fs";
import { join, dirname } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const dist = join(root, "dist");
const out = join(dist, "mcp");
rmSync(dist, { recursive: true, force: true });
mkdirSync(out, { recursive: true });

const bundle = join(dist, "byte-mcp.cjs");
await build({
  entryPoints: [join(root, "src", "index.ts")],
  bundle: true,
  platform: "node",
  target: "node24",
  format: "cjs",
  outfile: bundle,
  external: ["koffi"],
  logLevel: "warning",
  logOverride: { "empty-import-meta": "silent" },
});

const blob = join(dist, "sea-prep.blob");
const seaConfig = join(dist, "sea-config.json");
writeFileSync(seaConfig, JSON.stringify({ main: bundle, output: blob, disableExperimentalSEAWarning: true }));
execFileSync(process.execPath, ["--experimental-sea-config", seaConfig], { stdio: "inherit" });

const exe = join(out, "byte-mcp.exe");
copyFileSync(process.execPath, exe);
execFileSync(
  process.execPath,
  [
    join(root, "node_modules", "postject", "dist", "cli.js"),
    exe,
    "NODE_SEA_BLOB",
    blob,
    "--sentinel-fuse",
    "NODE_SEA_FUSE_fce680ab2cc467b6e072b8b5df1996b2",
  ],
  { stdio: "inherit" }
);

const koffiSrc = join(root, "node_modules", "koffi");
const koffiDst = join(out, "node_modules", "koffi");
mkdirSync(join(koffiDst, "build", "koffi"), { recursive: true });
for (const f of ["package.json", "index.js", "indirect.js", "LICENSE.txt"]) copyFileSync(join(koffiSrc, f), join(koffiDst, f));
cpSync(join(koffiSrc, "build", "koffi", "win32_x64"), join(koffiDst, "build", "koffi", "win32_x64"), { recursive: true });

console.log(`packed ${exe} (${(statSync(exe).size / 1048576).toFixed(1)} MB)`);
