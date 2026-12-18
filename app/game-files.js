// game-files-v1 (17 Dec 2026): the setup no longer carries the big game files (map models, web skin files and
// the native engine's packs, ~14 GB on disk). On start the installed game checks them against content-list.json
// (made at build time by scripts/content-list.mjs) and downloads what is missing from this version's GitHub
// release, using the same openVaim-manifest.json + openVaim-pack-N.bin files as the in-app patch updater.
// Each file is checked (sha256) and written to "<file>.part" first, so a cut-off download never leaves a broken
// file behind, and files that finished stay finished: the next start only fetches the rest.
const fs = (() => { try { return require("original-fs"); } catch { return require("node:fs"); } })();
const path = require("node:path");
const crypto = require("node:crypto");
const zlib = require("node:zlib");
const asarFs = require("node:fs"); // content-list.json sits inside app.asar
const patch = require("./patch-update");

// Folders under resources/ that the setup leaves out (the build filters and content-list.mjs use the same list).
const CONTENT_ROOTS = ["site/aim-maps", "site/aim-viewmodel", "native/assets-local"];
const RELEASE_PREFIX = require("./update-release-source.cjs").releaseSource().assets;
const RETRIES = 4;
const STALL_MS = 60 * 1000;

function readList(file) {
  try {
    const data = JSON.parse(asarFs.readFileSync(file, "utf8"));
    return Array.isArray(data.files) ? data.files.filter(f => Array.isArray(f) && patch.safeRelative(f[0]) && Number.isSafeInteger(f[1])) : null;
  } catch { return null; }
}

// Files from the list that are missing or have the wrong size.
function missingFiles(resources, list) {
  const missing = [];
  for (const [rel, size] of list) {
    let st = null;
    try { st = fs.statSync(path.join(resources, ...rel.split("/"))); } catch {}
    if (!st || !st.isFile() || st.size !== size) missing.push({ path: rel, size });
  }
  return missing;
}

function stallGuard(ms) {
  const ctrl = new AbortController(); let timer = null;
  const kick = () => { clearTimeout(timer); timer = setTimeout(() => ctrl.abort(new Error("stalled")), ms); timer.unref?.(); };
  kick();
  return { signal: ctrl.signal, kick, stop: () => clearTimeout(timer) };
}

async function fetchManifest(version, fetchImpl, signal) {
  const response = await fetchImpl(`${RELEASE_PREFIX}v${version}/openVaim-manifest.json`, { signal });
  if (!response.ok) throw Object.assign(new Error(`The game files for ${version} are not on GitHub yet (${response.status}).`), { kind: "not-published", status: response.status });
  return patch.parseManifest(JSON.parse(Buffer.from(await response.arrayBuffer()).toString("utf8")), version);
}

// parallel-download-v1 (18 Dec 2026, "0.2 MB/s, about 3.4 h left"): GitHub's release CDN caps each connection
// (~0.1-0.2 MB/s on some routes) while the line itself does 4+ MB/s, and one request at a time also left a single
// 373 MB map pack on one connection. Ranges are now fetched as PIECE-sized requests, CONNECTIONS at once, with
// up to RANGES_AT_ONCE ranges in memory. Each piece is retried on its own; a range is still unpacked, checked
// and written only once all of its bytes are in.
const CONNECTIONS = 8;
const PIECE = 4 * 1024 * 1024;
const RANGES_AT_ONCE = 3;

// Run at most n of the given async jobs at a time.
function limiter(n) {
  let active = 0; const queue = [];
  const next = () => {
    if (active >= n || !queue.length) return;
    active++;
    const { job, resolve, reject } = queue.shift();
    Promise.resolve().then(job).then(resolve, reject).finally(() => { active--; next(); });
  };
  return (job) => new Promise((resolve, reject) => { queue.push({ job, resolve, reject }); next(); });
}

// One ranged request. Resolves with exactly end - start bytes.
async function fetchPiece(url, start, end, { fetchImpl, signal, onBytes }) {
  const guard = stallGuard(STALL_MS);
  try {
    const want = end - start;
    const response = await fetchImpl(url, { headers: { Range: `bytes=${start}-${end - 1}` }, signal: signal ? AbortSignal.any([signal, guard.signal]) : guard.signal });
    if (response.status !== 206) throw Object.assign(new Error(`GitHub answered ${response.status} for a game file.`), { kind: "server", status: response.status });
    const chunks = []; let size = 0;
    for await (const chunk of response.body) {
      guard.kick(); size += chunk.length;
      if (size > want) throw new Error("A game file download was too large.");
      chunks.push(chunk); onBytes(chunk.length);
    }
    if (size !== want) throw new Error("A game file download was cut off.");
    return Buffer.concat(chunks, size);
  } finally { guard.stop(); }
}

// A piece, tried up to RETRIES times. Bytes of a failed try are taken back out of the progress.
async function fetchPieceRetried(url, start, end, { fetchImpl, signal, onBytes }) {
  for (let tries = 1; ; tries++) {
    signal?.throwIfAborted();
    let got = 0;
    try {
      return await fetchPiece(url, start, end, { fetchImpl, signal, onBytes: (n) => { got += n; onBytes(n); } });
    } catch (err) {
      onBytes(-got);
      if (signal?.aborted || tries >= RETRIES) throw err;
      await new Promise(r => setTimeout(r, 1500 * tries));
    }
  }
}

// Download one grouped range (in parallel pieces) and write its files.
async function fetchRange(range, resources, { fetchImpl, signal, onBytes, slot }) {
  if (range.end === range.start) { for (const f of range.files) await patch.writeAtomic(path.join(resources, ...f.path.split("/")), Buffer.alloc(0)); return; }
  const url = `${RELEASE_PREFIX}${range.tag}/openVaim-pack-${range.part}.bin`;
  const pieces = [];
  for (let a = range.start; a < range.end; a += PIECE) pieces.push([a, Math.min(range.end, a + PIECE)]);
  const body = Buffer.concat(await Promise.all(pieces.map(([a, b]) =>
    slot(() => fetchPieceRetried(url, a, b, { fetchImpl, signal, onBytes })))), range.end - range.start);
  for (const f of range.files) {
    const raw = body.subarray(f.offset - range.start, f.offset - range.start + f.length);
    // download-no-freeze-v1: unzip, check and write without blocking the window (patch-update.js).
    const data = await patch.unpackChecked(raw, f).catch(() => null);
    if (!data) throw Object.assign(new Error("A downloaded game file did not pass its check."), { kind: "damaged" });
    await patch.writeAtomic(path.join(resources, ...f.path.split("/")), data);
  }
}

// Download every missing file. onProgress({ done, total, file }) in bytes of the download.
async function download({ version, resources, missing, fetchImpl = globalThis.fetch, signal, onProgress = () => {} }) {
  const manifest = await fetchManifest(version, fetchImpl, signal);
  const byPath = new Map(manifest.files.map(f => [f.path, f]));
  const entries = [];
  for (const m of missing) {
    const f = byPath.get(m.path);
    if (!f || f.size !== m.size) throw new Error(`GitHub has no matching copy of ${m.path}. Please reinstall openVaim.`);
    entries.push(f);
  }
  const total = entries.reduce((n, f) => n + f.length, 0);
  let done = 0, last = 0;
  const report = (force) => { const t = Date.now(); if (force || t - last > 200) { last = t; onProgress({ done, total }); } };
  report(true);
  // The first range that fails for good stops the others, so a broken run ends promptly with that range's error.
  const stop = new AbortController();
  const inner = signal ? AbortSignal.any([signal, stop.signal]) : stop.signal;
  const slot = limiter(CONNECTIONS);
  const queue = patch.groupRanges(entries);
  let failure = null;
  const worker = async () => {
    while (queue.length && !failure) {
      const range = queue.shift();
      try {
        await fetchRange(range, resources, { fetchImpl, signal: inner, slot, onBytes: (n) => { done += n; report(n < 0); } });
      } catch (err) {
        if (!failure) { failure = signal?.aborted ? (signal.reason ?? err) : err; stop.abort(err); }
      }
    }
  };
  await Promise.all(Array.from({ length: RANGES_AT_ONCE }, worker));
  if (failure) { report(true); throw failure; }
  report(true);
}

// game-files-window-v2 (17 Dec 2026, user: "looks like a virus"): logo + version, sizes, speed and time left,
// plain-language notices instead of raw errors, and a line on where the files come from and that they are checked.
function page({ version, icon }) {
  return `<!doctype html><html><head><meta charset="utf-8"><title>openVaim</title><style>
*{box-sizing:border-box}
html,body{margin:0;height:100%;overflow:hidden;background:#0f1923;color:#ece8e1;font:14px "Segoe UI Variable Text","Segoe UI",sans-serif;user-select:none;cursor:default}
main{height:100%;display:flex;flex-direction:column;padding:22px 26px 20px}
header{display:flex;align-items:center;gap:10px;margin-bottom:18px}
header img{width:26px;height:26px}header b{font-size:15px;font-weight:600;letter-spacing:.02em}
header span{margin-left:auto;font-size:12px;color:#8b97a3;border:1px solid #2a3642;border-radius:10px;padding:2px 9px}
h1{margin:0 0 6px;font-size:19px;font-weight:600}
p{margin:0;color:#aab3bc;line-height:1.45;font-size:13px}
.prog{margin-top:20px}
.top{display:flex;align-items:baseline;justify-content:space-between;margin-bottom:8px}
#n{color:#ece8e1;font-size:13px}#pc{font-size:20px;font-weight:600;font-variant-numeric:tabular-nums}
.bar{height:6px;background:#22303c;border-radius:3px;overflow:hidden;position:relative}
.bar i{position:absolute;left:0;top:0;bottom:0;width:0;background:#ff4655;border-radius:3px;transition:width .3s ease}
.bar.paused i{background:#5c6670}.bar.busy i{width:30%!important;animation:slide 1.2s ease-in-out infinite}
@keyframes slide{0%{left:-30%}100%{left:100%}}
.sub{display:flex;justify-content:space-between;margin-top:8px;font-size:12px;color:#8b97a3;font-variant-numeric:tabular-nums;min-height:16px}
.note{margin-top:16px;background:#17232e;border:1px solid #263440;border-left:3px solid #f0b232;border-radius:4px;padding:10px 12px}
.note[hidden]{display:none}.note b{display:block;font-size:13px;font-weight:600;margin-bottom:3px}
.note div{font-size:12.5px;color:#aab3bc;line-height:1.4}.note small{display:block;margin-top:5px;font:11px Consolas,monospace;color:#6c7884;overflow-wrap:anywhere}
footer{margin-top:auto;display:flex;align-items:center;gap:10px}
.trust{display:flex;align-items:center;gap:6px;font-size:11.5px;color:#7d8995;line-height:1.3;margin-right:auto;max-width:300px}
.trust svg{flex:none}
button{border:0;padding:8px 18px;white-space:nowrap;flex:none;font:inherit;font-size:13px;font-weight:600;cursor:pointer;border-radius:3px;color:#fff;background:#ff4655}
button:hover{filter:brightness(1.08)}button.alt{background:#24313d;color:#d6dbe0}button[hidden]{display:none}
</style></head><body><main>
<header>${icon ? `<img src="${icon}" alt="">` : ""}<b>openVaim</b><span>Version ${version}</span></header>
<h1 id="t">Setting up openVaim</h1>
<p>Downloading maps, agents and skins. This happens once; later updates only download what changed.</p>
<div class="prog"><div class="top"><span id="n">Checking installed files…</span><span id="pc"></span></div>
<div class="bar busy" id="bar"><i id="b"></i></div><div class="sub"><span id="z"></span><span id="s"></span></div></div>
<div class="note" id="e" hidden><b id="et"></b><div id="ed"></div><small id="ex"></small></div>
<footer><div class="trust"><svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="#7d8995" stroke-width="2"><path d="M12 2l8 3v6c0 5-3.4 9.4-8 11-4.6-1.6-8-6-8-11V5z"/><path d="M8.5 12l2.5 2.5 4.5-5"/></svg>
<span>From the official openVaim release on GitHub. Every file is checked before it is saved.</span></div>
<button id="a" hidden>Restart as admin</button><button id="r" hidden>Try again</button><button class="alt" id="q" title="Your progress is saved">Close</button></footer>
</main><script>
const $=id=>document.getElementById(id);
const size=n=>n>=1073741824?(n/1073741824).toFixed(2)+" GB":(n/1048576).toFixed(0)+" MB";
const left=s=>s<60?"less than a minute left":s<3600?"about "+Math.ceil(s/60)+" min left":"about "+(s/3600).toFixed(1)+" h left";
let sT=0,sB=0,speed=0,since=0,lastP=0;
function busy(text){$("bar").classList.remove("paused");$("bar").classList.add("busy");$("n").textContent=text;$("pc").textContent="";$("z").textContent="";$("s").textContent="";}
function clearNote(){$("e").hidden=true;$("r").hidden=true;$("a").hidden=true;}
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
  $("s").textContent=speed>0?(speed/1048576).toFixed(1)+" MB/s"+(t-since>3000&&p<1?" · "+left((s.total-s.done)/speed):""):"";}
 else if(s.status==="error"){
  $("bar").classList.remove("busy");$("bar").classList.add("paused");$("b").style.width=(lastP*100).toFixed(1)+"%";$("n").textContent="Download paused";$("s").textContent="";speed=0;sT=0;since=0;
  $("et").textContent=s.title;$("ed").textContent=s.body;$("ex").textContent=s.detail||"";$("ex").hidden=!s.detail;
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
    body: code === "ENOSPC" ? "The game files need about 15 GB free. Free some space, then press Try again."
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

function iconData() {
  try { return "data:image/x-icon;base64," + asarFs.readFileSync(path.join(__dirname, "build", "icon.ico")).toString("base64"); }
  catch { return ""; }
}

// Installed game only: resolves { close } once every listed file is present (the caller closes the window after
// its own window is up, so "all windows closed" never quits the app in between); quits if the player closes it.
function ensure({ app, BrowserWindow, ipcMain, resources = process.resourcesPath, fetchImpl = globalThis.fetch }) {
  const list = readList(path.join(__dirname, "content-list.json"));
  const none = { close() {} };
  if (!list) return Promise.resolve(none); // a build without the list carries its files itself
  // Leftovers of a download cut off mid-write.
  for (const root of CONTENT_ROOTS) removeParts(path.join(resources, ...root.split("/")));
  let missing = missingFiles(resources, list);
  if (!missing.length) return Promise.resolve(none);
  return new Promise((resolve) => {
    let finished = false, controller = null;
    const version = app.getVersion();
    const win = new BrowserWindow({ width: 560, height: 390, useContentSize: true, resizable: false, maximizable: false,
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

module.exports = { CONTENT_ROOTS, ensure, download, missingFiles, readList, page, explain };
