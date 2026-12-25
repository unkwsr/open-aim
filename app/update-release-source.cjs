const { openVaimReleaseRepository, openVaimContentSource } = require("./package.json");

function releaseSource(repository = openVaimReleaseRepository ?? "unkwsr/open-aim") {
  if (!/^[a-z0-9][a-z0-9-]{0,38}\/(?!\.\.?$)[a-z0-9_.-]+$/i.test(repository)) {
    throw new Error("Invalid openVaim release repository.");
  }
  const page = `https://github.com/${repository}/releases`;
  return {
    page,
    api: `https://api.github.com/repos/${repository}/releases/latest`,
    assets: `${page}/download/`,
  };
}

// on-demand-content-v1: where skins, maps and the other left-out game files come from. By default the same releases
// as the app. A build can name another host with the package.json field openVaimContentSource (https). It must have the
// release layout: <source>/v1.6.2/openVaim-manifest.json and <source>/v1.6.2/openVaim-pack-1.bin, and answer ranges.
function contentSource(source = openVaimContentSource) {
  if (!source) return releaseSource().assets;
  const url = new URL(source);
  const local = url.protocol === "http:" && url.hostname === "127.0.0.1";
  if ((url.protocol !== "https:" && !local) || url.username || url.password || url.search || url.hash) throw new Error("Invalid openVaim content source.");
  return url.href.replace(/\/*$/, "/");
}

module.exports = { releaseSource, contentSource };
