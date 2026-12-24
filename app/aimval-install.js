// aimval-install-v1: "Install AIMVAL" in the lobby card's panel (Windows). Downloads AIMVAL's setup from its
// GitHub releases, verifies it and opens it; the setup window takes over. Nothing here comes from the page.
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const crypto = require("node:crypto");
const { launchDetached, readLimited, stallWatch } = require("./release-updates.js");

const API = "https://api.github.com/repos/xBambooz/aimval/releases/latest";
const ASSETS = "https://github.com/xBambooz/aimval/releases/download/";
const NAME = "AimValSetup.exe";
const MAX_SETUP = 64 * 1024 * 1024;

function parseSetup(data) {
  const asset = data.assets?.find(a => a.name === NAME && a.state === "uploaded");
  // new URL() resolves any ".." before the prefix check.
  if (!asset || !/^sha256:[a-f0-9]{64}$/i.test(asset.digest || "") ||
      !Number.isSafeInteger(asset.size) || asset.size <= 0 || asset.size > MAX_SETUP ||
      !new URL(asset.browser_download_url).href.startsWith(ASSETS)) throw new Error("No verified AIMVAL setup in the latest release.");
  return { url: asset.browser_download_url, size: asset.size, sha256: asset.digest.slice(7).toLowerCase() };
}

// A visible window: windowsHide would hide the setup itself.
const launchSetup = file => launchDetached(file, [], { windowsHide: false });

function createInstaller({ fetchImpl = globalThis.fetch, launch = launchSetup, tempRoot = os.tmpdir(), stallMs } = {}) {
  let running = null;
  async function run() {
    const response = await fetchImpl(API, { headers: { Accept: "application/vnd.github+json", "User-Agent": "openVaim" }, signal: AbortSignal.timeout(15000) });
    if (!response.ok) throw new Error("GitHub answered " + response.status);
    const setup = parseSetup(JSON.parse((await readLimited(response.body, 1024 * 1024)).toString("utf8")));
    // shortcut: an opened setup stays in the temp folder (about 1 MB) for Windows to clean up.
    const directory = fs.mkdtempSync(path.join(tempRoot, "openvaim-aimval-"));
    const stall = stallWatch(stallMs);
    try {
      stall.kick();
      const download = await fetchImpl(setup.url, { signal: stall.signal });
      if (!download.ok) throw new Error("GitHub answered " + download.status);
      const data = await readLimited(download.body, setup.size, stall.kick);
      if (data.length !== setup.size || crypto.createHash("sha256").update(data).digest("hex") !== setup.sha256) {
        throw new Error("The AIMVAL setup failed verification.");
      }
      const file = path.join(directory, NAME);
      fs.writeFileSync(file, data, { flag: "wx" });
      await launch(file);
    } catch (error) {
      // Antivirus can briefly lock the file; the first error is the one worth reporting.
      try { fs.rmSync(directory, { recursive: true, force: true, maxRetries: 3, retryDelay: 100 }); } catch {}
      throw error;
    } finally { stall.stop(); }
  }
  // A second click while running joins the current attempt.
  return { install: () => running ||= run().finally(() => { running = null; }) };
}

function register(getWindow, ipcMain = require("electron").ipcMain, installer = createInstaller()) {
  ipcMain.handle("aim:aimval:install", async event => {
    const win = getWindow();
    if (!win || event.sender !== win.webContents || event.senderFrame !== win.webContents.mainFrame) throw new Error("Install request rejected.");
    try { await installer.install(); }
    catch (error) { console.warn("AIMVAL install:", error.message); throw error; }
  });
}

module.exports = { createInstaller, parseSetup, register };
