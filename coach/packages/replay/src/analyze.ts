import type { Baseline, Calibration as CalibrationRow, Clip, CoachConfig, Engagement, WeaknessReport } from "@vaim-coach/contracts";
import { calibrate, calibrationContract, type Calibration } from "./calibration.js";
import { detectEngagements } from "./engagements.js";
import { resolveIdentity } from "./identity.js";
import type { MatchData } from "./ingest/types.js";
import { buildReport, toClips, type ReportMeta } from "./report.js";
import { computeBaseline, pickTop, scoreEngagement, type ScoredEngagement } from "./scoring.js";
import { toSettings } from "./settings.js";
import { buildTracks } from "./tracks.js";

export interface AnalyzeInput {
  match: MatchData;
  /** My account subject (PUUID). Coach resolves it from the configured Riot ID. */
  meSubject: string | null;
  /** My previous engagements, oldest → newest (Coach reads them from DuckDB). */
  history?: Engagement[];
  config?: CoachConfig;
  /** Timestamp stored on the baseline. Passed in so the analysis stays pure. */
  now?: number;
  meta?: ReportMeta;
  /**
   * Map collision for line of sight: triangles, 9 numbers each (replay cm, Z up).
   * Coach reads them from the openVaim install; missing = the 2D walk-grid check.
   */
  walls?: Float32Array | null;
}

export type AnalyzeResult =
  | {
      status: "ok";
      calibration: Calibration;
      calibrationRow: CalibrationRow;
      engagements: Engagement[];
      scored: ScoredEngagement[];
      baseline: Baseline;
      clips: Clip[];
      report: WeaknessReport;
    }
  | {
      status: "identity_unresolved";
      reason: "me_not_in_match" | "me_not_configured";
      candidates: { subject: string; agent: string | null }[];
    };

/**
 * identity → calibrate → engagements/metrics → baseline → score → top N → report.
 * Pure: same input, same output. No I/O, no clock, no randomness.
 */
export function analyzeMatch(input: AnalyzeInput): AnalyzeResult {
  const cfg = toSettings(input.config);
  const { match } = input;
  const id = resolveIdentity(match, input.meSubject);
  if (!id.ok) return { status: "identity_unresolved", reason: id.reason, candidates: id.candidates };

  const tracks = buildTracks(match);
  const calibration = calibrate(match, tracks, id.me);
  const engagements = detectEngagements(match, tracks, id, calibration, cfg, input.walls).map((d) => d.engagement);
  const baseline = computeBaseline([...(input.history ?? []), ...engagements], cfg, input.now ?? 0);
  const scored = engagements.map((e) => scoreEngagement(e, baseline, cfg));
  const top = pickTop(scored, cfg.report.topClips);
  const myAgent = match.players.find((p) => p.subject === id.me)?.agent ?? null;
  const report = buildReport(match, engagements, baseline, top, { myAgent, ...input.meta });
  return {
    status: "ok",
    calibration,
    calibrationRow: calibrationContract(match.match_id, calibration),
    engagements,
    scored,
    baseline,
    clips: toClips(top),
    report,
  };
}
