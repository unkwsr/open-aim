/** T3 Replay core. Owner: packages/replay. Pure, deterministic, no LLM. */
export const PACKAGE = "replay";

export type { MatchData, MovementRow, DamageEvent, ShotEvent, RoundInfo, PlayerInfo, Vec3 } from "./ingest/types.js";
export { analyzeMatch, type AnalyzeInput, type AnalyzeResult } from "./analyze.js";
export { analyzeInWorker, type WorkerOutcome } from "./run-in-worker.js";
export { exportReplay, sha256File, ParserPack, DERIVED, type ExportStatus, type ExportOptions } from "./vrfkit/runner.js";
export { runChild, type ChildResult, type ChildOptions } from "./vrfkit/child.js";
export { ingestExport, mapName, type IngestOptions } from "./ingest/parquet.js";
export { resolveIdentity, type IdentityResult } from "./identity.js";
export { matchScore, type MatchScore } from "./score.js";
export { calibrate, calibrationContract, type Calibration } from "./calibration.js";
export { detectEngagements, type Detected } from "./engagements.js";
export { computeBaseline, scoreEngagement, pickTop, zScore, type ScoredEngagement } from "./scoring.js";
export { buildReport, clipLine, biasText, toClips, toClipSummary, fmtRoundTime, type ReportMeta } from "./report.js";
export { aimError, wrapDeg, lookAngles, signedPitch } from "./geometry.js";
export { INTERNAL } from "./settings.js";
export { Walls } from "./raycast.js";
