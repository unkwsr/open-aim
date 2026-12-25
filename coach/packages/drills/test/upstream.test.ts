// Runs openVaim's own checker against our drills, and our mirror against openVaim's drills.
// Needs a checkout of unkwsr/open-aim: set OPENVAIM_REPO=<path>. Skipped otherwise (CI has none).
import { execFileSync } from "node:child_process";
import { mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import { describe, expect, it } from "vitest";
import { DrillTemplate } from "@vaim-coach/contracts";
import { buildWarmup, checkScenarioFiles, fileNameFor, generateDrill } from "../src/index.js";
import { CATALOG, NOW } from "./helpers.js";

const REPO = process.env.OPENVAIM_REPO ?? "";

describe.skipIf(!REPO)("against openVaim upstream", () => {
  it("scripts/build-scenarios.mjs --check accepts every generated drill", () => {
    const dir = mkdtempSync(path.join(tmpdir(), "vaim-drills-"));
    try {
      const drills = [...DrillTemplate.options.map((t) => generateDrill(t, { severity: 0.7 }, NOW)), ...buildWarmup({ catalog: CATALOG, now: NOW }).drills];
      for (const d of drills) writeFileSync(path.join(dir, fileNameFor(d.item.name)), JSON.stringify(d, null, 2));
      const rel = path.relative(REPO, dir);
      const out = execFileSync(process.execPath, [path.join(REPO, "scripts", "build-scenarios.mjs"), "--check", rel], { encoding: "utf8" });
      expect(out).toMatch(/\d+ scenarios OK\./);
    } finally {
      rmSync(dir, { recursive: true, force: true });
    }
  });

  it("our mirror accepts openVaim's own scenarios/", () => {
    const dir = path.join(REPO, "scenarios");
    const files = readdirSync(dir).map((file) => ({ file, data: readFileSync(path.join(dir, file), "utf8") }));
    expect(checkScenarioFiles(files)).toEqual({ ok: true, errors: [] });
  });
});
