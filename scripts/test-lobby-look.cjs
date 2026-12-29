// The lobby scripts and styles: picture fallback order in the Collection, and no page-wide :has() rules.
const test = require("node:test"), assert = require("node:assert"), fs = require("fs"), path = require("path");
const app = path.join(__dirname, "..", "app"), read = (f) => fs.readFileSync(path.join(app, f), "utf8");

test("the large skin picture has one address per skin, and none for a skin that is not installed", () => {
  const line = read("collection.js").match(/const largePath = [^\n]*/)[0].replace(/\/\/.*$/, "");
  const largePath = new Function("levelPic", "shownLevel", `${line}; return largePath;`)((w, id) => id === "ion" ? "x" : null, () => ({ n: 2 }));
  assert.equal(largePath({}, { large: "/x/large.png" }), "/x/large.png");
  assert.equal(largePath({ id: "vandal" }, { id: "prime" }), "/aim-ui/collection/large/vandal--prime.webp");
  assert.equal(largePath({ id: "vandal" }, { id: "ion" }), "/aim-ui/collection/large/vandal--ion--l2.webp"); // a level with its own look
  assert.equal(largePath({ id: "vandal" }, { id: "prime", offer: true }), "");
});

// A :has() whose element is the page, the top bar or an unnamed parent makes every DOM insert restyle the whole page (65 ms each before).
test("no :has() on the page, the top bar or by child type in the lobby styles", () => {
  const files = ["theme-esports.css", ...fs.readdirSync(path.join(app, "vc-ui")).filter((f) => /^(shell|lobby|career|ranked|motion)\.css$/.test(f)).map((f) => "vc-ui/" + f)];
  for (const f of files) {
    const css = read(f).replace(/\/\*[\s\S]*?\*\//g, "");
    const bad = css.match(/(?:\bbody|\.hall-brand|\.hall-topnav|\.es-bar|\.es-code-box|\.rov-empty|\.es-ml-maps|\.es-ml-plan):(?:not\(:)?has\([^{]*/g) || [];
    assert.deepEqual(bad.map((x) => x.slice(0, 90)), [], f);
  }
});
