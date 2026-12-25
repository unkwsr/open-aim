import { describe, expect, it } from "vitest";
import { FeatureMatrix } from "@vaim-coach/contracts";
import { probeAll, type Hook } from "../src/index.js";

describe("probeAll", () => {
  it("turns a throwing probe into ok:false and yields a valid FeatureMatrix", () => {
    const hooks: Hook[] = [
      { feature: "lobbyButton", probe: () => ({ ok: true, detail: "found" }) },
      { feature: "updaterTrigger", probe: () => { throw new Error("boom"); } },
    ];
    const m = FeatureMatrix.parse(probeAll(hooks));
    expect(m.lobbyButton?.ok).toBe(true);
    expect(m.updaterTrigger).toEqual({ ok: false, detail: "probe threw: boom" });
  });
});
