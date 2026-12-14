// GitHub releases only. No renderer-supplied URLs, commands or install paths.
const fs = require("node:fs");
const path = require("node:path");
const crypto = require("node:crypto");
const { spawn } = require("node:child_process");
const patch = require("./patch-update.js");

const { releaseSource } = require("./update-release-source.cjs");
const MAX_INSTALLER = 2 * 1024 * 1024 * 1024;
const MANIFEST_NAME = "openVaim-manifest.json"; // patch-updater-v1 (scripts/build-update-pack.mjs)
const INSTALLER_NAMES = ["openVaim-Setup.exe", "AimTrainer-Setup.exe"];
const APP_EXE_NAMES = ["openvaim.exe", "aimtrainer.exe"]; // either marks an existing install folder

function version(value) {
  const m = /^v?(\d+)\.(\d+)\.(\d+)$/.exec(String(value));
  return m && m.slice(1).map(Number);
}
function newer(candidate, current) {
  const a = version(candidate), b = version(current);
  if (!a || !b) return false;
  for (let i = 0; i < 3; i++) if (a[i] !== b[i]) return a[i] > b[i];
  return false;
}
function parseRelease(data, current, source = releaseSource(), platform = "win32", linuxFormat = "appimage") {
  if (data.draft || data.prerelease || !newer(data.tag_name, current)) return null;
  // openVaim rename (12 Nov 2026): new releases ship openVaim-Setup.exe; AimTrainer-Setup.exe is still accepted
  // (1.3.0's updater only knows that name, so the first openVaim release uploads both).
  const uploaded = name => data.assets?.find(a => a.name === name && a.state === "uploaded");
  const version = data.tag_name.replace(/^v/, "");
  const linuxName = linuxFormat === "appimage" ? `openVaim-${version}.AppImage` : `openVaim-${version}.deb`;
  const asset = platform === "linux"
    ? uploaded(linuxName)
    : uploaded(INSTALLER_NAMES[0]) || uploaded(INSTALLER_NAMES[1]);
  const prefix = source.assets;
  if (!asset || !asset.browser_download_url?.startsWith(prefix) ||
      !Number.isSafeInteger(asset.size) || asset.size <= 0 || asset.size > MAX_INSTALLER ||
      !/^sha256:[a-f0-9]{64}$/i.test(asset.digest || "")) {
    throw new Error(platform === "linux"
      ? `This release has no verified Linux ${linuxFormat === "appimage" ? "AppImage" : "Debian package"} yet.`
      : "This release has no verified Windows installer yet. Try again later or download it from GitHub.");
  }
  // patch-updater-v1: optional; without it (or if it cannot be used) the full installer is downloaded.
  const m = uploaded(MANIFEST_NAME);
  const manifest = m && m.browser_download_url?.startsWith(prefix) && Number.isSafeInteger(m.size) && m.size > 0 &&
    m.size <= 64 * 1024 * 1024 && /^sha256:[a-f0-9]{64}$/i.test(m.digest || "")
    ? { url: m.browser_download_url, size: m.size, sha256: m.digest.slice(7).toLowerCase() } : null;
  return { version, url: asset.browser_download_url, assetName: asset.name,
    kind: platform === "linux" ? linuxFormat : "windows", size: asset.size,
    sha256: asset.digest.slice(7).toLowerCase(), manifest: platform === "linux" ? null : manifest,
    name: typeof data.name === "string" && data.name.trim() ? data.name.trim() : data.tag_name,
    notes: typeof data.body === "string" ? data.body.slice(0, 8000) : "" };
}

function createUpdater(options) {
  const { currentVersion, userData, installDirectory, supported, platform = "win32", linuxFormat = "appimage", notify = () => {},
    fetchImpl = globalThis.fetch, now = Date.now, launch = launchInstaller, quit = () => {}, restart = quit,
    electronVersion = null, launchPatch = launchPatchHelper, repository } = options;
  const source = releaseSource(repository);
  const prefFile = path.join(userData, "release-updates.json");
  const cache = path.join(userData, "update-downloads");
  // Only our stale download folders are removed; a newly launched installer
  // may still have its file open while it starts the updated app.
  try {
    for (const entry of fs.readdirSync(cache, { withFileTypes: true })) {
      const folder = path.join(cache, entry.name);
      if (entry.isDirectory() && entry.name.startsWith("installer-") &&
          now() - fs.statSync(folder).mtimeMs > 24 * 60 * 60 * 1000) fs.rmSync(folder, { recursive: true, force: true });
    }
  } catch {}
  let prefs = {};
  try { const saved = JSON.parse(fs.readFileSync(prefFile, "utf8")); if (saved && typeof saved === "object" && !Array.isArray(saved)) prefs = saved; } catch {}
  // update-badge-v1: pendingVersion = a newer release the player has not installed. It stays set after "Cancel"
  // (and app restarts, via prefs) so the lobby's Updates button keeps its "!". Cleared by a check that finds
  // nothing newer, or once that version is installed.
  // update-prompt-v1: no "Remind me in 7 days" / "Skip this version" any more; old snoozeUntil / ignoredVersion
  // prefs are ignored, so every launch asks again ("Update now" / "Cancel").
  const savedPending = typeof prefs.pendingVersion === "string" && newer(prefs.pendingVersion, currentVersion)
    ? prefs.pendingVersion : null;
  // patch-updater-v1: what the helper reported after the last quick update (it restarts the game either way).
  let lastResult = null;
  try {
    const resultFile = path.join(userData, "update-result.json");
    lastResult = JSON.parse(fs.readFileSync(resultFile, "utf8")); fs.rmSync(resultFile, { force: true });
  } catch {}
  if (supported && installDirectory) patch.cleanStaging(installDirectory, now());
  let state = { status: "idle", currentVersion, directory: installDirectory, supported, platform,
    release: null, progress: 0, error: "", pendingVersion: savedPending, updateKind: null, downloadBytes: 0 };
  if (lastResult && lastResult.ok === false) {
    // Do not try the quick path again for that version: the next "Update" uses the full installer.
    prefs.patchFailedVersion = lastResult.version;
    try { save({ patchFailedVersion: lastResult.version }); } catch {}
    state.error = "The quick update could not finish, so nothing was changed. Update again to use the full installer.";
  }
  let release = null, checking = null, controller = null, installing = false;
  const snapshot = () => ({ ...state, release: state.release && { ...state.release } });
  function update(values) { Object.assign(state, values); notify(snapshot()); return snapshot(); }
  function save(values) {
    const next = { ...prefs, ...values };
    fs.mkdirSync(userData, { recursive: true });
    fs.writeFileSync(prefFile + ".tmp", JSON.stringify(next, null, 2));
    fs.renameSync(prefFile + ".tmp", prefFile); prefs = next;
  }
  function rememberPending(version) {
    state.pendingVersion = version;
    if ((prefs.pendingVersion || null) === version) return;
    try { save({ pendingVersion: version }); } catch {} // the badge is a reminder; never fail a check over it
  }
  async function check() {
    if (controller || installing) return snapshot();
    if (checking) return checking;
    checking = (async () => {
      update({ status: "checking", error: "" });
      try {
        const response = await fetchImpl(source.api, { headers: { Accept: "application/vnd.github+json", "User-Agent": "openVaim" }, signal: AbortSignal.timeout(15000) });
        if (response.status === 404) release = null;
        else {
          if (!response.ok) throw new Error(response.status === 403 || response.status === 429
            ? "GitHub is limiting update checks. Please try again later." : "Could not check GitHub for updates.");
          // Bound the API response as well as the installer download.
          const chunks = []; let size = 0;
          for await (const chunk of response.body) {
            size += chunk.length;
            if (size > 1024 * 1024) throw new Error("The release response is too large.");
            chunks.push(chunk);
          }
          release = parseRelease(JSON.parse(Buffer.concat(chunks).toString("utf8")), currentVersion, source, platform, linuxFormat);
        }
        rememberPending(release ? release.version : null);
        return update({ status: release ? "available" : "latest", release: release ? { version: release.version, name: release.name, notes: release.notes } : null });
      } catch (error) {
        release = null;
        return update({ status: "error", release: null, error: error.message === "fetch failed" ? "Could not reach GitHub. Check your connection and try again." : error.message || "Could not check for updates." });
      }
    })();
    try { return await checking; } finally { checking = null; }
  }
  function selectDirectory(directory) {
    if (controller || installing) throw new Error("Wait for the current update to finish.");
    validateDirectory(directory);
    return update({ directory });
  }
  async function install() {
    if (!supported) throw new Error(platform === "linux"
      ? "In-app installation is available in installed Linux AppImage/Debian builds."
      : "In-app installation is available in the installed Windows app. Portable and development builds can download releases from GitHub.");
    if (!release || state.status !== "available" || controller || installing) throw new Error("Check for an update before installing.");
    if (platform === "win32") validateDirectory(state.directory);
    if (!/^[\w.-]+$/.test(release.assetName || "")) throw new Error("The release asset name is invalid.");
    if (platform === "win32" && release.manifest && electronVersion && prefs.patchFailedVersion !== release.version &&
        installDirectory && path.resolve(state.directory) === path.resolve(installDirectory)) {
      const result = await installPatch();
      if (result) return result; // null = this update needs the full installer
    }
    fs.mkdirSync(cache, { recursive: true });
    const directory = fs.mkdtempSync(path.join(cache, "installer-"));
    const file = path.join(directory, release.assetName);
    controller = new AbortController();
    const signal = AbortSignal.any([controller.signal, AbortSignal.timeout(10 * 60 * 1000)]);
    update({ status: "downloading", progress: 0, error: "", updateKind: "full", downloadBytes: release.size });
    try {
      const response = await fetchImpl(release.url, { signal });
      if (!response.ok) throw new Error("The installer download failed. Please try again.");
      const hash = crypto.createHash("sha256"); let size = 0, lastProgress = 0;
      const handle = await fs.promises.open(file, "wx");
      try {
        for await (const chunk of response.body) {
          signal.throwIfAborted(); size += chunk.length;
          if (size > release.size) throw new Error("The installer size does not match the release.");
          hash.update(chunk); await handle.writeFile(chunk);
          if (now() - lastProgress >= 250) { lastProgress = now(); update({ progress: Math.floor(size / release.size * 100) }); }
        }
      } finally { await handle.close(); }
      signal.throwIfAborted();
      if (size !== release.size || hash.digest("hex") !== release.sha256) throw new Error("Installer verification failed. Nothing was installed. Please try again.");
      if (platform === "win32") validateDirectory(state.directory);
      // Flush Chromium storage before closing or replacing the running AppImage.
      await options.beforeInstall?.();
      signal.throwIfAborted(); installing = true;
      update({ status: "installing", progress: 100 });
      if (platform === "linux" && release.kind === "appimage") await replaceAppImage(file, process.env.APPIMAGE);
      else if (platform === "linux" && release.kind === "deb") await launchDebInstaller(file);
      else await launch(file, state.directory);
      if (platform === "linux") restart(); else quit();
      // The detached installer owns this temporary file until it exits.
      return snapshot();
    } catch (error) {
      installing = false;
      // Antivirus scanning can briefly lock the download on Windows. A cleanup
      // failure must not leave the UI stuck in the downloading state.
      try { fs.rmSync(directory, { recursive: true, force: true, maxRetries: 3, retryDelay: 100 }); } catch {}
      return update({ status: "available", progress: 0, error: controller.signal.aborted
        ? "Download cancelled. Nothing was installed." : error.message });
    } finally { controller = null; }
  }
  // patch-updater-v1: download only changed files, then patch-apply.cjs swaps them in after the game closes.
  async function installPatch() {
    controller = new AbortController();
    const signal = AbortSignal.any([controller.signal, AbortSignal.timeout(30 * 60 * 1000)]);
    let lastProgress = 0;
    const progress = (status, fraction, bytes) => {
      if (state.status === status && fraction < 1 && now() - lastProgress < 250) return;
      lastProgress = now();
      update({ status, progress: Math.floor(fraction * 100), updateKind: "patch", downloadBytes: bytes || 0, error: "" });
    };
    try {
      progress("checking-files", 0);
      const response = await fetchImpl(release.manifest.url, { signal });
      if (!response.ok) throw new patch.FallbackError("No update manifest.");
      const chunks = []; let size = 0;
      for await (const chunk of response.body) { size += chunk.length; if (size > release.manifest.size) throw new patch.FallbackError("Manifest too large."); chunks.push(chunk); }
      const text = Buffer.concat(chunks);
      if (size !== release.manifest.size || crypto.createHash("sha256").update(text).digest("hex") !== release.manifest.sha256) {
        throw new Error("Update verification failed. Nothing was installed. Please try again.");
      }
      const manifest = patch.parseManifest(JSON.parse(text.toString("utf8")), release.version);
      const prepared = await patch.preparePatch({ manifest, installDir: installDirectory, electronVersion, userData, fetchImpl, signal, repository,
        onStage: (stage, fraction, bytes) => progress(stage === "checking" ? "checking-files" : "downloading", fraction, bytes) });
      signal.throwIfAborted();
      await options.beforeInstall?.();
      signal.throwIfAborted(); installing = true;
      update({ status: "installing", progress: 100 });
      await launchPatch(prepared.helper, prepared.planFile);
      quit();
      return snapshot();
    } catch (error) {
      installing = false;
      if (error instanceof patch.FallbackError && !controller.signal.aborted) { controller = null; return null; }
      try {
        if (!patch.hasPendingPatch(installDirectory)) {
          fs.rmSync(path.join(installDirectory, patch.STAGING), { recursive: true, force: true, maxRetries: 3, retryDelay: 100 });
        }
      } catch {}
      return update({ status: "available", progress: 0, updateKind: null, error: controller.signal.aborted
        ? "Download cancelled. Nothing was installed." : error.message === "fetch failed"
          ? "Could not reach GitHub. Check your connection and try again." : error.message || "The update failed." });
    } finally { controller = null; }
  }
  return { snapshot, check, selectDirectory, install,
    cancel() { if (!installing) controller?.abort(); },
    dispose() { if (!installing) controller?.abort(); } };
}

function validateDirectory(directory) {
  if (typeof directory !== "string" || !path.isAbsolute(directory) || /["\r\n]/.test(directory) ||
      path.parse(directory).root === path.resolve(directory)) throw new Error("Choose an application folder, not the root of a drive.");
  const entries = fs.readdirSync(directory);
  if (entries.length && !entries.some(name => APP_EXE_NAMES.includes(name.toLowerCase()))) {
    throw new Error("Choose the existing openVaim installation folder or an empty folder.");
  }
  // Existing all-users installs can require elevation. Let NSIS handle that
  // instead of rejecting Program Files because the running app is unelevated.
  if (entries.length) return;
  const probe = path.join(directory, ".aim-update-" + crypto.randomBytes(8).toString("hex"));
  try { fs.writeFileSync(probe, "", { flag: "wx" }); }
  catch { throw new Error("openVaim cannot write to this folder. Choose a writable installation folder."); }
  finally { if (fs.existsSync(probe)) fs.unlinkSync(probe); }
}

function installerArguments(directory) {
  // NSIS requires /D last and unquoted, including paths containing spaces.
  return ["/S", "--updated", "--force-run", "/D=" + directory];
}
function launchInstaller(file, directory) {
  return new Promise((resolve, reject) => {
    const child = spawn(file, installerArguments(directory), {
      detached: true, stdio: "ignore", windowsHide: true, windowsVerbatimArguments: true,
    });
    child.once("error", reject);
    child.once("spawn", () => { child.unref(); resolve(); });
  });
}

async function replaceAppImage(file, destination) {
  if (typeof destination !== "string" || !path.isAbsolute(destination)) throw new Error("The AppImage install path is unavailable. Reinstall openVaim with the Linux install script.");
  const target = await fs.promises.realpath(destination);
  const info = await fs.promises.stat(target);
  if (!info.isFile()) throw new Error("The AppImage install path is not a regular file.");
  await fs.promises.access(target, fs.constants.W_OK);
  const staged = path.join(path.dirname(target), `.${path.basename(target)}.update-${process.pid}`);
  const previous = staged + ".previous";
  try {
    await fs.promises.copyFile(file, staged, fs.constants.COPYFILE_EXCL);
    await fs.promises.chmod(staged, 0o755);
    await fs.promises.rename(target, previous);
    try { await fs.promises.rename(staged, target); }
    catch (error) { await fs.promises.rename(previous, target); throw error; }
    await fs.promises.rm(previous, { force: true }).catch(() => {});
  } finally {
    await fs.promises.rm(staged, { force: true }).catch(() => {});
  }
}

function launchDebInstaller(file) {
  return new Promise((resolve, reject) => {
    let child;
    try { child = spawn("pkexec", ["dpkg", "-i", file], { stdio: "ignore" }); }
    catch (error) { reject(error); return; }
    child.once("error", error => reject(new Error(error.code === "ENOENT"
      ? "pkexec is unavailable. Install this update by opening the downloaded Debian package."
      : error.message)));
    child.once("close", code => code === 0
      ? resolve()
      : reject(new Error("Linux package installation did not complete. The previous version is still installed.")));
  });
}

// The game's own exe runs the helper as plain Node; it must outlive the game, so it is detached.
function launchPatchHelper(helper, planFile) {
  return new Promise((resolve, reject) => {
    const child = spawn(process.execPath, [helper, planFile, String(process.pid)], {
      // cwd outside the staging folder, or Windows will not let the helper delete it afterwards
      detached: true, stdio: ["ignore", "ignore", "ignore", "ipc"], windowsHide: true, cwd: path.dirname(path.dirname(helper)),
      env: { ...process.env, ELECTRON_RUN_AS_NODE: "1" },
    });
    child.once("error", reject);
    child.once("exit", () => reject(new Error("The quick update helper could not start.")));
    child.once("message", message => {
      if (message !== "ready") return;
      child.unref();
      resolve();
    });
  });
}

function register(getWindow) {
  const { app, ipcMain, dialog, shell, session } = require("electron");
  // Test launchers start Electron with a script, where app.getVersion() is Electron's own version;
  // the game's version is the one in package.json (an installed build reports the same).
  // update-preview-v1: test launchers only (never the installed app): AIM_UPDATE_PREVIEW_VERSION=1.3.0 pretends this
  // build is that version and checks GitHub at start, so the real lobby prompt / "!" can be seen. Installing stays
  // off because the build is not packaged ("Update now" opens the panel with the GitHub link).
  const previewVersion = !app.isPackaged && /^\d+\.\d+\.\d+$/.test(process.env.AIM_UPDATE_PREVIEW_VERSION || "")
    ? process.env.AIM_UPDATE_PREVIEW_VERSION : null;
  const gameVersion = previewVersion || (app.isPackaged ? app.getVersion() : require("./package.json").version);
  // patch-updater-v1 simulation only: OPENVAIM_UPDATE_TEST_SERVER=http://127.0.0.1:<port> answers the GitHub
  // update requests (scripts/sim-patch-update). Only a localhost address is accepted.
  const testServer = /^http:\/\/127\.0\.0\.1:\d{2,5}$/.test(process.env.OPENVAIM_UPDATE_TEST_SERVER || "") ? process.env.OPENVAIM_UPDATE_TEST_SERVER : null;
  const fetchImpl = testServer
    ? (url, init) => globalThis.fetch(String(url).replace("https://api.github.com", testServer).replace("https://github.com", testServer), init)
    : globalThis.fetch;
  const updater = createUpdater({ currentVersion: gameVersion, userData: app.getPath("userData"), fetchImpl,
    installDirectory: process.env.APPIMAGE || path.dirname(process.env.PORTABLE_EXECUTABLE_FILE || app.getPath("exe")),
    electronVersion: process.versions.electron,
    platform: process.platform,
    linuxFormat: process.env.APPIMAGE ? "appimage" : "deb",
    supported: app.isPackaged && (process.platform === "linux" || (process.platform === "win32" && !process.env.PORTABLE_EXECUTABLE_FILE)),
    notify(state) { const win = getWindow(); if (win && !win.isDestroyed() && !win.webContents.isDestroyed()) win.webContents.send("aim:updates:state", state); },
    async beforeInstall() { session.defaultSession.flushStorageData(); await session.defaultSession.cookies.flushStore(); },
    quit: () => app.quit(),
    restart() { app.relaunch(process.env.APPIMAGE ? { execPath: process.env.APPIMAGE } : undefined); app.quit(); },
  });
  function handle(name, callback) {
    ipcMain.handle("aim:updates:" + name, async event => {
      const win = getWindow();
      if (!win || event.sender !== win.webContents || event.senderFrame !== win.webContents.mainFrame) throw new Error("Update request rejected.");
      return callback(win);
    });
  }
  handle("state", () => updater.snapshot());
  handle("check", () => updater.check(true));
  handle("cancel", () => updater.cancel());
  handle("install", () => updater.install());
  handle("releases", () => shell.openExternal(releaseSource().page));
  handle("directory", async win => {
    const result = await dialog.showOpenDialog(win, { title: "Choose the openVaim installation folder",
      defaultPath: updater.snapshot().directory, properties: ["openDirectory", "createDirectory"] });
    return result.canceled ? updater.snapshot() : updater.selectDirectory(result.filePaths[0]);
  });
  // No network traffic from source checkouts, and no polling on the game loop.
  const initial = app.isPackaged || previewVersion ? setTimeout(() => updater.check(), previewVersion ? 3000 : 10000) : null;
  const interval = app.isPackaged ? setInterval(() => updater.check(), 6 * 60 * 60 * 1000) : null;
  initial?.unref(); interval?.unref();
  app.once("will-quit", () => { clearTimeout(initial); clearInterval(interval); updater.dispose(); });
  return updater;
}

module.exports = { createUpdater, parseRelease, newer, installerArguments, validateDirectory, register, launchPatchHelper, replaceAppImage, launchDebInstaller };
