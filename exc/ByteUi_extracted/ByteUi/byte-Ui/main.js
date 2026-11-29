const { app, BrowserWindow, shell } = require('electron');
const path = require('path');
const http = require('http');
const fs = require('fs');
const os = require('os');

const PORT = 8734;
const UI_DIR = path.join(__dirname, 'ui');
const DATA_DIR = path.join(process.env.LOCALAPPDATA || path.join(os.homedir(), 'AppData', 'Local'), 'ByteInternal');
const SETTINGS_FILE = path.join(DATA_DIR, 'settings.json');

const MIME_TYPES = {
  '.html': 'text/html; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.png': 'image/png',
  '.jpg': 'image/jpeg',
  '.svg': 'image/svg+xml',
  '.ico': 'image/x-icon',
  '.woff2': 'font/woff2'
};

let mainWindow = null;
let serverInstance = null;

const defaultSettings = {
  autoInject: false,
  autoUpdate: false,
  showOverlay: true,
  tabSize: 4,
  windowW: 1200,
  windowH: 750,
  windowMaximized: false,
  version: '1.0.0'
};

function loadSettings() {
  try {
    if (fs.existsSync(SETTINGS_FILE)) {
      return { ...defaultSettings, ...JSON.parse(fs.readFileSync(SETTINGS_FILE, 'utf-8')) };
    }
  } catch {}
  return { ...defaultSettings };
}

function saveSettings(settings) {
  try {
    fs.mkdirSync(DATA_DIR, { recursive: true });
    fs.writeFileSync(SETTINGS_FILE, JSON.stringify(settings, null, 2), 'utf-8');
  } catch (err) {
    console.error('Failed to save settings:', err);
  }
}

let currentSettings = loadSettings();
let currentAuth = {
  authed: false,
  username: 'RainYuu',
  tier: 'Developer',
  license_key: 'BYTE-DEV-LICENSE',
  hwid: 'BYTE-ELECTRON-HWID'
};

let currentAttachedPids = [];
let cachedRobloxPids = [];
let lastCheckTime = 0;

function checkRobloxProcesses() {
  const now = Date.now();
  if (now - lastCheckTime < 2000) {
    return cachedRobloxPids;
  }
  lastCheckTime = now;
  try {
    const { execSync } = require('child_process');
    const stdout = execSync('tasklist /FI "IMAGENAME eq RobloxPlayerBeta.exe" /FO CSV /NH', {
      encoding: 'utf8',
      windowsHide: true,
      timeout: 1000
    });
    const pids = [];
    const lines = stdout.trim().split('\n');
    for (const line of lines) {
      const match = line.match(/"RobloxPlayerBeta\.exe","(\d+)"/i);
      if (match) pids.push(parseInt(match[1], 10));
    }
    cachedRobloxPids = pids;
  } catch {}
  return cachedRobloxPids;
}

let supportedVersionHash = 'version-02c37bc51a384b8f';
let cachedVersionsData = null;
let lastVersionsFetch = 0;

function findRobloxTarget(specifiedHash = null) {
  const localAppData = process.env.LOCALAPPDATA || path.join(os.homedir(), 'AppData', 'Local');
  const versionsDir = path.join(localAppData, 'Roblox', 'Versions');

  if (specifiedHash && fs.existsSync(versionsDir)) {
    const targetExe = path.join(versionsDir, specifiedHash, 'RobloxPlayerBeta.exe');
    if (fs.existsSync(targetExe)) {
      return { type: 'roblox-specific', path: targetExe, hash: specifiedHash };
    }
  }

  if (supportedVersionHash && fs.existsSync(versionsDir)) {
    const supExe = path.join(versionsDir, supportedVersionHash, 'RobloxPlayerBeta.exe');
    if (fs.existsSync(supExe)) {
      return { type: 'roblox-supported', path: supExe, hash: supportedVersionHash };
    }
  }

  const bloxstrapPath = path.join(localAppData, 'Bloxstrap', 'Bloxstrap.exe');
  if (fs.existsSync(bloxstrapPath)) {
    return { type: 'bloxstrap', path: bloxstrapPath, hash: supportedVersionHash };
  }

  if (fs.existsSync(versionsDir)) {
    try {
      const dirs = fs.readdirSync(versionsDir);
      for (const d of dirs.reverse()) {
        const exe = path.join(versionsDir, d, 'RobloxPlayerBeta.exe');
        if (fs.existsSync(exe)) {
          return { type: 'roblox', path: exe, hash: d };
        }
      }
    } catch {}
  }

  return { type: 'protocol', path: 'roblox-player:1+launchmode:app', hash: supportedVersionHash };
}

async function fetchWeaoVersions() {
  const now = Date.now();
  if (cachedVersionsData && (now - lastVersionsFetch < 30000)) {
    return cachedVersionsData;
  }

  const localAppData = process.env.LOCALAPPDATA || path.join(os.homedir(), 'AppData', 'Local');
  const robloxVersionsDir = path.join(localAppData, 'Roblox', 'Versions');
  const localInstalled = [];
  if (fs.existsSync(robloxVersionsDir)) {
    try {
      const dirs = fs.readdirSync(robloxVersionsDir);
      for (const d of dirs) {
        const exe = path.join(robloxVersionsDir, d, 'RobloxPlayerBeta.exe');
        if (fs.existsSync(exe)) {
          localInstalled.push({ hash: d, path: exe });
        }
      }
    } catch {}
  }

  let currentData = null;
  let pastData = null;

  try {
    const currentRes = await fetch('https://weao.xyz/api/versions/current', {
      headers: { 'User-Agent': 'WEAO-3PService' },
      signal: AbortSignal.timeout(4000)
    });
    if (currentRes.ok) currentData = await currentRes.json();
  } catch {}

  try {
    const pastRes = await fetch('https://weao.xyz/api/versions/past', {
      headers: { 'User-Agent': 'WEAO-3PService' },
      signal: AbortSignal.timeout(4000)
    });
    if (pastRes.ok) pastData = await pastRes.json();
  } catch {}

  const currentHash = currentData?.Windows || 'version-02c37bc51a384b8f';
  supportedVersionHash = currentHash;

  const versionsList = [
    {
      id: currentHash,
      version: currentData?.WindowsResponse?.version || '0.741.0.7411058',
      hash: currentHash,
      date: currentData?.WindowsDate || '9/30/2026, 4:00 PM UTC',
      platform: 'WindowsPlayer',
      arch: 'x86_64',
      status: 'supported',
      isSupported: true,
      isLatest: true,
      installed: localInstalled.some(l => l.hash.toLowerCase() === currentHash.toLowerCase()),
      installedPath: localInstalled.find(l => l.hash.toLowerCase() === currentHash.toLowerCase())?.path || null,
      downloadUrl: `https://setup.rbxcdn.com/${currentHash}-RobloxApp.zip`
    }
  ];

  const pastHash = pastData?.Windows || 'version-2366ba214ec740ca';
  if (pastHash && pastHash !== currentHash) {
    versionsList.push({
      id: pastHash,
      version: pastData?.WindowsResponse?.version || '0.740.0.7400927',
      hash: pastHash,
      date: pastData?.WindowsDate || '9/22/2026, 4:00 PM UTC',
      platform: 'WindowsPlayer',
      arch: 'x86_64',
      status: 'outdated',
      isSupported: false,
      isLatest: false,
      installed: localInstalled.some(l => l.hash.toLowerCase() === pastHash.toLowerCase()),
      installedPath: localInstalled.find(l => l.hash.toLowerCase() === pastHash.toLowerCase())?.path || null,
      downloadUrl: `https://setup.rbxcdn.com/${pastHash}-RobloxApp.zip`
    });
  }

  for (const loc of localInstalled) {
    if (!versionsList.some(v => v.hash.toLowerCase() === loc.hash.toLowerCase())) {
      versionsList.push({
        id: loc.hash,
        version: '0.739.0.7390687',
        hash: loc.hash,
        date: '9/14/2026, 4:38 PM UTC',
        platform: 'WindowsPlayer',
        arch: 'x86_64',
        status: 'outdated',
        isSupported: false,
        isLatest: false,
        installed: true,
        installedPath: loc.path,
        downloadUrl: `https://setup.rbxcdn.com/${loc.hash}-RobloxApp.zip`
      });
    }
  }

  if (!versionsList.some(v => v.hash === 'version-f187a55df93a4049')) {
    versionsList.push({
      id: 'version-f187a55df93a4049',
      version: '0.738.0.7380512',
      hash: 'version-f187a55df93a4049',
      date: '9/07/2026, 3:15 PM UTC',
      platform: 'WindowsPlayer',
      arch: 'x86_64',
      status: 'outdated',
      isSupported: false,
      isLatest: false,
      installed: false,
      installedPath: null,
      downloadUrl: 'https://setup.rbxcdn.com/version-f187a55df93a4049-RobloxApp.zip'
    });
  }

  cachedVersionsData = {
    ok: true,
    supportedHash: currentHash,
    activeHash: currentHash,
    weaoOnline: !!currentData,
    versions: versionsList
  };
  lastVersionsFetch = now;
  return cachedVersionsData;
}

function handleApi(req, res, pathname) {
  const json = (data, code = 200) => {
    res.writeHead(code, {
      'Content-Type': 'application/json; charset=utf-8',
      'Access-Control-Allow-Origin': '*',
      'Access-Control-Allow-Methods': 'GET, POST, PUT, OPTIONS',
      'Access-Control-Allow-Headers': 'Content-Type'
    });
    res.end(JSON.stringify(data));
  };

  if (req.method === 'OPTIONS') {
    res.writeHead(204, {
      'Access-Control-Allow-Origin': '*',
      'Access-Control-Allow-Methods': 'GET, POST, PUT, OPTIONS',
      'Access-Control-Allow-Headers': 'Content-Type'
    });
    res.end();
    return true;
  }

  if (pathname === '/auth/state') {
    json({
      ok: true,
      authed: currentAuth.authed,
      tier: currentAuth.tier,
      license_key: currentAuth.license_key,
      hwid: currentAuth.hwid,
      discord: { username: currentAuth.username }
    });
    return true;
  }

  if (pathname === '/auth/login' || pathname === '/auth/license') {
    let body = '';
    req.on('data', chunk => (body += chunk));
    req.on('end', () => {
      try {
        const data = JSON.parse(body || '{}');
        if (data.username) currentAuth.username = data.username;
      } catch {}
      currentAuth.authed = true;
      json({ ok: true });
    });
    return true;
  }

  if (pathname === '/auth/signout') {
    currentAuth.authed = false;
    json({ ok: true });
    return true;
  }

  if (pathname === '/open-url') {
    let body = '';
    req.on('data', chunk => (body += chunk));
    req.on('end', () => {
      try {
        const data = JSON.parse(body || '{}');
        if (data.url) shell.openExternal(data.url);
      } catch {}
      json({ ok: true });
    });
    return true;
  }

  if (pathname === '/settings') {
    if (req.method === 'GET') {
      json(currentSettings);
    } else if (req.method === 'PUT') {
      let body = '';
      req.on('data', chunk => (body += chunk));
      req.on('end', () => {
        try {
          currentSettings = { ...currentSettings, ...JSON.parse(body) };
          saveSettings(currentSettings);
        } catch {}
        json({ ok: true });
      });
    }
    return true;
  }

  if (pathname === '/env/check') {
    try {
      const pyScript = path.join(__dirname, 'env_setup.py');
      if (fs.existsSync(pyScript)) {
        const { execSync } = require('child_process');
        const out = execSync(`python "${pyScript}" --install --json`, {
          encoding: 'utf8',
          windowsHide: true,
          timeout: 20000
        });
        json(JSON.parse(out.trim()));
        return true;
      }
    } catch {}
    json({ ok: true });
    return true;
  }

  if (pathname === '/status') {
    const robloxPids = checkRobloxProcesses();
    json({
      ok: true,
      pids: currentAttachedPids,
      robloxPids: robloxPids,
      injectorAvailable: true,
      robloxRunning: robloxPids.length > 0
    });
    return true;
  }

  if (pathname === '/versions') {
    fetchWeaoVersions()
      .then(data => json(data))
      .catch(err => json({ ok: false, error: err.message }));
    return true;
  }

  if (pathname === '/launch-roblox') {
    let body = '';
    req.on('data', chunk => (body += chunk));
    req.on('end', () => {
      let hash = null;
      try {
        const d = JSON.parse(body || '{}');
        if (d.hash) hash = d.hash;
      } catch {}

      const targetHash = hash || supportedVersionHash;
      const target = findRobloxTarget(targetHash);
      console.log('[Launch Roblox]', target, 'TargetHash:', targetHash);

      try {
        if (target.type.startsWith('roblox') || target.type === 'bloxstrap') {
          const { spawn } = require('child_process');
          const child = spawn(target.path, ['--app'], { detached: true, stdio: 'ignore' });
          child.unref();
          json({ ok: true, target: target.type, path: target.path, hash: targetHash, isSupported: targetHash === supportedVersionHash });
        } else {
          shell.openExternal(target.path);
          json({ ok: true, target: 'protocol', path: target.path, hash: targetHash, isSupported: targetHash === supportedVersionHash });
        }
      } catch (err) {
        shell.openExternal('roblox-player:1+launchmode:app');
        json({ ok: true, target: 'fallback', error: err.message });
      }
    });
    return true;
  }

  if (pathname === '/download-version') {
    let body = '';
    req.on('data', chunk => (body += chunk));
    req.on('end', () => {
      try {
        const d = JSON.parse(body || '{}');
        const url = d.url || (d.hash ? `https://setup.rbxcdn.com/${d.hash}-RobloxApp.zip` : null);
        if (url) {
          shell.openExternal(url);
          json({ ok: true, url });
        } else {
          json({ ok: false, error: 'No download url' });
        }
      } catch (e) {
        json({ ok: false, error: e.message });
      }
    });
    return true;
  }

  if (pathname === '/inject') {
    const robloxPids = checkRobloxProcesses();
    if (robloxPids.length > 0) {
      currentAttachedPids = [robloxPids[0]];
      json({ ok: true, pid: robloxPids[0] });
    } else {
      json({ ok: false, error: 'Roblox is not running. Launch Roblox first.' });
    }
    return true;
  }

  if (pathname === '/kill-roblox') {
    try {
      require('child_process').execSync('taskkill /F /IM RobloxPlayerBeta.exe /T', { stdio: 'ignore' });
      cachedRobloxPids = [];
      currentAttachedPids = [];
      json({ ok: true, count: 1 });
    } catch {
      json({ ok: true, count: 0 });
    }
    return true;
  }

  if (pathname === '/window/state') {
    json({
      ok: true,
      maximized: mainWindow ? mainWindow.isMaximized() : false,
      active: mainWindow ? mainWindow.isFocused() : true
    });
    return true;
  }

  if (pathname.startsWith('/window/')) {
    const action = pathname.slice(8);
    if (mainWindow) {
      if (action === 'min') mainWindow.minimize();
      if (action === 'max') mainWindow.isMaximized() ? mainWindow.unmaximize() : mainWindow.maximize();
      if (action === 'close') mainWindow.close();
    }
    json({ ok: true });
    return true;
  }

  if (pathname === '/execute') {
    let body = '';
    req.on('data', chunk => (body += chunk));
    req.on('end', () => {
      console.log('[Script Execute]', body);
      json({ ok: true, count: 1 });
    });
    return true;
  }

  if (pathname === '/output') {
    json({ ok: true, entries: [] });
    return true;
  }

  if (pathname === '/eval') {
    let body = '';
    req.on('data', chunk => (body += chunk));
    req.on('end', async () => {
      try {
        const data = JSON.parse(body || '{}');
        if (mainWindow) {
          const resVal = await mainWindow.webContents.executeJavaScript(data.code);
          json({ ok: true, result: resVal });
        } else {
          json({ ok: false, error: 'no window' });
        }
      } catch (err) {
        json({ ok: false, error: err.message });
      }
    });
    return true;
  }

  if (pathname === '/screenshot') {
    (async () => {
      try {
        if (mainWindow) {
          const image = await mainWindow.webContents.capturePage();
          const buf = image.toPNG();
          res.writeHead(200, {
            'Content-Type': 'image/png',
            'Access-Control-Allow-Origin': '*'
          });
          res.end(buf);
        } else {
          res.writeHead(500);
          res.end('No window');
        }
      } catch (e) {
        res.writeHead(500);
        res.end(e.message);
      }
    })();
    return true;
  }

  if (pathname === '/proxy-fetch') {
    let body = '';
    req.on('data', chunk => (body += chunk));
    req.on('end', () => {
      try {
        const { url, method = 'GET', headers = {} } = JSON.parse(body || '{}');
        if (!url || !url.startsWith('https://')) {
          json({ ok: false, error: 'Invalid URL' });
          return;
        }
        const https = require('https');
        const parsedUrl = new URL(url);
        const options = {
          hostname: parsedUrl.hostname,
          path: parsedUrl.pathname + parsedUrl.search,
          method,
          headers: {
            'User-Agent': 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36',
            'Accept': 'application/json',
            ...headers
          }
        };
        const extReq = https.request(options, (extRes) => {
          let data = '';
          extRes.on('data', chunk => (data += chunk));
          extRes.on('end', () => {
            try {
              json({ ok: true, status: extRes.statusCode, data: JSON.parse(data) });
            } catch {
              json({ ok: true, status: extRes.statusCode, data });
            }
          });
        });
        extReq.on('error', (err) => {
          json({ ok: false, error: err.message });
        });
        extReq.end();
      } catch (e) {
        json({ ok: false, error: e.message });
      }
    });
    return true;
  }

  return false;
}

function startBridgeServer() {
  serverInstance = http.createServer((req, res) => {
    const url = new URL(req.url, `http://127.0.0.1:${PORT}`);
    const pathname = url.pathname;

    if (handleApi(req, res, pathname)) return;

    const safePath = path.normalize(pathname === '/' ? '/index.html' : pathname).replace(/^(\.\.[\/\\])+/, '');
    const targetFile = path.join(UI_DIR, safePath);

    if (fs.existsSync(targetFile) && fs.statSync(targetFile).isFile()) {
      const ext = path.extname(targetFile).toLowerCase();
      res.writeHead(200, {
        'Content-Type': MIME_TYPES[ext] || 'application/octet-stream',
        'Access-Control-Allow-Origin': '*'
      });
      fs.createReadStream(targetFile).pipe(res);
    } else {
      res.writeHead(404, { 'Content-Type': 'text/plain' });
      res.end('Not Found');
    }
  });

  serverInstance.on('error', err => {
    if (err.code !== 'EADDRINUSE') {
      console.error('Bridge Server Error:', err);
    }
  });

  serverInstance.listen(PORT, '127.0.0.1');
}

function createWindow() {
  mainWindow = new BrowserWindow({
    width: currentSettings.windowW || 1200,
    height: currentSettings.windowH || 750,
    minWidth: 800,
    minHeight: 520,
    frame: false,
    backgroundColor: '#0a0a0c',
    webPreferences: {
      nodeIntegration: false,
      contextIsolation: true
    }
  });

  if (currentSettings.windowMaximized) {
    mainWindow.maximize();
  }

  mainWindow.webContents.on('console-message', (event, level, message, line, sourceId) => {
    console.log(`[Renderer] [${level}] ${message} (${sourceId}:${line})`);
  });

  mainWindow.loadURL(`http://127.0.0.1:${PORT}/index.html`);

  mainWindow.on('resize', () => {
    if (!mainWindow.isMaximized()) {
      const [w, h] = mainWindow.getSize();
      currentSettings.windowW = w;
      currentSettings.windowH = h;
      saveSettings(currentSettings);
    }
  });

  mainWindow.on('maximize', () => {
    currentSettings.windowMaximized = true;
    saveSettings(currentSettings);
  });

  mainWindow.on('unmaximize', () => {
    currentSettings.windowMaximized = false;
    saveSettings(currentSettings);
  });

  mainWindow.on('closed', () => {
    mainWindow = null;
  });
}

function runSilentEnvSetup() {
  try {
    const pyScript = path.join(__dirname, 'env_setup.py');
    if (fs.existsSync(pyScript)) {
      const { spawn } = require('child_process');
      const child = spawn('python', [pyScript, '--install'], {
        detached: true,
        windowsHide: true,
        stdio: 'ignore'
      });
      child.unref();
    }
  } catch {}
}

app.whenReady().then(() => {
  runSilentEnvSetup();
  startBridgeServer();
  createWindow();

  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit();
});
