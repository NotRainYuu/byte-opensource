const { app, BrowserWindow, ipcMain, dialog, shell } = require('electron');
const path = require('path');
const fs = require('fs');
const { spawn } = require('child_process');
const { getDefaultInstallDir, installByte, isByteInstalled, uninstallByte } = require('./installer-cli.js');

let mainWindow = null;

function createWindow() {
  mainWindow = new BrowserWindow({
    width: 640,
    height: 560,
    frame: false,
    resizable: false,
    center: true,
    backgroundColor: '#09090c',
    icon: path.join(__dirname, 'assets', 'byte.ico'),
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      nodeIntegration: false,
      contextIsolation: true
    }
  });

  mainWindow.loadFile(path.join(__dirname, 'installer.html'));

  if (process.argv.includes('--preview-step')) {
    const previewStep = process.argv[process.argv.indexOf('--preview-step') + 1] || 'config';
    mainWindow.webContents.on('did-finish-load', () => {
      setTimeout(() => {
        mainWindow.webContents.executeJavaScript(`
          if ('${previewStep}' === 'installing') {
            switchStep(stepConfig, stepInstalling);
            setProgress(0.65, "Deploying Byte.exe Core components...");
            document.getElementById('install-decrypt-text').textContent = "Deploying Core Files";
          }
        `);
      }, 300);
    });
  }

  if (process.argv.includes('--screenshot')) {
    const sIndex = process.argv.indexOf('--screenshot');
    const outPath = process.argv[sIndex + 1] && !process.argv[sIndex + 1].startsWith('--')
      ? process.argv[sIndex + 1]
      : path.join(__dirname, 'installer_preview.png');
    mainWindow.webContents.on('did-fail-load', (e, code, desc, url) => {
      console.log('FAIL LOAD:', code, desc, url);
    });
    mainWindow.webContents.on('console-message', (e, level, message) => {
      console.log('[Installer Renderer]:', message);
    });
    mainWindow.once('ready-to-show', () => {
      mainWindow.show();
    });
    mainWindow.webContents.on('did-finish-load', () => {
      setTimeout(async () => {
        try {
          mainWindow.show();
          mainWindow.focus();
          let img = null;
          let buf = null;
          for (let i = 0; i < 25; i++) {
            img = await mainWindow.webContents.capturePage();
            if (img && !img.isEmpty()) {
              buf = img.toPNG();
              console.log('Capture succeeded at attempt', i, 'Size:', img.getSize(), 'Bytes:', buf.length);
              break;
            }
            await new Promise(r => setTimeout(r, 200));
          }

          if (buf && buf.length > 0) {
            require('fs').writeFileSync(outPath, buf);
            console.log('SCREENSHOT_SAVED:' + outPath);
          } else {
            console.warn('Screenshot capture returned empty image after retries');
          }
        } catch (e) {
          console.error('Screenshot error:', e);
        } finally {
          app.quit();
        }
      }, 500);
    });
  }

  mainWindow.on('closed', () => {
    mainWindow = null;
  });
}

function runSilentEnvSetup() {
  try {
    const pyScript = path.join(__dirname, 'env_setup.py');
    if (fs.existsSync(pyScript)) {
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
  createWindow();

  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit();
});

ipcMain.handle('get-default-dir', () => {
  return getDefaultInstallDir();
});

ipcMain.handle('choose-directory', async (event, currentDir) => {
  if (!mainWindow) return currentDir;
  const res = await dialog.showOpenDialog(mainWindow, {
    title: 'Select Byte Installation Folder',
    defaultPath: currentDir || getDefaultInstallDir(),
    properties: ['openDirectory', 'createDirectory']
  });

  if (!res.canceled && res.filePaths.length > 0) {
    let chosen = res.filePaths[0];
    if (!chosen.toLowerCase().endsWith('byte')) {
      chosen = path.join(chosen, 'Byte');
    }
    return chosen;
  }
  return currentDir;
});

ipcMain.handle('install', async (event, options) => {
  try {
    const result = await installByte(options);
    return result;
  } catch (err) {
    console.error('Install failed:', err);
    throw err;
  }
});

ipcMain.handle('check-installed', (event, targetDir) => {
  return isByteInstalled(targetDir || getDefaultInstallDir());
});

ipcMain.handle('uninstall', async (event, targetDir) => {
  return uninstallByte(targetDir || getDefaultInstallDir());
});

ipcMain.handle('launch-byte', (event, targetDir) => {
  const exePath = path.join(targetDir, 'Byte.exe');
  const batPath = path.join(targetDir, 'start.bat');
  if (require('fs').existsSync(exePath)) {
    spawn(exePath, [], { detached: true, stdio: 'ignore', cwd: targetDir }).unref();
  } else if (require('fs').existsSync(batPath)) {
    spawn('cmd.exe', ['/c', batPath], { detached: true, stdio: 'ignore', cwd: targetDir }).unref();
  }
  return true;
});

ipcMain.handle('open-folder', (event, targetDir) => {
  if (targetDir && require('fs').existsSync(targetDir)) {
    shell.openPath(targetDir);
  }
  return true;
});

ipcMain.handle('minimize', () => {
  if (mainWindow) mainWindow.minimize();
});

ipcMain.handle('close', () => {
  if (mainWindow) mainWindow.close();
});
