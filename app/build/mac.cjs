// macOS build (npm run build:mac): code only. mac-setup.js downloads the game files and Mach9 on the first launch.
const { build } = require("../package.json");
module.exports = {
  appId: "local.aimtrainer.offline.mac",
  productName: "openVaim",
  directories: { output: "dist" },
  extraMetadata: { main: "mac-main.cjs" },
  files: [...build.files.filter((f) => f !== "content-list.json"), "!content-list.json"],
  electronDist: "node_modules/electron/dist",
  mac: { target: [{ target: "dir", arch: "arm64" }], icon: "build/icon.icns", category: "public.app-category.games", identity: "-", hardenedRuntime: false, gatekeeperAssess: false },
};
