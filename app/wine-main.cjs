// wine-setup-v1: entry point of the Linux and Mac apps. The first launch downloads what the game needs, then starts
// it again; main.js reads the game files while it loads, so they have to be there before it runs.
const path = require("path");
const { app, BrowserWindow, ipcMain } = require("electron");
// Same data folder as main.js, which sets it again.
if (process.env.AIM_PROFILE) app.setPath("appData", process.env.AIM_PROFILE);
app.setPath("userData", path.join(app.getPath("appData"), "AimTrainer"));
const setup = require("./wine-setup");
if (setup.complete()) startGame();
else if (!app.requestSingleInstanceLock()) app.quit();
else app.whenReady().then(() => setup.open({ app, BrowserWindow, ipcMain })).then(() => { app.relaunch(); app.exit(0); });

// The game's code runs unchanged; what differs on Linux/Mac is replaced here, before it loads.
function startGame() {
  const engine = require("./wine-engine");
  // This app holds only the code: base/, site/ and native/ are the official release's, in the engine folder.
  if (app.isPackaged) Object.defineProperty(process, "resourcesPath", { value: engine.RESOURCES, enumerable: true, configurable: true });
  if (engine.MAC) {
    const { Menu } = require("electron");
    // Normal macOS fullscreen gives the menus their own Space, and the round's window then opens on another one. Simple
    // fullscreen covers the screen on the same Space.
    app.on("browser-window-created", (_event, win) => {
      win.isFullScreen = () => win.isSimpleFullScreen();
      win.setFullScreen = (on) => win.setSimpleFullScreen(on);
      // After a round the menus take the focus back from the engine, which is another app here.
      const focus = win.focus.bind(win);
      win.focus = () => { app.focus({ steal: true }); focus(); };
    });
    // main.js removes the menu; without one macOS has no Cmd+Q and no copy/paste in text fields.
    const setMenu = Menu.setApplicationMenu.bind(Menu);
    Menu.setApplicationMenu = () => {};
    app.whenReady().then(() => setMenu(Menu.buildFromTemplate([{ role: "appMenu" }, { role: "editMenu" },
      { label: "View", submenu: [{ label: "Toggle Full Screen", accelerator: "Ctrl+Cmd+F", click: (_item, win) => win?.setFullScreen(!win.isFullScreen()) }] },
      { role: "windowMenu" }])));
  }
  app.on("will-quit", () => engine.stopAll());
  require("./worker-test-main.cjs");
}
