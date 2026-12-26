import { mkdtemp, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { pathToFileURL } from "node:url";
import { build } from "esbuild";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { analyzeMatch } from "../src/analyze.js";
import { analyzeInWorker } from "../src/run-in-worker.js";
import { ME, standardMatch } from "./synth.js";

// Coach bundles src/worker.ts with esbuild; the test does the same.
describe("analyzeInWorker", () => {
  let dir: string;
  let url: URL;
  beforeAll(async () => {
    dir = await mkdtemp(join(tmpdir(), "replay-worker-"));
    const outfile = join(dir, "worker.mjs");
    await build({ entryPoints: [join(import.meta.dirname, "../src/worker.ts")], bundle: true, platform: "node", format: "esm", outfile, logLevel: "silent" });
    url = pathToFileURL(outfile);
  });
  afterAll(() => rm(dir, { recursive: true, force: true }));

  it("gives the same result as the in-process analysis", async () => {
    const input = { match: standardMatch(), meSubject: ME, now: 7 };
    const r = await analyzeInWorker(input, { workerUrl: url });
    expect(r.ok).toBe(true);
    if (r.ok) expect(r.result).toEqual(analyzeMatch(input));
  });

  it("turns a crash into an error result", async () => {
    const r = await analyzeInWorker({ match: null as never, meSubject: ME }, { workerUrl: url });
    expect(r.ok).toBe(false);
  });

  it("times out", async () => {
    const big = standardMatch();
    const r = await analyzeInWorker({ match: big, meSubject: ME }, { workerUrl: url, timeoutMs: 1 });
    expect(r).toEqual({ ok: false, error: "analysis timed out" });
  });
});
