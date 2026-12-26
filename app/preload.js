// The game asks for browser (HTML) fullscreen whenever a map starts, and Chromium
// always leaves that mode on Esc. Turn those requests into window fullscreen
// instead, which only F11 toggles, so Esc can be used in-game without dropping
// out of fullscreen.
const { contextBridge, ipcRenderer, webFrame } = require("electron");

// new-player-defaults-v1 (14 Nov 2026): a brand-new player (nothing saved yet for the game's address)
// starts with Kuronami melee, Champions 2021 Vandal, Recon Phantom and every pre-aim aid off. Runs before
// any page script; a player with saved data (e.g. updating from 1.3.0) is left exactly as they were.
try {
  if (/^https?:$/.test(location.protocol) && /^(localhost|127\.0\.0\.1)$/.test(location.hostname)
      && localStorage.length === 0) {
    const aidsOff = { headLines: false, killOrder: false, aimLine: false, minimapBots: false };
    localStorage.setItem("al-aim-aids-v1", JSON.stringify({ easy: aidsOff, other: aidsOff }));
    localStorage.setItem("al-preaim-assist-v1", JSON.stringify({ line: false, easyLine: false, spots: false }));
    // tester-settings-v1: a tester zip's own video settings (main.js "aim:tester-settings").
    const seed = ipcRenderer.sendSync("aim:tester-settings");
    if (seed) for (const [key, value] of Object.entries(seed)) localStorage.setItem(key, value);
  }
  // skin-defaults-v1 (14 Nov 2026): once per player, new AND updating (e.g. from 1.3.0): Kuronami melee,
  // Champions 2021 Vandal, Recon Phantom (red), Arcane Sheriff. The flag stops it running again, so a skin the
  // player picks afterwards stays.
  if (/^https?:$/.test(location.protocol) && /^(localhost|127\.0\.0\.1)$/.test(location.hostname)
      && !localStorage.getItem("ov-skin-defaults-v1")) {
    localStorage.setItem("es-melee-skin", "kuronami");
    localStorage.setItem("es-vandal-skin", "champions-vandal");
    localStorage.setItem("es-phantom-skin", "recon-phantom-red");
    localStorage.setItem("es-sheriff-skin", "arcane-sheriff");
    localStorage.setItem("ov-skin-defaults-v1", "1");
  }
} catch (error) { console.warn("New player defaults:", error); }

// on-demand-content-v1: a saved skin (or one of the defaults above) that is not downloaded falls back to the plain gun,
// before any page script reads it.
let content = { enabled: false, groups: [] };
try {
  content = ipcRenderer.sendSync("aim:content:get") || content;
  if (content.enabled && /^(localhost|127\.0\.0\.1)$/.test(location.hostname)) {
    const absent = new Set(content.groups.filter(g => g.kind === "skin" && g.state !== "installed").flatMap(g => g.ids));
    for (const weapon of ["ghost", "sheriff", "vandal", "phantom", "guardian", "operator", "melee"]) {
      const key = `es-${weapon}-skin`, saved = localStorage.getItem(key);
      // Nothing saved for the Phantom means BlastX in the game's own code.
      if (absent.has(saved ?? (weapon === "phantom" ? "blastx-phantom" : ""))) localStorage.setItem(key, weapon === "vandal" ? "default-vandal" : "default");
    }
  }
} catch (error) { console.warn("Downloaded skins:", error); }

const dialogLocale = () => document.documentElement.lang === "ru" ? "ru" : "en";
contextBridge.exposeInMainWorld("__aimDesktop", {
  // on-demand-content-v1 (content-store.js / content-api.js): download and delete built-in skins and maps.
  content: {
    initial: content,
    download: id => ipcRenderer.invoke("aim:content:download", id),
    cancel: id => ipcRenderer.invoke("aim:content:cancel", id),
    remove: id => ipcRenderer.invoke("aim:content:remove", id),
    skins: () => ipcRenderer.invoke("aim:content:skins"),
    onState: callback => { ipcRenderer.on("aim:content:state", (_event, state) => callback(state)); },
  },
  skins: {
    list: retry => ipcRenderer.invoke("aim:skins:list", retry),
    preview: id => ipcRenderer.invoke("aim:skins:preview", id),
    download: id => ipcRenderer.invoke("aim:skins:change","download",id),
    delete: id => ipcRenderer.invoke("aim:skins:change","delete",id),
    cancel: id => ipcRenderer.send("aim:skins:cancel",id),
    onProgress: callback => {
      const listener = (_event, data) => callback(data);
      ipcRenderer.on("aim:skins:progress",listener);
      return () => ipcRenderer.removeListener("aim:skins:progress",listener);
    }
  },
  // From release 1.3.0: in-app updater (release-updates.js) and VALORANT settings import (valorant-import-ipc.js).
  updates: process.platform === "darwin" ? undefined : { // mac-engine-v1: it installs Windows releases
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
  // native-round-v1 (native-round.js / native-round-ui.js): rounds in the native engine.
  native: {
    state: () => ipcRenderer.invoke("aim:native:state"),
    warm: () => ipcRenderer.invoke("aim:native:warm"),
    load: (doc, brief, storage) => ipcRenderer.invoke("aim:native:load", doc, brief, storage),
    start: () => ipcRenderer.send("aim:native:cmd", "start"),
    resume: (storage) => ipcRenderer.send("aim:native:cmd", "resume", storage),
    prepareSkin: (weapon, storage) => ipcRenderer.invoke("aim:native:prepare-skin", weapon, storage),
    quit: () => ipcRenderer.send("aim:native:cmd", "quit-round"),
    // restart-inplace-v1: native rebuilds the round itself (same drill, new seed), no quit + reload.
    restart: () => ipcRenderer.send("aim:native:cmd", "restart"),
    // replay-inplace-v1: Play again after a result, same drill, current settings.
    replay: (storage) => ipcRenderer.send("aim:native:cmd", "replay", storage),
    // handback-paint-v1: the results screen has painted; the native window may hide now.
    handback: () => ipcRenderer.send("aim:native:cmd", "handback"),
    // replay-controls-v1: Watch seek / speed / pause ({ seek: seconds, speed, paused }).
    watchControl: (control) => ipcRenderer.send("aim:native:cmd", "watch-control", control),
    onEvent: callback => {
      const listener = (_event, message) => callback(message);
      ipcRenderer.on("aim:native:event", listener);
      return () => ipcRenderer.removeListener("aim:native:event", listener);
    },
  },
  // exit-button-v1 (exit-button.js): close the app (main.js checks it comes from the trainer window).
  quit: () => ipcRenderer.send("aim:app:quit"),
  // Backups panel (lobby-bar.js); see backups.js.
  backups: {
    list: () => ipcRenderer.invoke("aim:backups:list"),
    create: () => ipcRenderer.invoke("aim:backups:create"),
    restore: (id) => ipcRenderer.invoke("aim:backups:restore", id),
    exportTo: (id) => ipcRenderer.invoke("aim:backups:export", id, dialogLocale()),
    importFrom: () => ipcRenderer.invoke("aim:backups:import", dialogLocale()),
    openFolder: () => ipcRenderer.invoke("aim:backups:open"),
  },
  // Studio drills, also listed in VALORANT Training (studio-store.js).
  studio: {
    list: () => ipcRenderer.invoke("aim:studio:list"),
    get: (code) => ipcRenderer.invoke("aim:studio:get", code),
    save: (payload) => ipcRenderer.invoke("aim:studio:save", payload),
    remove: (code) => ipcRenderer.invoke("aim:studio:remove", code),
    record: (payload) => ipcRenderer.invoke("aim:studio:record", payload),
    clearRecording: () => ipcRenderer.invoke("aim:studio:clearRecording"),
    // Run library (copycat runs to reuse).
    runs: () => ipcRenderer.invoke("aim:studio:runs"),
    saveRun: (payload) => ipcRenderer.invoke("aim:studio:saveRun", payload),
    renameRun: (payload) => ipcRenderer.invoke("aim:studio:renameRun", payload),
    removeRun: (id) => ipcRenderer.invoke("aim:studio:removeRun", id),
    // Bot library: saved bot settings, by bot type (studio-store.js).
    bots: () => ipcRenderer.invoke("aim:studio:bots"),
    saveBot: (payload) => ipcRenderer.invoke("aim:studio:saveBot", payload),
    renameBot: (payload) => ipcRenderer.invoke("aim:studio:renameBot", payload),
    removeBot: (id) => ipcRenderer.invoke("aim:studio:removeBot", id),
  },
  hitSound: {
    pick: () => ipcRenderer.invoke("aim:hitsound:pick", dialogLocale()),
    read: () => ipcRenderer.invoke("aim:hitsound:read"),
  },
  coach: { // coach-switch-v1
    send: (json) => { if (typeof json === "string") ipcRenderer.send("aim:coach:send", json); }, // Coach's page adapter
    state: () => ipcRenderer.invoke("aim:coach:state"),
    start: () => ipcRenderer.invoke("aim:coach:start"),
    turn: (on) => ipcRenderer.invoke("aim:coach:switch", on === true),
    replays: (on) => ipcRenderer.invoke("aim:coach:replays", on === true), // replays-download-v1
    onState: (cb) => { ipcRenderer.on("aim:coach:state", (_event, state) => cb(state)); },
    import: (pick) => ipcRenderer.invoke("aim:coach:import", pick === "folder" ? "folder" : "files"),
  },
  workshop: {
    login: () => ipcRenderer.invoke("aim:workshop:login"),
    status: () => ipcRenderer.invoke("aim:workshop:status"),
    logout: () => ipcRenderer.invoke("aim:workshop:logout"),
    avatar: () => ipcRenderer.invoke("aim:workshop:avatar"),
    like: (code, on) => ipcRenderer.invoke("aim:workshop:like", code, on),
    likeState: (code) => ipcRenderer.invoke("aim:workshop:likeState", code),
    boards: () => ipcRenderer.invoke("aim:workshop:boards"),
    rankedCodes: () => ipcRenderer.invoke("aim:workshop:rankedCodes"), // unrank-fix-v1
    scores: (code, options) => ipcRenderer.invoke("aim:workshop:scores", code, options),
    refresh: () => ipcRenderer.invoke("aim:workshop:refresh"),
    setPerk: (perk) => ipcRenderer.invoke("aim:workshop:setPerk", perk),
    setTitle: (title) => ipcRenderer.invoke("aim:workshop:setTitle", title),
    submitScore: (code, round, played) => ipcRenderer.invoke("aim:workshop:submitScore", code, round, played),
    watchRun: (code, place, name, wear) => ipcRenderer.invoke("aim:workshop:watchRun", code, place, name, wear), // run-replay-v1
    setCover: (code, image, type) => ipcRenderer.invoke("aim:workshop:cover", code, image, type),
    publish: (code, form) => ipcRenderer.invoke("aim:workshop:publish", code, form ?? null),
    coachRank: (code, on) => ipcRenderer.invoke("aim:workshop:coachRank", code, on), // coach-tools-v1
    mine: () => ipcRenderer.invoke("aim:workshop:mine"),
    update: (code, target, form) => ipcRenderer.invoke("aim:workshop:update", code, target, form ?? null),
    copyToStudio: (code) => ipcRenderer.invoke("aim:workshop:copyToStudio", code), // copy-drills-v1
    editInStudio: (code) => ipcRenderer.invoke("aim:workshop:editInStudio", code), // studio-source-v1
    own: (code, action, value) => ipcRenderer.invoke("aim:workshop:own", code, action, value ?? null),
    pending: () => ipcRenderer.invoke("aim:workshop:pending"),
    moderate: (code, action) => ipcRenderer.invoke("aim:workshop:moderate", code, action),
    published: () => ipcRenderer.invoke("aim:workshop:published"),
    settings: () => ipcRenderer.invoke("aim:workshop:settings"),
    setSettings: (value) => ipcRenderer.invoke("aim:workshop:setSettings", value),
    banned: () => ipcRenderer.invoke("aim:workshop:banned"),
    unban: (accountId) => ipcRenderer.invoke("aim:workshop:unban", accountId),
    boardRemove: (accountId) => ipcRenderer.invoke("aim:workshop:boardRemove", accountId), // board-remove-v1
    boardShadow: (accountId) => ipcRenderer.invoke("aim:workshop:boardShadow", accountId), // board-shadow-v1
    preview: (code) => ipcRenderer.invoke("aim:workshop:preview", code),
    download: (code, on) => ipcRenderer.invoke("aim:workshop:download", code, on), // workshop-download-v1
    sharePlaylist: (pl) => ipcRenderer.invoke("aim:playlist:share", pl), // playlist-share-v1
    getPlaylist: (code) => ipcRenderer.invoke("aim:playlist:get", code),
    downloads: () => ipcRenderer.invoke("aim:workshop:downloads"),
    onAuth: (callback) => {
      const listener = (_event, result) => callback(result);
      ipcRenderer.on("aim:workshop:auth", listener);
      return () => ipcRenderer.removeListener("aim:workshop:auth", listener);
    },
  },
  // Desktop frame settings (window.aimDesktop below); see main.js.
  setVsync: (on) => ipcRenderer.send("aim:shell:vsync", on === true),
  // Slow-frame report for the round that just ended (frame-log.js).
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
  // discord-status-v1: Settings > General > Discord status (discord-status-setting.js)
  // display-mode-v1: 0 Fullscreen, 1 Windowed fullscreen, 2 Windowed (main.js).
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

  // The game shows its desktop-only video settings (Frame mode: Unlimited, FPS cap,
  // VSync) when it finds its desktop shell as window.aimDesktop. A plain page object,
  // so vsyncSaved can follow the toggle until the restart.
  const info = ${JSON.stringify(shellInfo)};
  window.aimDesktop = {
    shell: "electron",
    version: info.version,
    build: info.build || "",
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
