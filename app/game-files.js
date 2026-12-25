// game-files-v1 (17 Dec 2026): the setup no longer carries the big game files (map models, web skin files and
// the native engine's packs, ~14 GB on disk). On start the installed game checks them against content-list.json
// (made at build time by scripts/content-list.mjs) and downloads what is missing from this version's GitHub
// release, using the same openVaim-manifest.json + openVaim-pack-N.bin files as the in-app patch updater.
// Each file is checked (sha256) and written to "<file>.part" first, so a cut-off download never leaves a broken
// file behind, and files that finished stay finished: the next start only fetches the rest.
// on-demand-content-v1 (21 Dec 2026): only the core comes on the first start. Files that belong to a skin or a map
// carry group names in the list and are downloaded when the player picks them (content-store.js).
const fs = (() => { try { return require("original-fs"); } catch { return require("node:fs"); } })();
const path = require("node:path");
const crypto = require("node:crypto");
const zlib = require("node:zlib");
const asarFs = require("node:fs"); // content-list.json sits inside app.asar
const patch = require("./patch-update");

// Folders under resources/ that the setup leaves out (the build filters and content-list.mjs use the same list).
const CONTENT_ROOTS = ["site/aim-maps", "site/aim-viewmodel", "site/media", "base/aim-maps", "native/assets-local"];
const RELEASE_PREFIX = require("./update-release-source.cjs").contentSource();
const RETRIES = 4;
const STALL_MS = 60 * 1000;

function readList(file) {
  try {
    const data = JSON.parse(asarFs.readFileSync(file, "utf8"));
    return Array.isArray(data.files) ? data.files.filter(f => Array.isArray(f) && patch.safeRelative(f[0]) && Number.isSafeInteger(f[1])) : null;
  } catch { return null; }
}

const coreOf = (list) => list.filter(f => !Array.isArray(f[2]) || !f[2].length);

// Files from the list that are missing or have the wrong size.
// small-packs-v1: a row's 4th value is the size the file had in older versions, before it was made smaller without loss.
// Players who update keep those files. The packs of one skin refer to each other, so together (a skin or map) its own
// files are either all as before or all as now.
function missingFiles(resources, list, together = false) {
  const rows = list.map(([rel, size, names, original]) => {
    let st = null;
    try { st = fs.statSync(path.join(resources, ...rel.split("/"))); } catch {}
    const have = st?.isFile() ? st.size : -1;
    return { path: rel, size, now: have === size, before: have === (original ?? size), own: together && names?.length === 1 };
  });
  const before = rows.every(r => !r.own || r.before);
  return rows.filter(r => !r.now && !(r.before && (before || !r.own))).map(({ path, size }) => ({ path, size }));
}

async function fetchManifest(version, fetchImpl, signal) {
  const response = await fetchImpl(`${RELEASE_PREFIX}v${version}/openVaim-manifest.json`, { signal });
  if (!response.ok) throw Object.assign(new Error(`The game files for ${version} are not on GitHub yet (${response.status}).`), { kind: "not-published", status: response.status });
  return patch.parseManifest(JSON.parse(Buffer.from(await response.arrayBuffer()).toString("utf8")), version);
}

// Download every missing file. onProgress({ done, total, file }) in bytes of the download.
// parallel-download-v1: each range comes in pieces over several connections (patch-update.js downloadRanges).
async function download({ version, resources, missing, fetchImpl = globalThis.fetch, signal, onProgress = () => {}, connections }) {
  const manifest = await fetchManifest(version, fetchImpl, signal);
  const byPath = new Map(manifest.files.map(f => [f.path, f]));
  const entries = [];
  for (const m of missing) {
    const f = byPath.has(m.path) ? patch.smallest(byPath.get(m.path)) : null;
    if (!f || f.size !== m.size) throw new Error(`GitHub has no matching copy of ${m.path}. Please reinstall openVaim.`);
    entries.push(f);
  }
  const total = entries.reduce((n, f) => n + f.length, 0);
  let done = 0, last = 0;
  const report = (force) => { const t = Date.now(); if (force || t - last > 200) { last = t; onProgress({ done, total }); } };
  report(true);
  try {
    await patch.downloadRanges(patch.groupRanges(entries), {
      fetchImpl, signal, tries: RETRIES, stallMs: STALL_MS, connections,
      urlFor: (range) => `${RELEASE_PREFIX}${range.tag}/openVaim-pack-${range.part}.bin`,
      checkResponse: (response) => {
        if (response.status !== 206) throw Object.assign(new Error(`GitHub answered ${response.status} for a game file.`), { kind: "server", status: response.status });
      },
      errors: { tooLarge: "A game file download was too large.", cutOff: "A game file download was cut off." },
      onBytes: (n) => { done += n; report(n < 0); },
      write: async (range, body) => {
        for (const f of range.files) {
          const raw = body.subarray(f.offset - range.start, f.offset - range.start + f.length);
          // download-no-freeze-v1: unzip, check and write without blocking the window (patch-update.js).
          const data = await patch.unpackChecked(raw, f).catch(() => null);
          if (!data) throw Object.assign(new Error("A downloaded game file did not pass its check."), { kind: "damaged" });
          await patch.writeAtomic(path.join(resources, ...f.path.split("/")), data);
        }
      },
    });
  } finally { report(true); }
}

// game-files-window-v2 (17 Dec 2026, user: "looks like a virus"): logo + version, sizes, speed and time left,
// plain-language notices instead of raw errors, and a line on where the files come from and that they are checked.
function page({ version, icon }) {
  return `<!doctype html><html><head><meta charset="utf-8"><title>openVaim</title><style>
${fonts()}
*{box-sizing:border-box}
html,body{margin:0;height:100%;overflow:hidden;background:#0f1923;color:#ece8e1;font:500 15px Barlow,"Segoe UI",sans-serif;user-select:none;cursor:default}
body::before{content:"";position:absolute;inset:0;background:linear-gradient(115deg,transparent 58%,rgba(255,70,85,.9) 58% 58.8%,rgba(255,70,85,.18) 58.8% 60%,rgba(255,70,85,.07) 60%),linear-gradient(180deg,#1a2836,#0f1923 70%)}
main{position:relative;height:100%;display:flex;flex-direction:column;padding:22px 28px 22px}
header{display:flex;align-items:center;gap:11px;margin-bottom:20px}
header img{width:28px;height:28px}header b,h1,#pc,#et,button{font-family:"Big Shoulders Display",Impact,sans-serif;font-weight:900;text-transform:uppercase;line-height:.95}
header b{font-size:23px}header span{margin-left:auto;font-size:14px;color:#fff;background:#0f1923;padding:6px 14px;clip-path:polygon(8px 0,100% 0,calc(100% - 8px) 100%,0 100%)}
h1{margin:0 0 9px;font-size:46px}
p{margin:0;max-width:350px;color:rgba(236,232,225,.86);line-height:1.4}
.prog{margin-top:auto}
.top{display:flex;align-items:flex-end;justify-content:space-between;margin-bottom:9px}
#n{font-size:16px}#pc{font-size:54px;font-variant-numeric:tabular-nums}
.bar{height:18px;background:rgba(9,14,20,.8);overflow:hidden;position:relative;clip-path:polygon(7px 0,100% 0,calc(100% - 7px) 100%,0 100%)}
.bar i{position:absolute;left:0;top:0;bottom:0;width:0;background:repeating-linear-gradient(-62deg,rgba(255,255,255,.18) 0 6px,transparent 6px 14px),linear-gradient(180deg,#ff6873,#d92c3d);transition:width .3s ease}
.bar.paused i{background:linear-gradient(180deg,#c98232,#8a5118)}.bar.busy i{width:30%!important;animation:slide 1.2s ease-in-out infinite}
@keyframes slide{0%{left:-30%}100%{left:100%}}
.sub{display:flex;justify-content:space-between;margin-top:8px;font-size:15px;color:rgba(236,232,225,.86);font-variant-numeric:tabular-nums;min-height:18px}
.note{margin-top:14px;background:linear-gradient(180deg,#4a3318,#2b2015);box-shadow:inset 4px 0 0 #ffb65c;padding:12px 16px 12px 18px;clip-path:polygon(0 0,100% 0,100% calc(100% - 11px),calc(100% - 11px) 100%,0 100%)}
.note[hidden]{display:none}#et{display:block;font-size:23px;margin-bottom:5px}
#ed{line-height:1.35}.note small{display:block;margin-top:5px;font-size:12px;color:rgba(236,232,225,.62);overflow-wrap:anywhere}
body.is-error h1{font-size:32px}body.is-error main>p{display:none}body.is-error #pc{font-size:32px}
footer{margin-top:18px;display:flex;align-items:center;gap:8px}
.trust{display:flex;align-items:center;gap:8px;font-size:13px;color:rgba(236,232,225,.72);line-height:1.3;margin-right:auto;max-width:300px}
.trust svg{flex:none}
button{border:0;height:44px;padding:0 24px;white-space:nowrap;flex:none;font-size:22px;cursor:pointer;color:#fff;background:linear-gradient(180deg,#ff6873,#d92c3d);clip-path:polygon(0 0,100% 0,100% calc(100% - 10px),calc(100% - 10px) 100%,0 100%)}
button:hover{filter:brightness(1.14)}button:focus-visible{outline:2px solid #fff;outline-offset:-4px}button.alt{background:linear-gradient(180deg,#46607a,#26384a)}button[hidden]{display:none}
</style></head><body><main>
<header>${icon ? `<img src="${icon}" alt="">` : ""}<b>openVaim</b><span>Version ${version}</span></header>
<h1 id="t">Setting up openVaim</h1>
<p>Downloading agents, guns and sounds. This happens once. Maps and skins download when you pick them.</p>
<div class="prog"><div class="top"><span id="n">Checking installed files…</span><span id="pc"></span></div>
<div class="bar busy" id="bar"><i id="b"></i></div><div class="sub"><span id="z"></span><span id="s"></span></div></div>
<div class="note" id="e" hidden><b id="et"></b><div id="ed"></div><small id="ex"></small></div>
<footer><div class="trust"><svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="#3dd5b0" stroke-width="2"><path d="M12 2l8 3v6c0 5-3.4 9.4-8 11-4.6-1.6-8-6-8-11V5z"/><path d="M8.5 12l2.5 2.5 4.5-5"/></svg>
<span>From the official openVaim release on GitHub. Every file is checked before it is saved.</span></div>
<button id="a" hidden>Restart as admin</button><button id="r" hidden>Try again</button><button class="alt" id="q" title="Your progress is saved">Close</button></footer>
</main><script>
const $=id=>document.getElementById(id);
const size=n=>n>=1073741824?(n/1073741824).toFixed(2)+" GB":(n/1048576).toFixed(0)+" MB";
const left=s=>s<60?"less than a minute left":s<3600?"about "+Math.ceil(s/60)+" min left":"about "+(s/3600).toFixed(1)+" h left";
let sT=0,sB=0,speed=0,since=0,lastP=0;
function busy(text){$("bar").classList.remove("paused");$("bar").classList.add("busy");$("n").textContent=text;$("pc").textContent="";$("z").textContent="";$("s").textContent="";}
function clearNote(){document.body.classList.remove("is-error");$("e").hidden=true;$("r").hidden=true;$("a").hidden=true;}
window.gameFiles.onState(s=>{
 if(s.status==="checking"){clearNote();busy("Checking installed files…");}
 else if(s.status==="connecting"){clearNote();busy("Connecting to the download server…");}
 else if(s.status==="downloading"){
  clearNote();const t=Date.now();if(!since)since=t;
  if(!sT){sT=t;sB=s.done;}else if(t-sT>=1000){const v=(s.done-sB)/((t-sT)/1000);speed=speed?speed*.7+v*.3:v;sT=t;sB=s.done;}
  const p=s.total?Math.min(1,s.done/s.total):0;lastP=p;
  $("bar").classList.remove("busy","paused");$("b").style.width=(p*100).toFixed(1)+"%";$("pc").textContent=Math.floor(p*100)+"%";
  $("n").textContent=p>=1?"Finishing up…":"Downloading game files";
  $("z").textContent=size(s.done)+" of "+size(s.total);
  $("s").textContent=speed>0?(speed/1048576).toFixed(1)+" MB/s"+(t-since>3000&&p<1?", "+left((s.total-s.done)/speed):""):"";}
 else if(s.status==="error"){
  $("bar").classList.remove("busy");$("bar").classList.add("paused");$("b").style.width=(lastP*100).toFixed(1)+"%";$("n").textContent="Download paused";$("s").textContent="";speed=0;sT=0;since=0;
  document.body.classList.add("is-error");$("et").textContent=s.title;$("ed").textContent=s.body;$("ex").textContent=s.detail||"";$("ex").hidden=!s.detail;
  $("e").hidden=false;$("a").hidden=!s.admin;$("a").disabled=false;$("r").hidden=!!s.admin;}
});
$("a").onclick=()=>{$("a").disabled=true;window.gameFiles.admin();};
$("r").onclick=()=>window.gameFiles.retry();$("q").onclick=()=>window.gameFiles.quit();
</script></body></html>`;
}

// Plain-language notice for a failed download; detail keeps the technical reason for bug reports.
function explain(err, version) {
  const msg = String(err?.message || err);
  const code = err?.cause?.code || err?.code;
  if (err?.kind === "not-published") return { title: "Game files aren't available yet",
    body: `Version ${version} was just released and its files are still being uploaded. Please try again in a few minutes.`, detail: `v${version} manifest: HTTP ${err.status}` };
  // write-retry-v1: disk errors (no write permission, locked file, full disk) used to show as "Can't reach the
  // download server". Local file errors carry a path/syscall; network ones arrive as "fetch failed" + cause.
  if (err?.kind === "no-write" || (!err?.cause && (err?.path || err?.syscall) && ["EPERM", "EACCES"].includes(code))) return {
    title: "openVaim can't save files in its folder",
    body: "Windows blocked writing to the install folder (often Program Files). Press Restart as admin to download the files once; after that openVaim starts normally.",
    detail: [code, err?.path].filter(Boolean).join(" ") || msg, admin: true };
  if (!err?.cause && (err?.path || err?.syscall) && ["EBUSY", "ENOSPC"].includes(code)) return {
    title: code === "ENOSPC" ? "Your disk is full" : "A file is in use by another program",
    body: code === "ENOSPC" ? "Free some space, then press Try again. Everything downloaded so far is kept."
      : "Often an antivirus scan. Wait a moment, then press Try again. Everything downloaded so far is kept.",
    detail: [code, err?.path].filter(Boolean).join(" ") };
  if (msg === "fetch failed" || (code && !err?.syscall)) return { title: "Can't reach the download server",
    body: "Check your internet connection, then press Try again. Everything downloaded so far is kept.", detail: code || msg };
  if (err?.name === "AbortError" || /stalled/.test(msg)) return { title: "The download stopped responding",
    body: "Press Try again to continue. Everything downloaded so far is kept." };
  if (err?.kind === "damaged") return { title: "A file arrived damaged",
    body: "It was not saved. Press Try again to download it again." };
  if (err?.kind === "server") return { title: "The download server had a problem",
    body: "Please try again in a moment. Everything downloaded so far is kept.", detail: `HTTP ${err.status}` };
  if (/no matching copy|reinstall/i.test(msg)) return { title: "This install doesn't match the download",
    body: "Please download the latest openVaim setup and run it again.", detail: msg };
  return { title: "The download stopped", body: "Press Try again. Everything downloaded so far is kept.", detail: msg };
}

// vc-ui: the app's own fonts (the heavy display face and the text face), so the first window already looks like the game.
function fonts() {
  try { return (asarFs.readFileSync(path.join(__dirname, "vc-ui", "vc-fonts.css"), "utf8").match(/@font-face\{[^}]+\}/g) || [])
    .filter(f => /"Big Shoulders Display"[^}]{0,60}weight:900|"Barlow";/.test(f.slice(0, 140))).join("\n"); }
  catch { return ""; }
}

function iconData() {
  try { return "data:image/x-icon;base64," + asarFs.readFileSync(path.join(__dirname, "build", "icon.ico")).toString("base64"); }
  catch { return ""; }
}

// Installed game only: resolves { close } once every listed file is present (the caller closes the window after
// its own window is up, so "all windows closed" never quits the app in between); quits if the player closes it.
function ensure({ app, BrowserWindow, ipcMain, resources = process.resourcesPath, fetchImpl = globalThis.fetch }) {
  const all = readList(path.join(__dirname, "content-list.json"));
  const none = { close() {} };
  // A build made on this PC keeps the files it has, whatever their size.
  if (fs.existsSync(path.join(resources, "local-build"))) return Promise.resolve(none);
  if (!all) return Promise.resolve(none); // a build without the list carries its files itself
  const list = coreOf(all);
  // Leftovers of a download cut off mid-write.
  for (const root of CONTENT_ROOTS) removeParts(path.join(resources, ...root.split("/")));
  let missing = missingFiles(resources, list);
  if (!missing.length) return Promise.resolve(none);
  return new Promise((resolve) => {
    let finished = false, controller = null;
    const version = app.getVersion();
    const win = new BrowserWindow({ width: 640, height: 430, useContentSize: true, resizable: false, maximizable: false,
      fullscreenable: false, minimizable: true, title: "openVaim setup", backgroundColor: "#0f1923", autoHideMenuBar: true,
      show: false, icon: path.join(__dirname, "build", "icon.ico"),
      webPreferences: { preload: path.join(__dirname, "game-files-preload.js"), sandbox: true, contextIsolation: true } });
    const send = (state) => { if (!win.isDestroyed()) win.webContents.send("game-files:state", state); };
    const run = async () => {
      controller = new AbortController();
      send({ status: "checking" });
      missing = missingFiles(resources, list);
      try {
        if (missing.length) canWrite(resources);
        if (missing.length) send({ status: "connecting" });
        if (missing.length) await download({ version, resources, missing, fetchImpl, signal: controller.signal,
          onProgress: ({ done, total }) => send({ status: "downloading", done, total }) });
        missing = missingFiles(resources, list);
        if (missing.length) throw new Error(`${missing.length} game files are still missing. Please try again.`);
        finished = true;
        resolve({ close() { if (!win.isDestroyed()) win.close(); } });
      } catch (err) {
        if (win.isDestroyed()) return;
        send({ status: "error", ...explain(err, version) });
      } finally { controller = null; }
    };
    const onRetry = (event) => { if (event.sender === win.webContents && !controller) run(); };
    const onQuit = (event) => { if (event.sender === win.webContents) win.close(); };
    // admin-restart-v1 (18 Dec 2026): players fixed the EPERM download by running as admin; do it for them.
    // The single-instance lock is released first so the elevated copy can start; if UAC is declined the window stays.
    const onAdmin = (event) => {
      if (event.sender !== win.webContents || controller) return;
      const quote = (s) => "'" + String(s).replace(/'/g, "''") + "'";
      const args = process.argv.slice(1).filter(a => a && !a.startsWith("--inspect"));
      const ps = `Start-Process -FilePath ${quote(process.execPath)} -Verb RunAs` +
        (args.length ? ` -ArgumentList @(${args.map(a => quote('"' + a + '"')).join(",")})` : "");
      app.releaseSingleInstanceLock();
      require("node:child_process").execFile("powershell.exe", ["-NoProfile", "-NonInteractive", "-Command", ps],
        { windowsHide: true }, (err) => {
          if (!err) { win.destroy(); app.quit(); return; }
          app.requestSingleInstanceLock();
          send({ status: "error", title: "Admin restart was cancelled", admin: true,
            body: "openVaim needs permission once to save its game files in this folder. Press Restart as admin and choose Yes." });
        });
    };
    ipcMain.on("game-files:retry", onRetry);
    ipcMain.on("game-files:quit", onQuit);
    ipcMain.on("game-files:admin", onAdmin);
    win.on("closed", () => {
      ipcMain.off("game-files:retry", onRetry); ipcMain.off("game-files:quit", onQuit); ipcMain.off("game-files:admin", onAdmin);
      if (!finished) { controller?.abort(); app.quit(); }
    });
    win.once("ready-to-show", () => win.show());
    win.webContents.once("did-finish-load", run);
    win.loadURL("data:text/html;charset=utf-8," + encodeURIComponent(page({ version, icon: iconData() })));
  });
}

// write-retry-v1: fail fast with a clear notice when the install folder is read-only (e.g. installed under
// Program Files), instead of after connecting.
function canWrite(resources) {
  const dir = path.join(resources, "site");
  const probe = path.join(dir, `.write-test-${process.pid}.part`);
  try { fs.mkdirSync(dir, { recursive: true }); fs.writeFileSync(probe, "ok"); fs.unlinkSync(probe); }
  catch (err) {
    if (["EPERM", "EACCES", "EROFS"].includes(err?.code)) throw Object.assign(new Error(err.message), { kind: "no-write", code: err.code, path: resources });
    throw err;
  }
}

function removeParts(dir) {
  let entries;
  try { entries = fs.readdirSync(dir, { withFileTypes: true }); } catch { return; }
  for (const e of entries) {
    const full = path.join(dir, e.name);
    if (e.isDirectory()) removeParts(full);
    else if (e.name.endsWith(".part")) { try { fs.unlinkSync(full); } catch {} }
  }
}

module.exports = { CONTENT_ROOTS, ensure, download, missingFiles, readList, coreOf, page, explain };
