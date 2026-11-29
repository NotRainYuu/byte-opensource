const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('electronApi', {
  getDefaultDir: () => ipcRenderer.invoke('get-default-dir'),
  chooseDirectory: (current) => ipcRenderer.invoke('choose-directory', current),
  install: (options) => ipcRenderer.invoke('install', options),
  checkInstalled: (targetDir) => ipcRenderer.invoke('check-installed', targetDir),
  uninstall: (targetDir) => ipcRenderer.invoke('uninstall', targetDir),
  launchByte: (targetDir) => ipcRenderer.invoke('launch-byte', targetDir),
  openFolder: (targetDir) => ipcRenderer.invoke('open-folder', targetDir),
  minimize: () => ipcRenderer.invoke('minimize'),
  close: () => ipcRenderer.invoke('close')
});
