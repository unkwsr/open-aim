// mac-setup-v1: entry point of the Mac app. The first launch downloads what the game needs, then starts it again;
// main.js reads the game files while it loads, so they have to be there before it runs.
const path = require("path");
const { app, BrowserWindow, ipcMain } = require("electron");
// Same data folder as main.js, which sets it again.
if (process.env.AIM_PROFILE) app.setPath("appData", process.env.AIM_PROFILE);
app.setPath("userData", path.join(app.getPath("appData"), "AimTrainer"));
const setup = require("./mac-setup");
if (setup.complete()) require("./worker-test-main.cjs");
else if (!app.requestSingleInstanceLock()) app.quit();
else app.whenReady().then(() => setup.open({ app, BrowserWindow, ipcMain })).then(() => { app.relaunch(); app.exit(0); });
