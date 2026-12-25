import { describe, expect, it } from "vitest";
import { DEFAULT_CONFIG } from "@vaim-coach/contracts";
import { PACKAGE } from "../src/index.js";

describe("coach", () => {
  it("can import contracts", () => {
    expect(PACKAGE).toBe("coach");
    expect(DEFAULT_CONFIG.schemaVersion).toBe(1);
  });
});
