// macOS build (npm run build:mac): code only. The game files and Mach9 live in the engine folder (mac-engine.js).
const { build } = require("../package.json");
module.exports = {
  appId: "local.aimtrainer.offline.mac",
  productName: "openVaim",
  directories: { output: "dist" },
  extraMetadata: build.extraMetadata,
  files: [...build.files.filter((f) => f !== "content-list.json"), "!content-list.json"],
  electronDist: "node_modules/electron/dist",
  mac: { target: [{ target: "dir", arch: "arm64" }], icon: "build/icon.icns", category: "public.app-category.games", identity: "-", hardenedRuntime: false, gatekeeperAssess: false },
};
