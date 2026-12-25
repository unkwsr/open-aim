import { describe, expect, it } from "vitest";
/* eslint-disable @typescript-eslint/no-non-null-assertion -- test lookups on a known fixture */
import { build } from "esbuild";
import { fileURLToPath } from "node:url";

describe("package entry", () => {
  it("imports in Node with no DOM side effects (Coach imports OPENVAIM_ORIGINS)", async () => {
    const mod = await import("../src/index.js");
    expect(mod.OPENVAIM_ORIGINS).toContain("http://localhost:8000");
    expect("document" in globalThis).toBe(false);
  });
});

describe("in-page bundle", () => {
  it("is a small zero-dep IIFE (no zod)", async () => {
    const out = await build({
      entryPoints: [fileURLToPath(new URL("../src/page.ts", import.meta.url))],
      bundle: true, format: "iife", platform: "browser", target: "chrome120", minify: true, write: false, metafile: true,
    });
    const bytes = out.outputFiles[0]!.contents.length;
    const { FONTS_CSS } = await import("@vaim-coach/ui-theme/fonts");
    // Bundled fonts (OFL, base64 woff2) have their own budget; the rest is ~50 KB of code plus static CSS parsed once per page.
    expect(FONTS_CSS.length).toBeLessThan(120 * 1024);
    expect(bytes - FONTS_CSS.length).toBeLessThan(304 * 1024); // v3 kit furniture + full-screen Coach panel + replay import + aim telemetry + Settings AI section
    expect(Object.keys(out.metafile.inputs).some((f) => f.includes("zod"))).toBe(false);
  });
});

describe("skin stylesheet", () => {
  it("stays within its budget", async () => {
    const { SKIN_CSS } = await import("../src/hooks/skin/index.js");
    expect(SKIN_CSS.length).toBeLessThan(160 * 1024);
  });
});
