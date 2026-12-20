// game-files-v1: the "Downloading game files" window (game-files.js) talks to the main process only through this.
const { contextBridge, ipcRenderer } = require("electron");
contextBridge.exposeInMainWorld("gameFiles", {
  onState: (cb) => ipcRenderer.on("game-files:state", (_e, state) => cb(state)),
  retry: () => ipcRenderer.send("game-files:retry"),
  quit: () => ipcRenderer.send("game-files:quit"),
  admin: () => ipcRenderer.send("game-files:admin"),
});
