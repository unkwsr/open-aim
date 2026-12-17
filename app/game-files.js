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
  if (!response.ok) throw new Error(`The game files for ${version} are not on GitHub yet (${response.status}).`);
  return patch.parseManifest(JSON.parse(Buffer.from(await response.arrayBuffer()).toString("utf8")), version);
}

// Download one grouped range and write its files. Retried by the caller.
async function fetchRange(range, resources, { fetchImpl, signal, onBytes }) {
  const url = `${RELEASE_PREFIX}${range.tag}/openVaim-pack-${range.part}.bin`;
  const want = range.end - range.start;
  const guard = stallGuard(STALL_MS);
  try {
    const response = await fetchImpl(url, { headers: { Range: `bytes=${range.start}-${range.end - 1}` }, signal: signal ? AbortSignal.any([signal, guard.signal]) : guard.signal });
    if (response.status !== 206) throw new Error(`GitHub answered ${response.status} for a game file.`);
    const chunks = []; let size = 0;
    for await (const chunk of response.body) {
      guard.kick(); size += chunk.length;
      if (size > want) throw new Error("A game file download was too large.");
      chunks.push(chunk); onBytes(chunk.length);
    }
    if (size !== want) throw new Error("A game file download was cut off.");
    const body = Buffer.concat(chunks);
    for (const f of range.files) {
      const raw = body.subarray(f.offset - range.start, f.offset - range.start + f.length);
      const data = f.gz ? zlib.gunzipSync(raw, { maxOutputLength: f.size + 1 }) : raw;
      if (data.length !== f.size || crypto.createHash("sha256").update(data).digest("hex") !== f.sha256) {
        throw new Error("A downloaded game file did not pass its check.");
      }
      const target = path.join(resources, ...f.path.split("/"));
      fs.mkdirSync(path.dirname(target), { recursive: true });
      fs.writeFileSync(target + ".part", data);
      fs.renameSync(target + ".part", target);
    }
  } finally { guard.stop(); }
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
  for (const range of patch.groupRanges(entries)) {
    let tries = 0;
    for (;;) {
      signal?.throwIfAborted();
      let got = 0;
      try {
        await fetchRange(range, resources, { fetchImpl, signal, onBytes: (n) => { got += n; done += n; report(); } });
        break;
      } catch (err) {
        done -= got; report(true);
        if (signal?.aborted || ++tries >= RETRIES) throw err;
        await new Promise(r => setTimeout(r, 1500 * tries));
      }
    }
  }
  report(true);
}

const PAGE = `<!doctype html><html><head><meta charset="utf-8"><title>openVaim</title><style>
html,body{margin:0;height:100%;overflow:hidden;background:#0f1923;color:#ece8e1;font:14px "Segoe UI",sans-serif;user-select:none}
main{padding:24px 28px;display:flex;flex-direction:column;gap:12px;height:100%;box-sizing:border-box}
h1{margin:0;font-size:20px;font-weight:600;letter-spacing:.02em}p{margin:0;color:#b8b4ad;line-height:1.45}
.bar{flex:none;height:8px;background:#26313c;border-radius:4px;overflow:hidden}.bar i{display:block;height:100%;width:0;background:#ff4655;transition:width .2s}
.row{flex:none;display:flex;justify-content:space-between;color:#b8b4ad;font-variant-numeric:tabular-nums}
.err{color:#ff8a8a;min-height:2.8em;font-size:13px;line-height:1.35;overflow-wrap:anywhere}.btns{margin-top:auto;display:flex;gap:10px;justify-content:flex-end}
button{background:#ff4655;color:#fff;border:0;padding:9px 18px;font:inherit;font-weight:600;cursor:pointer;border-radius:2px}
button.alt{background:#26313c}button[hidden]{display:none}</style></head><body><main>
<h1 id="t">Downloading game files</h1><p id="d">openVaim downloads its maps and skins once, after installing or updating. You can close this window; the download continues from where it stopped next time.</p>
<div class="bar"><i id="b"></i></div><div class="row"><span id="n">Checking files...</span><span id="s"></span></div>
<div class="err" id="e"></div><div class="btns"><button id="r" hidden>Try again</button><button class="alt" id="q">Close</button></div>
</main><script>
const $=id=>document.getElementById(id),gb=n=>(n/1073741824).toFixed(2)+" GB";let lastT=0,lastB=0,speed=0;
window.gameFiles.onState(s=>{
 if(s.status==="downloading"){const p=s.total?s.done/s.total:0;$("b").style.width=(p*100).toFixed(1)+"%";$("n").textContent=gb(s.done)+" of "+gb(s.total);
  const t=Date.now();if(t-lastT>1000){if(lastT)speed=(s.done-lastB)/((t-lastT)/1000);lastT=t;lastB=s.done;}
  $("s").textContent=speed>0?(speed/1048576).toFixed(1)+" MB/s":"";$("e").textContent="";$("r").hidden=true;}
 else if(s.status==="checking"){$("n").textContent="Checking files...";$("e").textContent="";$("r").hidden=true;}
 else if(s.status==="error"){$("e").textContent=s.message;$("n").textContent="Download stopped";$("r").hidden=false;$("s").textContent="";speed=0;lastT=0;}
});
$("r").onclick=()=>window.gameFiles.retry();$("q").onclick=()=>window.gameFiles.quit();
</script></body></html>`;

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
    const win = new BrowserWindow({ width: 560, height: 360, resizable: false, maximizable: false, fullscreenable: false,
      title: "openVaim", backgroundColor: "#0f1923", autoHideMenuBar: true, show: false,
      webPreferences: { preload: path.join(__dirname, "game-files-preload.js"), sandbox: true, contextIsolation: true } });
    const send = (state) => { if (!win.isDestroyed()) win.webContents.send("game-files:state", state); };
    const run = async () => {
      controller = new AbortController();
      send({ status: "checking" });
      missing = missingFiles(resources, list);
      try {
        if (missing.length) await download({ version: app.getVersion(), resources, missing, fetchImpl, signal: controller.signal,
          onProgress: ({ done, total }) => send({ status: "downloading", done, total }) });
        missing = missingFiles(resources, list);
        if (missing.length) throw new Error(`${missing.length} game files are still missing. Please try again.`);
        finished = true;
        resolve({ close() { if (!win.isDestroyed()) win.close(); } });
      } catch (err) {
        if (win.isDestroyed()) return;
        const msg = err?.message === "fetch failed" || err?.cause?.code ? "Could not reach GitHub. Check your connection and press Try again."
          : err?.name === "AbortError" || /stalled/.test(String(err?.message || err)) ? "The download stopped receiving data. Press Try again; finished files are kept."
            : String(err?.message || err);
        send({ status: "error", message: msg });
      } finally { controller = null; }
    };
    const onRetry = (event) => { if (event.sender === win.webContents && !controller) run(); };
    const onQuit = (event) => { if (event.sender === win.webContents) win.close(); };
    ipcMain.on("game-files:retry", onRetry);
    ipcMain.on("game-files:quit", onQuit);
    win.on("closed", () => {
      ipcMain.off("game-files:retry", onRetry); ipcMain.off("game-files:quit", onQuit);
      if (!finished) { controller?.abort(); app.quit(); }
    });
    win.once("ready-to-show", () => win.show());
    win.webContents.once("did-finish-load", run);
    win.loadURL("data:text/html;charset=utf-8," + encodeURIComponent(PAGE));
  });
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

module.exports = { CONTENT_ROOTS, ensure, download, missingFiles, readList };
