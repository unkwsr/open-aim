const { contextBridge, ipcRenderer, webFrame, webUtils } = require("electron");

try {
  if (/^https?:$/.test(location.protocol) && /^(localhost|127\.0\.0\.1)$/.test(location.hostname)
      && localStorage.length === 0) {
    const aidsOff = { headLines: false, killOrder: false, aimLine: false, minimapBots: false };
    localStorage.setItem("al-aim-aids-v1", JSON.stringify({ easy: aidsOff, other: aidsOff }));
    localStorage.setItem("al-preaim-assist-v1", JSON.stringify({ line: false, easyLine: false, spots: false }));
    const seed = ipcRenderer.sendSync("aim:tester-settings");
    if (seed) for (const [key, value] of Object.entries(seed)) localStorage.setItem(key, value);
  }
  if (/^https?:$/.test(location.protocol) && /^(localhost|127\.0\.0\.1)$/.test(location.hostname)
      && !localStorage.getItem("ov-skin-defaults-v1")) {
    localStorage.setItem("es-melee-skin", "kuronami");
    localStorage.setItem("es-vandal-skin", "champions-vandal");
    localStorage.setItem("es-phantom-skin", "recon-phantom-red");
    localStorage.setItem("es-sheriff-skin", "arcane-sheriff");
    localStorage.setItem("ov-skin-defaults-v1", "1");
  }
} catch (error) { console.warn("New player defaults:", error); }

const dialogLocale = () => document.documentElement.lang === "ru" ? "ru" : "en";
contextBridge.exposeInMainWorld("__aimDesktop", {
  skins: {
    list: retry => ipcRenderer.invoke("aim:skins:list", retry),
    preview: id => ipcRenderer.invoke("aim:skins:preview", id),
    community: retry => ipcRenderer.invoke("aim:skins:community", retry),
    communityPreview: id => ipcRenderer.invoke("aim:skins:communityPreview", id),
    catalogDownload: id => ipcRenderer.invoke("aim:skins:catalogDownload", id),
    localInspect: filePath => ipcRenderer.invoke("aim:skins:localInspect", filePath),
    localInstall: token => ipcRenderer.invoke("aim:skins:localInstall", token),
    localCancel: token => ipcRenderer.invoke("aim:skins:localCancel", token),
    localUninstall: id => ipcRenderer.invoke("aim:skins:localUninstall", id),
    pathForFile: file => webUtils.getPathForFile(file),
    download: id => ipcRenderer.invoke("aim:skins:change","download",id),
    delete: id => ipcRenderer.invoke("aim:skins:change","delete",id),
    cancel: id => ipcRenderer.send("aim:skins:cancel",id),
    onProgress: callback => {
      const listener = (_event, data) => callback(data);
      ipcRenderer.on("aim:skins:progress",listener);
      return () => ipcRenderer.removeListener("aim:skins:progress",listener);
    }
  },
  updates: process.platform === "darwin" ? undefined : {
    state: () => ipcRenderer.invoke("aim:updates:state"),
    check: () => ipcRenderer.invoke("aim:updates:check"),
    directory: () => ipcRenderer.invoke("aim:updates:directory", dialogLocale()),
    install: () => ipcRenderer.invoke("aim:updates:install"),
    cancel: () => ipcRenderer.invoke("aim:updates:cancel"),
    releases: () => ipcRenderer.invoke("aim:updates:releases"),
    onState: callback => {
      const listener = (_event, state) => callback(state);
      ipcRenderer.on("aim:updates:state", listener);
      return () => ipcRenderer.removeListener("aim:updates:state", listener);
    },
  },
  valorant: {
    choose: () => ipcRenderer.invoke("aim:valorant:choose", dialogLocale()),
    setVsync: on => ipcRenderer.invoke("aim:valorant:vsync", on),
  },
  // aimval-install-v1 (aimval-card.js): download and open AIMVAL's Windows setup (aimval-install.js).
  aimval: process.platform === "win32" ? { install: () => ipcRenderer.invoke("aim:aimval:install") } : undefined,
  fullscreen: () => ipcRenderer.send("aim:fullscreen"),
  native: {
    state: () => ipcRenderer.invoke("aim:native:state"),
    warm: () => ipcRenderer.invoke("aim:native:warm"),
    load: (doc, brief, storage) => ipcRenderer.invoke("aim:native:load", doc, brief, storage),
    start: () => ipcRenderer.send("aim:native:cmd", "start"),
    resume: (storage) => ipcRenderer.send("aim:native:cmd", "resume", storage),
    prepareSkin: (weapon, storage) => ipcRenderer.invoke("aim:native:prepare-skin", weapon, storage),
    quit: () => ipcRenderer.send("aim:native:cmd", "quit-round"),
    restart: () => ipcRenderer.send("aim:native:cmd", "restart"),
    replay: (storage) => ipcRenderer.send("aim:native:cmd", "replay", storage),
    handback: () => ipcRenderer.send("aim:native:cmd", "handback"),
    watchControl: (control) => ipcRenderer.send("aim:native:cmd", "watch-control", control),
    onEvent: callback => {
      const listener = (_event, message) => callback(message);
      ipcRenderer.on("aim:native:event", listener);
      return () => ipcRenderer.removeListener("aim:native:event", listener);
    },
  },
  quit: () => ipcRenderer.send("aim:app:quit"),
  backups: {
    list: () => ipcRenderer.invoke("aim:backups:list"),
    create: () => ipcRenderer.invoke("aim:backups:create"),
    restore: (id) => ipcRenderer.invoke("aim:backups:restore", id),
    exportTo: (id) => ipcRenderer.invoke("aim:backups:export", id, dialogLocale()),
    importFrom: () => ipcRenderer.invoke("aim:backups:import", dialogLocale()),
    openFolder: () => ipcRenderer.invoke("aim:backups:open"),
  },
  studio: {
    list: () => ipcRenderer.invoke("aim:studio:list"),
    get: (code) => ipcRenderer.invoke("aim:studio:get", code),
    save: (payload) => ipcRenderer.invoke("aim:studio:save", payload),
    remove: (code) => ipcRenderer.invoke("aim:studio:remove", code),
    record: (payload) => ipcRenderer.invoke("aim:studio:record", payload),
    clearRecording: () => ipcRenderer.invoke("aim:studio:clearRecording"),
    runs: () => ipcRenderer.invoke("aim:studio:runs"),
    saveRun: (payload) => ipcRenderer.invoke("aim:studio:saveRun", payload),
    renameRun: (payload) => ipcRenderer.invoke("aim:studio:renameRun", payload),
    removeRun: (id) => ipcRenderer.invoke("aim:studio:removeRun", id),
    bots: () => ipcRenderer.invoke("aim:studio:bots"),
    saveBot: (payload) => ipcRenderer.invoke("aim:studio:saveBot", payload),
    renameBot: (payload) => ipcRenderer.invoke("aim:studio:renameBot", payload),
    removeBot: (id) => ipcRenderer.invoke("aim:studio:removeBot", id),
  },
  hitSound: {
    pick: () => ipcRenderer.invoke("aim:hitsound:pick", dialogLocale()),
    read: () => ipcRenderer.invoke("aim:hitsound:read"),
  },
  workshop: {
    login: () => ipcRenderer.invoke("aim:workshop:login"),
    status: () => ipcRenderer.invoke("aim:workshop:status"),
    logout: () => ipcRenderer.invoke("aim:workshop:logout"),
    avatar: () => ipcRenderer.invoke("aim:workshop:avatar"),
    like: (code, on) => ipcRenderer.invoke("aim:workshop:like", code, on),
    likeState: (code) => ipcRenderer.invoke("aim:workshop:likeState", code),
    boards: () => ipcRenderer.invoke("aim:workshop:boards"),
    rankedCodes: () => ipcRenderer.invoke("aim:workshop:rankedCodes"),
    scores: (code, options) => ipcRenderer.invoke("aim:workshop:scores", code, options),
    refresh: () => ipcRenderer.invoke("aim:workshop:refresh"),
    setPerk: (perk) => ipcRenderer.invoke("aim:workshop:setPerk", perk),
    setTitle: (title) => ipcRenderer.invoke("aim:workshop:setTitle", title),
    submitScore: (code, round, played) => ipcRenderer.invoke("aim:workshop:submitScore", code, round, played),
    watchRun: (code, place, name) => ipcRenderer.invoke("aim:workshop:watchRun", code, place, name),
    setCover: (code, image, type) => ipcRenderer.invoke("aim:workshop:cover", code, image, type),
    publish: (code, form) => ipcRenderer.invoke("aim:workshop:publish", code, form ?? null),
    coachRank: (code, on) => ipcRenderer.invoke("aim:workshop:coachRank", code, on),
    mine: () => ipcRenderer.invoke("aim:workshop:mine"),
    update: (code, target, form) => ipcRenderer.invoke("aim:workshop:update", code, target, form ?? null),
    copyToStudio: (code) => ipcRenderer.invoke("aim:workshop:copyToStudio", code),
    editInStudio: (code) => ipcRenderer.invoke("aim:workshop:editInStudio", code),
    own: (code, action, value) => ipcRenderer.invoke("aim:workshop:own", code, action, value ?? null),
    pending: () => ipcRenderer.invoke("aim:workshop:pending"),
    moderate: (code, action) => ipcRenderer.invoke("aim:workshop:moderate", code, action),
    published: () => ipcRenderer.invoke("aim:workshop:published"),
    settings: () => ipcRenderer.invoke("aim:workshop:settings"),
    setSettings: (value) => ipcRenderer.invoke("aim:workshop:setSettings", value),
    banned: () => ipcRenderer.invoke("aim:workshop:banned"),
    unban: (accountId) => ipcRenderer.invoke("aim:workshop:unban", accountId),
    boardRemove: (accountId) => ipcRenderer.invoke("aim:workshop:boardRemove", accountId),
    boardShadow: (accountId) => ipcRenderer.invoke("aim:workshop:boardShadow", accountId),
    preview: (code) => ipcRenderer.invoke("aim:workshop:preview", code),
    download: (code, on) => ipcRenderer.invoke("aim:workshop:download", code, on),
    sharePlaylist: (pl) => ipcRenderer.invoke("aim:playlist:share", pl),
    getPlaylist: (code) => ipcRenderer.invoke("aim:playlist:get", code),
    downloads: () => ipcRenderer.invoke("aim:workshop:downloads"),
    onAuth: (callback) => {
      const listener = (_event, result) => callback(result);
      ipcRenderer.on("aim:workshop:auth", listener);
      return () => ipcRenderer.removeListener("aim:workshop:auth", listener);
    },
  },
  setVsync: (on) => ipcRenderer.send("aim:shell:vsync", on === true),
  frameLog: (report) => ipcRenderer.send("aim:frame-log", report),
  logPreparationError: (report) => ipcRenderer.invoke("aim:preparation:error", report),
  performance: {
    start: (description) => ipcRenderer.invoke("aim:performance:start", description),
    append: (packet) => ipcRenderer.invoke("aim:performance:append", packet),
    last: (packet) => ipcRenderer.send("aim:performance:last", packet),
    stop: () => ipcRenderer.invoke("aim:performance:stop"),
    profile: (request) => ipcRenderer.invoke("aim:performance:profile", request),
    onFlush: (callback) => ipcRenderer.on("aim:performance:flush", () => {
      Promise.resolve().then(callback).finally(() => ipcRenderer.send("aim:performance:flushed")).catch(() => {});
    }),
  },
  restart: () => ipcRenderer.send("aim:shell:restart"),
  display: {
    get: () => ipcRenderer.sendSync("aim:display:get"),
    set: (mode) => ipcRenderer.send("aim:display:set", Number(mode)),
  },
  discord: {
    get: () => ipcRenderer.sendSync("aim:discord:get"),
    set: on => ipcRenderer.send("aim:discord:set", on === true),
  },
});

const shellInfo = ipcRenderer.sendSync("aim:shell:info");

webFrame.executeJavaScript(`(() => {
  const request = function () { window.__aimDesktop.fullscreen(); return Promise.resolve(); };
  Element.prototype.requestFullscreen = request;
  if (Element.prototype.webkitRequestFullscreen) Element.prototype.webkitRequestFullscreen = request;

  const info = ${JSON.stringify(shellInfo)};
  window.aimDesktop = {
    shell: "electron",
    version: info.version,
    vsync: info.vsync,
    vsyncSaved: info.vsyncSaved,
    installed: info.installed === true,
    displays: info.displays,
    setVsync(on) { this.vsyncSaved = on === true; window.__aimDesktop.setVsync(on === true); },
    restart() { window.__aimDesktop.restart(); },
    pageReady() {},
    pointerLock() {},
  };
})()`);
