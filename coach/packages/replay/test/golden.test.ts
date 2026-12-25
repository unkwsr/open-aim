/**
 * Golden tests on your own replays (local only, git-ignored; see README.md).
 *
 *   fixtures/replays/<matchId>.vrf
 *   fixtures/expected/<matchId>.private.json   { riotId, subject, gameBuild, knownKill: { round, tRoundMs, victimAgent, crosshair } }
 *   fixtures/expected/<matchId>.report.private.json   written on the first run; review it, then it is the golden file
 *
 * Needs VAIM_PARSER_PACK = path to a ParserPack JSON (vrfkit.exe + SHA-256, python, vrfkit tools dir).
 * With no replays present the suite is skipped.
 */
import { existsSync } from "node:fs";
import { mkdir, readFile, readdir, writeFile } from "node:fs/promises";
import { join, resolve } from "node:path";
import { estimateTokens } from "@vaim-coach/contracts";
import { describe, expect, it } from "vitest";
import { z } from "zod";
import { analyzeMatch } from "../src/analyze.js";
import { ingestExport } from "../src/ingest/parquet.js";
import { ParserPack, exportReplay, sha256File } from "../src/vrfkit/runner.js";

const ROOT = resolve(import.meta.dirname, "../../../fixtures");
const REPLAYS = join(ROOT, "replays");
const EXPECTED = join(ROOT, "expected");
/** Export cache, inside the git-ignored replays folder. */
const CACHE = join(REPLAYS, ".cache");

const Expected = z.object({
  riotId: z.string(),
  /** Account subject (PUUID) for riotId: the replay carries subjects, not Riot IDs. */
  subject: z.string(),
  gameBuild: z.string().optional(),
  knownKill: z.object({
    round: z.number().int(),
    tRoundMs: z.number(),
    victimAgent: z.string(),
    crosshair: z.enum(["left", "right"]),
  }),
});

const replays = existsSync(REPLAYS) ? (await readdir(REPLAYS)).filter((f) => f.endsWith(".vrf")).sort() : [];

describe.skipIf(replays.length === 0)("golden replays", () => {
  it("has at least 3 replays (T3 done-when)", () => {
    expect(replays.length).toBeGreaterThanOrEqual(3);
  });

  for (const file of replays) {
    const matchId = file.replace(/\.vrf$/, "");
    it(`${matchId}: sign test, report budget, golden report`, { timeout: 600_000 }, async () => {
      const packPath = process.env["VAIM_PARSER_PACK"];
      if (!packPath) throw new Error("set VAIM_PARSER_PACK to a parser pack JSON to run golden tests");
      const pack = ParserPack.parse(JSON.parse(await readFile(packPath, "utf8")));
      const expected = Expected.parse(JSON.parse(await readFile(join(EXPECTED, `${matchId}.private.json`), "utf8")));

      const vrf = join(REPLAYS, file);
      const outDir = join(CACHE, `${matchId}-${(await sha256File(vrf)).slice(0, 12)}`);
      if (!existsSync(join(outDir, "player_profiles.json"))) {
        const r = await exportReplay({ vrfPath: vrf, outDir, pack });
        expect(r, JSON.stringify(r)).toMatchObject({ status: "ok" });
      }
      const match = await ingestExport({ exportDir: outDir, matchId });
      if (expected.gameBuild) expect(match.build).toBe(expected.gameBuild);

      const result = analyzeMatch({ match, meSubject: expected.subject });
      if (result.status !== "ok") throw new Error(`identity unresolved: ${JSON.stringify(result)}`);

      // Sign test: the known kill's first-sight yaw error has the sign you remember.
      const k = expected.knownKill;
      const kill = result.engagements
        .filter((e) => e.round === k.round && e.outcome === "won")
        .sort((a, b) => Math.abs(a.endMs - k.tRoundMs) - Math.abs(b.endMs - k.tRoundMs))[0];
      expect(kill, `no won engagement in round ${k.round}`).toBeDefined();
      expect(Math.abs((kill?.endMs ?? 0) - k.tRoundMs)).toBeLessThan(3000);
      const yaw = kill?.metrics.xhair_yaw_err ?? 0;
      expect(yaw > 0 ? "left" : "right").toBe(k.crosshair);

      expect(estimateTokens(result.report)).toBeLessThanOrEqual(600);

      const goldenPath = join(EXPECTED, `${matchId}.report.private.json`);
      if (!existsSync(goldenPath)) {
        await mkdir(EXPECTED, { recursive: true });
        await writeFile(goldenPath, `${JSON.stringify(result.report, null, 2)}\n`);
        console.warn(`wrote ${goldenPath}: review it, it is now the golden report`);
      } else {
        expect(result.report).toEqual(JSON.parse(await readFile(goldenPath, "utf8")));
      }
    });
  }
});
