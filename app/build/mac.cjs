// macOS build (npm run build:mac): code only. wine-setup.js downloads the game files and Mach9 on the first launch.
const { build, version } = require("../package.json");
// openVaim-manifest.json of this version's GitHub release: OPENVAIM_MANIFEST=<file>. Its hash is built into the app.
const manifest = require("fs").readFileSync(process.env.OPENVAIM_MANIFEST || require("path").join(__dirname, "openVaim-manifest.json"));
if (JSON.parse(manifest).version !== version) throw new Error(`The manifest is not for ${version}.`);
const macGame = { version, manifest: require("crypto").createHash("sha256").update(manifest).digest("hex") };
module.exports = {
  appId: "local.aimtrainer.offline.mac",
  productName: "openVaim",
  directories: { output: "dist" },
  extraMetadata: { main: "mac-main.cjs", macGame, wineGame: macGame },
  files: [...build.files.filter((f) => f !== "content-list.json"), "!content-list.json"],
  electronDist: "node_modules/electron/dist",
  mac: { target: [{ target: "dir", arch: "arm64" }], icon: "build/icon.icns", category: "public.app-category.games",
    minimumSystemVersion: "27.0", // Mach9 needs it: older Macs must refuse to open the app, not download 5 GB first
    // Game Mode is then already on in the menus, so its banner does not slow down the start of a round.
    extendInfo: { LSSupportsGameMode: true, GCSupportsGameMode: true }, identity: "-", hardenedRuntime: false, gatekeeperAssess: false },
};
