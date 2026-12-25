const test = require("node:test"), assert = require("node:assert/strict"), fs = require("node:fs"), path = require("node:path");

// matchLook and its helpers as they stand in collection.js, with the page's lookups stubbed.
const src = fs.readFileSync(path.join(__dirname, "../app/collection.js"), "utf8");
const part = src.slice(src.indexOf("  const rgbOf = (w, s)"), src.indexOf("  // The set as it would be worn"));
const family = (list) => ({ chromas: list });
const make = (chromas) => new Function("tints", "srcOf", "levelOf", "familyOf", `${part}; return matchLook;`)(new Map(), () => "", (s) => s.level || 0, () => family(chromas));

const vandal = { id: "vct-2025-vandal", swatch: "#c02020" };
const knife = (league, mvp = "") => ({ id: `vct-2025-karambit-${league}${mvp}`, variant: league + (mvp ? " MVP" : ""), swatch: league === "emea" ? "#c02020" : "#111111" });
const leagues = ["emea", "cn", "standard", "pacific", "americas"];

test("the VCT 2025 Vandal wears the plain Karambit, not the league nearest in colour", () => {
  const match = make([vandal]);
  assert.equal(match({ w: {}, g: leagues.flatMap((l) => [knife(l), knife(l, "-mvp")]) }, {}, vandal).id, "vct-2025-karambit-standard");
  assert.equal(match({ w: {}, g: leagues.map((l) => knife(l, "-mvp")) }, {}, vandal).id, "vct-2025-karambit-standard-mvp");
});

test("a finish goes with its namesake, else the nearest colour", () => {
  const base = { id: "prime", swatch: "#8040c0" }, blue = { id: "prime-blue", variant: "Blue", swatch: "#2040ff" }, match = make([base, blue]);
  const e = { w: {}, g: [{ id: "k", swatch: "#8040c0" }, { id: "k-gold", variant: "Gold", swatch: "#ffcc00" }, { id: "k-cyan", variant: "Cyan", swatch: "#2060ff" }] };
  assert.equal(match(e, {}, blue).id, "k-cyan");
  assert.equal(match({ w: {}, g: [...e.g, { id: "k-blue", variant: "Blue", swatch: "#000000" }] }, {}, blue).id, "k-blue");
  assert.equal(match(e, {}, base).id, "k");
});
