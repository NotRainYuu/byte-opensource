#!/usr/bin/env node
// Signs a Byte release for the /version manifest.
//
// Byte.exe installs an update (or repairs files, or installs Byte MCP) only if
// `artifacts_sig` verifies against the public key compiled into it
// (kReleasePubX/Y in ByteUI/ByteUIExtras.cpp). The private key never goes to
// a server: it stays in %USERPROFILE%\.byte-signing\update-signing-key.pem.
//
// Usage:
//   node tools/sign-release.mjs \
//     --executor 1.0.23 --ui 1.3.0 --mcp 2.0.0 --roblox version-5a21b87bbc2641cf \
//     --exe build/Byte.exe --module Module.dll --player RobloxPlayerBeta.dll \
//     --uizip ui.zip --injector Byte-Injector.exe --mcpzip byte-mcp.zip \
//     [--key path/to/update-signing-key.pem] [--out release-signature.json]
//
// Prints the `artifacts` object and `artifacts_sig` string to paste into the
// manifest (byte-api-update RELEASE, or the admin Releases panel). Every
// artifact is required: a release signs the complete set or nothing.
//
// The signed text must match release_sig::Message() in
// ByteUI/ReleaseSignature.hpp byte for byte.

import { createHash, createPrivateKey, sign } from "node:crypto";
import { readFileSync, writeFileSync, statSync } from "node:fs";
import { homedir } from "node:os";
import { join } from "node:path";

const ARTIFACTS = [
  ["Byte.exe", "exe"],
  ["Module.dll", "module"],
  ["RobloxPlayerBeta.dll", "player"],
  ["ui.zip", "uizip"],
  ["Byte-Injector.exe", "injector"],
  ["byte-mcp.zip", "mcpzip"],
];

function args() {
  const a = {};
  const v = process.argv.slice(2);
  for (let i = 0; i < v.length; i++) {
    if (!v[i].startsWith("--")) throw new Error(`unexpected argument ${v[i]}`);
    a[v[i].slice(2)] = v[++i];
  }
  return a;
}

function fail(msg) {
  console.error(`sign-release: ${msg}`);
  process.exit(1);
}

const opt = args();
for (const k of ["executor", "ui", "mcp", "roblox"]) if (!opt[k]) fail(`--${k} <version> is required`);

const artifacts = {};
for (const [name, flag] of ARTIFACTS) {
  const file = opt[flag];
  if (!file) fail(`--${flag} <path to ${name}> is required`);
  let bytes;
  try { bytes = readFileSync(file); } catch (e) { fail(`cannot read ${file}: ${e.message}`); }
  artifacts[name] = {
    size: statSync(file).size,
    sha256: createHash("sha256").update(bytes).digest("hex"),
  };
}

let message = "byte-release-v1\n";
message += `executor=${opt.executor}\n`;
message += `ui=${opt.ui}\n`;
message += `mcp=${opt.mcp}\n`;
message += `roblox=${opt.roblox}\n`;
for (const [name] of ARTIFACTS) message += `${name}|${artifacts[name].size}|${artifacts[name].sha256}\n`;

const keyPath = opt.key || join(homedir(), ".byte-signing", "update-signing-key.pem");
let key;
try { key = createPrivateKey(readFileSync(keyPath)); } catch (e) { fail(`cannot load signing key ${keyPath}: ${e.message}`); }
// ieee-p1363 = raw 64-byte r||s, the format BCryptVerifySignature expects.
const sig = sign("sha256", Buffer.from(message, "utf8"), { key, dsaEncoding: "ieee-p1363" }).toString("base64");

const result = {
  executor_version: opt.executor,
  ui_version: opt.ui,
  mcp_version: opt.mcp,
  roblox_version: opt.roblox,
  artifacts,
  artifacts_sig: sig,
};
const json = JSON.stringify(result, null, 2);
if (opt.out) writeFileSync(opt.out, json + "\n");
console.log(json);
console.error("\nSigned text:\n" + message);
