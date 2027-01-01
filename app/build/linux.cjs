// Linux build (npm run build:linux): code only. wine-setup.js downloads the game files and node.exe on the first
// launch; rounds run through the player's system Wine.
const { build, version } = require("../package.json");
// openVaim-manifest.json of this version's GitHub release: OPENVAIM_MANIFEST=<file>. Its hash is built into the app.
const manifest = require("fs").readFileSync(process.env.OPENVAIM_MANIFEST || require("path").join(__dirname, "openVaim-manifest.json"));
if (JSON.parse(manifest).version !== version) throw new Error(`The manifest is not for ${version}.`);
const wineGame = { version, manifest: require("crypto").createHash("sha256").update(manifest).digest("hex") };
module.exports = {
  appId: "local.aimtrainer.offline.linux",
  productName: "openVaim",
  directories: { output: "dist" },
  extraMetadata: { main: "wine-main.cjs", wineGame, desktopName: "openVaim",
    homepage: "https://github.com/unkwsr/open-aim" },
  files: [...build.files.filter((f) => f !== "content-list.json"), "!content-list.json"],
  linux: {
    target: [{ target: "AppImage", arch: "x64" }, { target: "deb", arch: "x64" }],
    icon: "build/icon.png",
    category: "Game",
    maintainer: "openVaim",
    synopsis: "Offline VALORANT aim trainer",
    description: "Offline aim trainer with the native 3D round engine on Linux.",
    syncDesktopName: true,
  },
  appImage: { artifactName: "openVaim-linux-x86_64.AppImage" },
  deb: { artifactName: "openVaim-linux-x86_64.deb" },
};
