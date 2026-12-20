// Read-only preflight for skin authors. No archive, upload or staging step.
"use strict";
const fs = require("node:fs");
const path = require("node:path");
const { scan, reservedIds } = require("../app/custom-skins.js");
const { check, validID, readTree, validateManifests, receipt } = require("../app/skin-files.js");

async function checkSkins(home, ids) {
  const root = path.join(home,"CustomSkins");
  const catalog = scan(root, reservedIds(path.join(home,"app"),path.join(home,"native")));
  // Root files such as .gitkeep are not skin folders.
  if (!ids.length) ids = fs.readdirSync(root,{withFileTypes:true})
    .filter(entry => !entry.isFile()).map(entry => entry.name);
  for (const id of ids) {
    check(validID(id), "Invalid skin ID");
    const dir = path.join(root,id);
    check(!fs.existsSync(path.join(dir,receipt)), "Use the original authoring folder for " + id);
    const warn = catalog.warnings.find(w => w.id === id || w.id.startsWith(id + "--"));
    check(catalog.list.some(s => s.id === id) && !warn, "Cannot load " + id + ": " +
      (warn?.reason || catalog.errors.find(e => e.startsWith(id + ":")) || "missing"));
    const tree = await readTree(dir);
    validateManifests(dir, tree);
    console.log(id, tree.blobs.size, "files OK");
  }
}
module.exports = { checkSkins };
if (require.main === module) checkSkins(path.resolve(__dirname,".."),process.argv.slice(2))
  .catch(e => {console.error(e.message);process.exitCode=1;});
