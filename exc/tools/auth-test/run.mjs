// Module license auth test runner. Serves the real byte-license worker
// (src/worker.js dispatch) on PGlite over plain HTTP, adds fault injection,
// and runs build/auth-test.exe (Core/auth.cpp with BYTE_AUTH_TEST) per
// scenario. Nothing touches Roblox, the live worker, or the real DB.
//
//   tools\auth-test\build.cmd
//   node tools/auth-test/run.mjs
//
// BYTE_LICENSE_DIR overrides the worker checkout (default ~/byte-license).

import http from 'node:http';
import { spawn } from 'node:child_process';
import { mkdtempSync, mkdirSync, existsSync, writeFileSync, rmSync, readFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { tmpdir, homedir } from 'node:os';
import { join, dirname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import assert from 'node:assert/strict';

const HERE = dirname(fileURLToPath(import.meta.url));
const EXE = process.env.BYTE_AUTH_TEST_EXE || join(HERE, 'build', 'auth-test.exe');
const LICENSE_DIR = process.env.BYTE_LICENSE_DIR || join(homedir(), 'byte-license');

if (!existsSync(EXE)) throw new Error(`missing ${EXE}, run build.cmd first`);

const require = createRequire(join(LICENSE_DIR, 'package.json'));
const { PGlite } = await import(pathToFileURL(require.resolve('@electric-sql/pglite')).href);
const { dispatch, splitMount } = await import(pathToFileURL(join(LICENSE_DIR, 'src', 'worker.js')).href);

const db = new PGlite();
await db.exec(readFileSync(join(LICENSE_DIR, 'schema.sql'), 'utf8'));
const sql = async (strings, ...values) => {
    let text = strings[0];
    values.forEach((_, i) => { text += `$${i + 1}${strings[i + 1]}`; });
    return (await db.query(text, values)).rows;
};

// fault.mode: 'none' | 'down' (reset every connection) | 'http500'
// fault.dropHeartbeats: run the next N heartbeats on the backend, then reset
// the socket instead of answering (token rotated, client never sees it).
const fault = { mode: 'none', dropHeartbeats: 0 };
const counts = { start: 0, heartbeat: 0 };

const server = http.createServer(async (req, res) => {
    if (fault.mode === 'down') { req.socket.destroy(); return; }

    const chunks = [];
    for await (const c of req) chunks.push(c);
    const body = Buffer.concat(chunks);
    const url = new URL(req.url, 'https://byte-license.test');

    if (url.pathname === '/v1/start_session') counts.start++;
    if (url.pathname === '/v1/heartbeat') counts.heartbeat++;

    if (fault.mode === 'http500') { res.writeHead(500).end('{}'); return; }

    const request = new Request(url, {
        method: req.method,
        headers: { ...req.headers, 'cf-connecting-ip': '127.0.0.1' },
        body: ['GET', 'HEAD'].includes(req.method) ? undefined : body,
    });
    const response = await dispatch(sql, request, {}, splitMount(url.pathname));
    const text = await response.text();

    if (url.pathname === '/v1/heartbeat' && fault.dropHeartbeats > 0) {
        fault.dropHeartbeats--;
        req.socket.destroy();
        return;
    }

    res.writeHead(response.status, { 'content-type': 'application/json' }).end(text);
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const PORT = server.address().port;

let n = 0;
async function addKey(fields = {}) {
    const key = `BYTE-TEST-${String(++n).padStart(4, '0')}`;
    await sql`INSERT INTO licenses (license_key, tier, hwid_hash, disabled, expires_at)
              VALUES (${key}, 'test', ${fields.hwid ?? null}, ${fields.disabled ?? false}, ${fields.expires_at ?? null})`;
    return key;
}

// Runs the test exe with an isolated LOCALAPPDATA. onInit fires once the
// module reports "init ok", for mid-session server-side changes.
const tempDirs = [];
function runModule({ key, holdMs = 0, onInit, appdata }) {
    if (!appdata) tempDirs.push(appdata = mkdtempSync(join(tmpdir(), 'byte-auth-')));
    const dir = join(appdata, 'ByteInternal');
    if (key) {
        mkdirSync(dir, { recursive: true });
        writeFileSync(join(dir, 'launcher-key.txt'), `${key}\ntest`);
    }
    return new Promise((resolve) => {
        const child = spawn(EXE, [String(holdMs)], {
            env: { ...process.env, LOCALAPPDATA: appdata, BYTE_AUTH_TEST_PORT: String(PORT) },
        });
        let out = '';
        let fired = false;
        child.stdout.on('data', async (d) => {
            out += d;
            if (!fired && out.includes('init ok') && onInit) { fired = true; await onInit(); }
        });
        child.on('exit', (code) => resolve({ code, out: out.trim(), appdata }));
    });
}

const sessionsFor = (key) => sql`SELECT token, revoked FROM sessions WHERE license_key = ${key}`;
const auditFor = (key) => sql`SELECT event FROM audit_log WHERE license_key = ${key} ORDER BY id`;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

const results = [];
async function scenario(name, fn) {
    Object.assign(fault, { mode: 'none', dropHeartbeats: 0 });
    try {
        await fn();
        results.push([name, 'PASS']);
    } catch (e) {
        results.push([name, `FAIL ${e.message.split('\n')[0]}`]);
    }
}

await scenario('valid key: init ok, heartbeats rotate one session, no hb audit rows', async () => {
    const key = await addKey();
    const before = counts.heartbeat;
    const r = await runModule({ key, holdMs: 3000 });
    assert.equal(r.code, 0, r.out);
    assert.match(r.out, /init ok[\s\S]*live 1/);
    assert.ok(counts.heartbeat - before >= 8, `heartbeats=${counts.heartbeat - before}`);
    assert.equal((await sessionsFor(key)).length, 1);
    const events = (await auditFor(key)).map((e) => e.event);
    assert.deepEqual(events, ['start_bound_hwid', 'start_ok']);
    assert.ok(existsSync(join(r.appdata, 'ByteInternal', 'auth.txt')), 'auth.txt saved');
    assert.ok(existsSync(join(r.appdata, 'ByteInternal', 'launcher-key.txt')), 'launcher-key.txt kept');
});

await scenario('saved auth.txt reused when launcher-key.txt is gone', async () => {
    const key = await addKey();
    const first = await runModule({ key });
    assert.equal(first.code, 0, first.out);
    rmSync(join(first.appdata, 'ByteInternal', 'launcher-key.txt'));
    const second = await runModule({ appdata: first.appdata, holdMs: 600 });
    assert.equal(second.code, 0, second.out);
    assert.match(second.out, /live 1/);
});

await scenario('launcher key wins over a different, still valid saved key', async () => {
    const oldKey = await addKey();
    const first = await runModule({ key: oldKey });
    assert.equal(first.code, 0, first.out);
    const newKey = await addKey();
    const before = (await sessionsFor(oldKey)).length;
    const second = await runModule({ key: newKey, appdata: first.appdata });
    assert.equal(second.code, 0, second.out);
    assert.equal((await sessionsFor(newKey)).length, 1);
    assert.equal((await sessionsFor(oldKey)).length, before);
});

await scenario('no key anywhere: missing_key', async () => {
    const r = await runModule({});
    assert.equal(r.code, 1);
    assert.equal(r.out, 'init missing_key');
});

await scenario('invalid key: invalid_key, nothing saved', async () => {
    const r = await runModule({ key: 'BYTE-NOPE-NOPE-NOPE' });
    assert.equal(r.out, 'init invalid_key');
    assert.ok(!existsSync(join(r.appdata, 'ByteInternal', 'auth.txt')));
});

await scenario('expired license: expired', async () => {
    const key = await addKey({ expires_at: new Date(Date.now() - 60_000) });
    assert.equal((await runModule({ key })).out, 'init expired');
});

await scenario('disabled license: disabled', async () => {
    const key = await addKey({ disabled: true });
    assert.equal((await runModule({ key })).out, 'init disabled');
});

await scenario('HWID mismatch: wrong_hwid', async () => {
    const key = await addKey({ hwid: 'ab'.repeat(32) });
    assert.equal((await runModule({ key })).out, 'init wrong_hwid');
});

await scenario('server unreachable at init: network_error', async () => {
    const key = await addKey();
    fault.mode = 'down';
    assert.equal((await runModule({ key })).out, 'init network_error');
});

await scenario('server 500 at init: server_error', async () => {
    const key = await addKey();
    fault.mode = 'http500';
    assert.equal((await runModule({ key })).out, 'init server_error');
});

await scenario('session revoked mid-run: fail_closed', async () => {
    const key = await addKey();
    const r = await runModule({ key, holdMs: 4000,
        onInit: () => sql`UPDATE sessions SET revoked = true WHERE license_key = ${key}` });
    assert.equal(r.code, 2, r.out);
    assert.match(r.out, /fail_closed/);
});

await scenario('license disabled mid-run: fail_closed', async () => {
    const key = await addKey();
    const r = await runModule({ key, holdMs: 4000,
        onInit: () => sql`UPDATE licenses SET disabled = true WHERE license_key = ${key}` });
    assert.equal(r.code, 2, r.out);
});

await scenario('license expires mid-run: re-auth refused, fail_closed', async () => {
    const key = await addKey();
    const r = await runModule({ key, holdMs: 4000,
        onInit: () => sql`UPDATE licenses SET expires_at = now() - interval '1 second' WHERE license_key = ${key}` });
    assert.equal(r.code, 2, r.out);
});

await scenario('lost heartbeat response after token rotation: re-auth, stays live', async () => {
    const key = await addKey();
    // hb_no_session rows carry no license_key (the token is unknown).
    const lost = async () => (await sql`SELECT count(*)::int AS n FROM audit_log WHERE event = 'hb_no_session'`)[0].n;
    const lostBefore = await lost();
    const r = await runModule({ key, holdMs: 3000, onInit: () => { fault.dropHeartbeats = 1; } });
    assert.equal(r.code, 0, r.out);
    assert.match(r.out, /live 1/);
    assert.equal(await lost() - lostBefore, 1);
    assert.equal((await auditFor(key)).filter((e) => e.event === 'start_ok').length, 2);
});

await scenario('server-side session lapse (sleep/resume): re-auth, stays live', async () => {
    const key = await addKey();
    const r = await runModule({ key, holdMs: 3000,
        onInit: () => sql`UPDATE sessions SET expires_at = now() - interval '1 second' WHERE license_key = ${key}` });
    assert.equal(r.code, 0, r.out);
    assert.match(r.out, /live 1/);
});

await scenario('short outage under session lifetime: survives', async () => {
    const key = await addKey();
    const r = await runModule({ key, holdMs: 3000,
        onInit: async () => { fault.mode = 'down'; await sleep(700); fault.mode = 'none'; } });
    assert.equal(r.code, 0, r.out);
    assert.match(r.out, /live 1/);
});

await scenario('outage past session lifetime: fail_closed', async () => {
    const key = await addKey();
    const r = await runModule({ key, holdMs: 6000, onInit: () => { fault.mode = 'down'; } });
    assert.equal(r.code, 2, r.out);
});

server.close();
for (const d of tempDirs) rmSync(d, { recursive: true, force: true });
for (const [name, verdict] of results) console.log(`${verdict.startsWith('PASS') ? 'PASS' : 'FAIL'}  ${name}${verdict === 'PASS' ? '' : `\n      ${verdict.slice(5)}`}`);
const failed = results.filter(([, v]) => v !== 'PASS').length;
console.log(`\n${results.length - failed}/${results.length} passed`);
process.exit(failed ? 1 : 0);
