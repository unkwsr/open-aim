// Don't flash a window on a fast startup. Closing this one skips optional skins only.
"use strict";
const path = require("node:path");
const { startupText } = require("./startup-text");
function create(BrowserWindow, locale) {
  const t = startupText(locale);
  const controller = new AbortController();
  let win, ready = false, finished = false;
  let status = t("Checking for new skins"), percent = 0;
  function paint() {
    if (!ready || finished || win.isDestroyed()) return;
    win.setProgressBar(percent ? percent / 100 : 2);
    win.webContents.send("skin-update:progress", status, percent);
  }
  const timer = setTimeout(() => {
    win = new BrowserWindow({ width: 430, height: 196, resizable: false, show: false,
      autoHideMenuBar: true, backgroundColor: "#10151c", title: "openVaim",
      webPreferences: { preload: path.join(__dirname, "skin-progress-preload.cjs"), nodeIntegration: false, contextIsolation: true, sandbox: true } });
    function skip(event) {
      if (finished) return;
      // Keep one window alive until the lobby opens (window-all-closed normally quits).
      event?.preventDefault();
      controller.abort();
      win.hide();
    }
    win.on("close", skip);
    win.webContents.on("ipc-message", (_, channel) => {
      if (channel === "skin-update:skip") skip();
    });
    win.webContents.once("did-finish-load", () => {
      if (finished || win.isDestroyed()) return;
      ready = true;
      win.show();
      paint();
    });
    win.loadURL("data:text/html;charset=utf-8," + encodeURIComponent(`<!doctype html>
      <meta charset="utf-8"><title>openVaim</title><style>
      body{margin:22px;background:#10151c;color:#f4f6fb;font:14px 'Segoe UI',sans-serif}
      strong{font-size:18px}p{color:#bcc9d9;margin:12px 0;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
      div{height:4px;background:#303843}i{display:block;height:100%;background:#ff4655}
      button{float:right;border:1px solid #495361;background:#222c38;color:white;padding:6px 16px;cursor:pointer}
      button:hover{border-color:white}</style>
      <button>${t("Skip for now")}</button><strong>${t("Skin updates")}</strong>
      <p>${t("Checking for new skins")}</p><div><i></i></div>`)).catch(() => {});
  }, 1100);
  return {
    signal: controller.signal,
    update(id, pos, total) {
      const n = Math.floor(100 * pos / total);
      const next = t(n === 100 ? "Verifying {} ({}%)" : "Syncing {} ({}%)", id, n);
      if (status !== next) { status = next; percent = n; paint(); }
    },
    finish() { finished = true; clearTimeout(timer); if (win && !win.isDestroyed()) win.hide(); },
    close() { if (win && !win.isDestroyed()) win.destroy(); }
  };
}
module.exports = { create };
