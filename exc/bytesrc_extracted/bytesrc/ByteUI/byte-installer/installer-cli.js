const fs = require('fs');
const path = require('path');
const os = require('os');
const { execSync, spawn } = require('child_process');

function getDefaultInstallDir() {
  const localAppData = process.env.LOCALAPPDATA || path.join(os.homedir(), 'AppData', 'Local');
  return path.join(localAppData, 'Byte');
}

function ensureDir(dir) {
  if (!fs.existsSync(dir)) {
    fs.mkdirSync(dir, { recursive: true });
  }
}

function copyRecursive(src, dest) {
  if (!fs.existsSync(src)) return;
  const stat = fs.statSync(src);
  if (stat.isDirectory()) {
    ensureDir(dest);
    for (const item of fs.readdirSync(src)) {
      copyRecursive(path.join(src, item), path.join(dest, item));
    }
  } else {
    ensureDir(path.dirname(dest));
    fs.copyFileSync(src, dest);
  }
}

function createShortcut(targetPath, shortcutPath, description, iconPath) {
  try {
    const vbs = `
Set oWS = WScript.CreateObject("WScript.Shell")
sLinkFile = "${shortcutPath.replace(/\\/g, '\\\\')}"
Set oLink = oWS.CreateShortcut(sLinkFile)
oLink.TargetPath = "${targetPath.replace(/\\/g, '\\\\')}"
oLink.WorkingDirectory = "${path.dirname(targetPath).replace(/\\/g, '\\\\')}"
oLink.Description = "${description}"
${iconPath && fs.existsSync(iconPath) ? `oLink.IconLocation = "${iconPath.replace(/\\/g, '\\\\')}"` : ''}
oLink.Save
`;
    const tempVbs = path.join(os.tmpdir(), `byte_shortcut_${Date.now()}.vbs`);
    fs.writeFileSync(tempVbs, vbs, 'utf8');
    execSync(`cscript //nologo "${tempVbs}"`, { stdio: 'ignore' });
    try { fs.unlinkSync(tempVbs); } catch {}
    return true;
  } catch (err) {
    console.warn('[Shortcut Warning]', err.message);
    return false;
  }
}

async function installByte(options = {}, onProgress = () => {}) {
  const targetDir = path.resolve(options.targetDir || getDefaultInstallDir());
  const projectRoot = path.resolve(__dirname, '..');
  const rootSrc = path.resolve(__dirname, '..', '..');
  const installerAssets = path.resolve(__dirname, 'assets');

  let byteExeSrc = path.join(installerAssets, 'Byte.exe');
  if (!fs.existsSync(byteExeSrc)) {
    byteExeSrc = path.join(rootSrc, 'Byte.exe');
  }
  if (!fs.existsSync(byteExeSrc)) {
    byteExeSrc = path.join(projectRoot, 'Byte.exe');
  }
  if (!fs.existsSync(byteExeSrc)) {
    byteExeSrc = path.join(os.homedir(), 'Downloads', 'Byte.exe');
  }

  let uiSrc = path.join(rootSrc, 'ui');
  if (!fs.existsSync(uiSrc)) {
    uiSrc = path.join(projectRoot, 'byte-Ui', 'ui');
  }
  if (!fs.existsSync(uiSrc)) {
    uiSrc = path.join(projectRoot, 'ByteUi', 'ui');
  }
  if (!fs.existsSync(uiSrc)) {
    uiSrc = path.join(projectRoot, 'ui');
  }

  onProgress(1, 6, 'Initializing installer environment...', 0.15);
  ensureDir(targetDir);

  const envPySrc = path.join(__dirname, 'env_setup.py');
  if (fs.existsSync(envPySrc)) {
    try {
      execSync(`python "${envPySrc}" --install --target "${targetDir}"`, {
        windowsHide: true,
        stdio: 'ignore'
      });
    } catch {}
    try {
      fs.copyFileSync(envPySrc, path.join(targetDir, 'env_setup.py'));
    } catch {}
  }

  onProgress(2, 6, 'Creating Byte directory structure...', 0.35);
  const workspaceDir = path.join(targetDir, 'workspace');
  const scriptDir = path.join(targetDir, 'script');
  const autoexcDir = path.join(targetDir, 'autoexc');

  ensureDir(workspaceDir);
  ensureDir(scriptDir);
  ensureDir(autoexcDir);

  const sampleScript = `print("Hello from Byte Executor!")\nprint("Local Player:", game.Players.LocalPlayer.Name)\n`;
  fs.writeFileSync(path.join(scriptDir, 'welcome.lua'), sampleScript, 'utf8');

  const sampleAuto = `print("[Byte] Auto-exec initialized.")\n`;
  fs.writeFileSync(path.join(autoexcDir, 'auto_init.lua'), sampleAuto, 'utf8');

  onProgress(3, 6, 'Installing Byte.exe executable...', 0.55);
  const targetExe = path.join(targetDir, 'Byte.exe');
  if (fs.existsSync(byteExeSrc)) {
    fs.copyFileSync(byteExeSrc, targetExe);
  } else {

    const batLauncher = `@echo off\ncd /d "%~dp0"\nstart "" "ByteUI.exe"\n`;
    fs.writeFileSync(path.join(targetDir, 'launch.bat'), batLauncher);
  }

  onProgress(4, 6, 'Deploying Byte UI client and assets...', 0.75);
  const targetUi = path.join(targetDir, 'ui');
  if (fs.existsSync(uiSrc)) {
    copyRecursive(uiSrc, targetUi);
  }

  const iconSrc = path.join(installerAssets, 'byte.ico');
  const targetIcon = path.join(targetDir, 'byte.ico');
  if (fs.existsSync(iconSrc)) {
    fs.copyFileSync(iconSrc, targetIcon);
  }

  const installedStartBat = `@echo off
title Byte
cd /d "%~dp0"
if exist "Byte.exe" (
    start "" "Byte.exe"
) else (
    echo [Byte] Launching Byte UI...
    start "" "ui\\index.html"
)
`;
  fs.writeFileSync(path.join(targetDir, 'start.bat'), installedStartBat, 'utf8');

  onProgress(5, 6, 'Configuring desktop and system shortcuts...', 0.90);
  if (options.createDesktopShortcut !== false) {
    const desktopDir = path.join(os.homedir(), 'Desktop');
    if (fs.existsSync(desktopDir)) {
      createShortcut(targetExe, path.join(desktopDir, 'Byte.lnk'), 'Byte Roblox Launcher & Executor', targetIcon);
    }
  }

  if (options.createStartMenuShortcut !== false) {
    const startMenuDir = path.join(process.env.APPDATA || path.join(os.homedir(), 'AppData', 'Roaming'), 'Microsoft', 'Windows', 'Start Menu', 'Programs');
    if (fs.existsSync(startMenuDir)) {
      createShortcut(targetExe, path.join(startMenuDir, 'Byte.lnk'), 'Byte Roblox Launcher & Executor', targetIcon);
    }
  }

  onProgress(6, 6, 'Byte installation completed successfully!', 1.0);

  return {
    ok: true,
    targetDir,
    targetExe,
    workspaceDir,
    scriptDir,
    autoexcDir
  };
}

if (require.main === module) {
  const customTarget = process.argv[2];
  const targetDir = customTarget || getDefaultInstallDir();
  console.log(`===============================================`);
  console.log(`              BYTE INSTALLER                   `);
  console.log(`===============================================`);
  console.log(`Target Directory: ${targetDir}`);
  console.log(`\nBeginning installation...\n`);

  installByte({ targetDir }, (step, total, msg, progress) => {
    const bar = '='.repeat(Math.round(progress * 25)).padEnd(25, ' ');
    console.log(`[${step}/${total}] [${bar}] ${Math.round(progress * 100)}% - ${msg}`);
  }).then((res) => {
    console.log(`\n===============================================`);
    console.log(`[OK] Byte successfully installed to:`);
    console.log(`     ${res.targetDir}`);
    console.log(`\nInstalled Folders:`);
    console.log(`  - ${res.workspaceDir}`);
    console.log(`  - ${res.scriptDir}`);
    console.log(`  - ${res.autoexcDir}`);
    console.log(`Executable:`);
    console.log(`  - ${res.targetExe}`);
    console.log(`===============================================\n`);
  }).catch((err) => {
    console.error(`[ERROR] Installation failed:`, err);
    process.exit(1);
  });
}

function isByteInstalled(targetDir = getDefaultInstallDir()) {
  const exePath = path.join(targetDir, 'Byte.exe');
  return fs.existsSync(exePath);
}

function uninstallByte(targetDir = getDefaultInstallDir()) {
  try {
    if (fs.existsSync(targetDir)) {
      fs.rmSync(targetDir, { recursive: true, force: true });
    }
    const desktopLnk = path.join(os.homedir(), 'Desktop', 'Byte.lnk');
    if (fs.existsSync(desktopLnk)) {
      try { fs.unlinkSync(desktopLnk); } catch {}
    }
    const startMenuDir = path.join(process.env.APPDATA || path.join(os.homedir(), 'AppData', 'Roaming'), 'Microsoft', 'Windows', 'Start Menu', 'Programs');
    const startMenuLnk = path.join(startMenuDir, 'Byte.lnk');
    if (fs.existsSync(startMenuLnk)) {
      try { fs.unlinkSync(startMenuLnk); } catch {}
    }
    return { ok: true };
  } catch (err) {
    return { ok: false, error: err.message };
  }
}

module.exports = {
  getDefaultInstallDir,
  installByte,
  isByteInstalled,
  uninstallByte
};
