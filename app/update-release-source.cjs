const { openVaimReleaseRepository } = require("./package.json");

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

module.exports = { releaseSource };
