import { readFile, writeFile } from "node:fs/promises";
import { join } from "node:path";
import { BrowserWindow, ipcMain } from "electron";
import type { WriteAck } from "@vaim-coach/contracts";
import type { ViewerPayload } from "@vaim-coach/viewer";
import { viewerHtml } from "../viewer/html.js";
import type { ViewerWindow } from "../viewer/service.js";
import { povWindow } from "./pov-window.js";

export interface ViewerWindowOptions {
  /** Coach's data folder; the page is written there. */
  home: string;
  /** A built file of this app (viewer.js, preload.cjs). */
  asset: (name: string) => string;
  markReviewed: (req: unknown) => Promise<WriteAck>;
}

/** The viewer window: inline bundle, strict CSP, no node; the preload exposes window.coachViewer. */
export function viewerWindow(o: ViewerWindowOptions): Required<ViewerWindow> {
  let win: BrowserWindow | null = null;
  let payload: ViewerPayload | null = null;
  // Only the viewer's own page: other windows of the app share ipcMain.
  const own = (sender: Electron.WebContents) => {
    if (!win || win.isDestroyed() || sender !== win.webContents) throw new Error("Not allowed.");
  };
  ipcMain.handle("viewer:load", (e) => (own(e.sender), payload));
  ipcMain.handle("viewer:markReviewed", (e, req: unknown) => (own(e.sender), o.markReviewed(req)));
  return {
    async show(p) {
      payload = p;
      const file = join(o.home, "viewer.html");
      await writeFile(file, viewerHtml(await readFile(o.asset("viewer.js"), "utf8")));
      if (!win || win.isDestroyed()) {
        win = new BrowserWindow({
          width: 1280,
          height: 860,
          title: "Coach · Clip viewer",
          autoHideMenuBar: true,
          backgroundColor: "#0f1923", // no white flash before the page paints
          // Its own session: openVaim's blocks every address but its own.
          webPreferences: { partition: "clip-viewer", preload: o.asset("preload.cjs"), contextIsolation: true, sandbox: true, nodeIntegration: false },
        });
        win.webContents.setWindowOpenHandler(() => ({ action: "deny" }));
        win.webContents.on("will-navigate", (e) => e.preventDefault());
      }
      await win.loadFile(file);
      win.show();
      win.focus();
    },
    showPov: povWindow(),
  };
}
