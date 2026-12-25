import { BrowserWindow, screen } from "electron";
import type { ScreenRect } from "@vaim-coach/contracts";

const SIZE = { width: 1440, height: 862 };

/**
 * The 3D player's window: own session, no node, no preload, and no network but Coach's local address. Opened from
 * openVaim it has no frame and covers the game's page exactly, so it looks like a screen of the game while it runs in
 * its own process. openVaim itself only loads its own address, so the player cannot be a frame in its page.
 */
export function povWindow(): (url: string, onClosed: () => void, over?: ScreenRect) => Promise<() => void> {
  let win: BrowserWindow | null = null;
  return async (url, onClosed, over) => {
    win?.destroy();
    const allowed = `${new URL(url).origin}/`;
    const onScreen = over && screen.getAllDisplays().some(({ bounds: b }) => over.x < b.x + b.width && over.x + over.width > b.x && over.y < b.y + b.height && over.y + over.height > b.y);
    const w = new BrowserWindow({
      ...(onScreen ? { ...over, frame: false, thickFrame: false, skipTaskbar: true, resizable: false } : SIZE),
      show: false,
      title: "Coach · Match",
      backgroundColor: "#000000",
      autoHideMenuBar: true,
      webPreferences: { partition: "clip-player", contextIsolation: true, sandbox: true, nodeIntegration: false },
    });
    win = w;
    w.webContents.setWindowOpenHandler(() => ({ action: "deny" }));
    w.webContents.on("will-navigate", (e) => e.preventDefault());
    w.webContents.session.webRequest.onBeforeRequest((d, done) => done({ cancel: !(d.url.startsWith(allowed) || d.url.startsWith("blob:") || d.url.startsWith("data:")) }));
    w.on("closed", () => {
      if (win === w) win = null;
      onClosed();
    });
    if (onScreen) {
      // Above the game while it is used; Alt+Tab to anything else puts it back among the normal windows.
      w.setAlwaysOnTop(true);
      w.on("focus", () => w.setAlwaysOnTop(true));
      w.on("blur", () => w.setAlwaysOnTop(false));
    }
    await w.loadURL(url);
    w.show();
    // Windows keeps a new window inside the work area; the game may cover the taskbar too.
    if (onScreen) w.setBounds(over);
    w.focus();
    if (!w.isFocused()) {
      // The game has the keyboard; Windows hands it over to a window that is restored.
      w.minimize();
      w.restore();
    }
    return () => {
      if (!w.isDestroyed()) w.destroy();
    };
  };
}
