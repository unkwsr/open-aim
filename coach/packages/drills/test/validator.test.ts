import { describe, expect, it } from "vitest";
import { checkGenerated, checkScenarioFiles, generateDrill } from "../src/index.js";
import { NOW } from "./helpers.js";

const good = () => JSON.parse(JSON.stringify(generateDrill("micro_flick", {}, NOW)));

describe("checkScenarioFiles mirrors build-scenarios.mjs --check", () => {
  const one = (file: string, data: unknown) => checkScenarioFiles([{ file, data }]).errors;

  it("accepts a good file, with or without a BOM", () => {
    expect(one("ok.json", good())).toEqual([]);
    expect(one("ok.json", "\uFEFF" + JSON.stringify(good()))).toEqual([]);
  });

  it("reports each rule with upstream's message", () => {
    expect(one("Bad Name.json", good())).toEqual(["scenarios/Bad Name.json: file name must be lowercase-with-dashes.json"]);
    expect(one("a.json", "{nope")[0]).toMatch(/^scenarios\/a\.json: not valid JSON \(/);
    expect(one("a.json", { scene: {} })).toEqual(['scenarios/a.json: missing "item"']);
    expect(one("a.json", { item: {} })).toEqual(['scenarios/a.json: missing "scene"']);

    const d = good();
    d.item.name = " ";
    d.item.shareCode = "XYZ";
    d.item.sort = "1";
    d.item.mapId = 3;
    delete d.scene.doc;
    expect(one("a.json", d)).toEqual([
      "scenarios/a.json: item.name must be a non-empty string",
      "scenarios/a.json: item.shareCode must be 16 lowercase hex characters",
      'scenarios/a.json: item.sceneKey must be "set-XYZ"',
      "scenarios/a.json: scene.shareCode must match item.shareCode",
      'scenarios/a.json: scene has no "doc" (the scenario itself)',
      "scenarios/a.json: item.sort must be a number (its position in the lobby list)",
      "scenarios/a.json: item.mapId must be a map name or null for an empty arena",
    ]);
  });

  it("finds duplicate codes and names across files, in file-name order", () => {
    const r = checkScenarioFiles([{ file: "b.json", data: good() }, { file: "a.json", data: good() }]);
    expect(r.errors).toEqual(["scenarios/b.json: same shareCode as a.json", "scenarios/b.json: same name as a.json"]);
  });

  it("skips files that are not .json", () => {
    expect(checkScenarioFiles([{ file: "README.md", data: "x" }]).ok).toBe(true);
  });
});

describe("checkGenerated (Coach's stricter rules)", () => {
  it("never throws, even on garbage", () => {
    expect(checkGenerated(null).ok).toBe(false);
    expect(checkGenerated({ item: 1 }).ok).toBe(false);
  });

  it("requires the AI prefix", () => {
    const d = good();
    d.item.name = d.scene.name = "My drill";
    expect(checkGenerated(d).ok).toBe(false);
  });

  it("catches a doc that does not match its item", () => {
    const d = good();
    d.scene.doc = d.scene.doc.replace('"maxAlive":3', '"maxAlive":10');
    expect(checkGenerated(d).errors).toEqual([
      "docBytes must be the UTF-8 length of scene.doc",
      "sceneHash must be sha1(doc) first 16 hex characters",
    ]);
  });

  it("catches broken references and NaN", () => {
    const d = good();
    const doc = JSON.parse(d.scene.doc);
    doc.spawners[0].actorTemplateId = "ghost";
    doc.rules.duration = null;
    d.scene.doc = JSON.stringify(doc);
    const errs = checkGenerated(d).errors.join("\n");
    expect(errs).toContain("uses missing actor ghost");
    expect(errs).toContain("doc.rules.duration is null");
  });

  it("refuses to clash with a drill the user owns, but may replace ours", () => {
    const d = good();
    const mine = { code: d.item.shareCode, name: d.item.name, ai: false };
    expect(checkGenerated(d, { existing: [mine] }).ok).toBe(false);
    expect(checkGenerated(d, { existing: [{ ...mine, ai: true }] }).ok).toBe(true);
  });
});
