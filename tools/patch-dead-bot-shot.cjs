// dead-bot-shot-v1: never let a dead bot fire a scheduled pendingShotTick, and evaluate player shots before
// enemy shots on the same tick unless shotTiming === "end" is explicitly requested.
// Usage: node tools/patch-dead-bot-shot.cjs   (patches both app/site copies of CnrSARj_.js; safe to run twice)
const fs = require("node:fs");
const path = require("node:path");

const MARK = "dead-bot-shot-v1";
const DIRS = ["app/site/next/js", "app/site/_assets/r20261021-1/next/js"];

const EDITS = {
  "CnrSARj_.js": [
    [
      'I=g.shotTiming==="start"',
      'I=/* dead-bot-shot-v1 */g.shotTiming!=="end"',
    ],
    [
      "if(G.pendingShotTick=-1,I&&!G.alive){delete G.pendingShotHits;continue}",
      "if(G.pendingShotTick=-1,/* dead-bot-shot-v1 */!G.alive){delete G.pendingShotHits;continue}",
    ],
  ],
};

function transform(name, s) {
  const list = EDITS[name];
  if (!list) throw new Error(`Unknown bundle: ${name}`);
  if (s.includes(MARK)) return s;
  for (const [from, to] of list) {
    const n = s.split(from).length - 1;
    if (n !== 1) throw new Error(`${name}: expected 1 match for '${from}', found ${n}`);
    s = s.replace(from, () => to);
  }
  return s;
}

if (require.main === module) {
  const root = path.join(__dirname, "..");
  for (const dir of DIRS) {
    for (const name of Object.keys(EDITS)) {
      const file = path.join(root, dir, name);
      const before = fs.readFileSync(file, "utf8");
      const after = transform(name, before);
      if (after === before) {
        console.log("already patched", path.join(dir, name));
      } else {
        fs.writeFileSync(file, after, "utf8");
        console.log("patched", path.join(dir, name));
      }
    }
  }
}

module.exports = { MARK, EDITS, transform };
