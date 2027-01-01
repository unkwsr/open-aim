// wine-update-v1: tells the player about a new release that has a Linux or Mac app, and opens its page. The Windows
// updater (release-updates.js) replaces files itself; here the player swaps the app, and wine-setup.js then fetches
// what changed.
const fs = require("fs");
const path = require("path");
const { MAC } = require("./wine-engine");
const ASSETS = MAC ? ["openVaim-mac.zip"] : ["openVaim-linux-x86_64.AppImage", "openVaim-linux-x86_64.deb"];

const parts = (v) => (/^v?(\d+)\.(\d+)\.(\d+)$/.exec(v || "") || []).slice(1).map(Number);
function newer(a, b) {
  const x = parts(a), y = parts(b);
  if (!x.length || !y.length) return false;
  const i = x.findIndex((n, k) => n !== y[k]);
  return i >= 0 && x[i] > y[i];
}
// The release to offer, or null: newer, published, and its Linux/Mac app has finished building.
function offer(release, current, skipped) {
  if (!release || release.draft || release.prerelease || !newer(release.tag_name, current) || release.tag_name === skipped) return null;
  return (release.assets || []).some((a) => ASSETS.includes(a.name) && a.state === "uploaded") ? release.tag_name : null;
}

function register(getWindow) {
  const { app, dialog, shell } = require("electron");
  const inRound = () => !getWindow()?.isFocused(); // the round is another app's window
  if (!app.isPackaged) return;
  const { api, page } = require("./update-release-source.cjs").releaseSource();
  const file = path.join(app.getPath("userData"), `${MAC ? "mac" : "linux"}-update.json`);
  let asked = false;
  const check = async () => {
    if (asked || inRound()) return;
    try {
      const res = await fetch(api, { headers: { Accept: "application/vnd.github+json" }, signal: AbortSignal.timeout(15000) });
      if (!res.ok) return;
      let skipped = null;
      try { skipped = JSON.parse(fs.readFileSync(file, "utf8")).skipped; } catch {}
      const tag = offer(await res.json(), app.getVersion(), skipped);
      const win = getWindow();
      if (!tag || !win || win.isDestroyed() || inRound()) return;
      asked = true;
      const { response } = await dialog.showMessageBox(win, { type: "info", message: `openVaim ${tag.slice(1)} is available`,
        detail: `You have ${app.getVersion()}. Download the new ${MAC ? "Mac" : "Linux"} app and replace this one. Your settings and scores are kept, and it only downloads the game files that changed.`,
        buttons: ["Download", "Later", "Skip This Version"], defaultId: 0, cancelId: 1 });
      if (response === 0) shell.openExternal(`${page}/tag/${tag}`);
      if (response === 2) fs.writeFileSync(file, JSON.stringify({ skipped: tag }));
    } catch {} // offline or rate limited: the next check tries again
  };
  setTimeout(check, 10000).unref();
  setInterval(check, 6 * 60 * 60 * 1000).unref();
}

module.exports = { register, offer, newer, ASSETS };
