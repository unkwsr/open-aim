const { contextBridge, ipcRenderer } = require("electron");
contextBridge.exposeInMainWorld("__aimDesktop", { coach: { send: (json) => ipcRenderer.send("page", json) } });
