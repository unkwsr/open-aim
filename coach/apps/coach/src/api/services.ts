/**
 * Ports the Local API calls into. Other tracks implement them; apps/coach wires them:
 *   analyzeReplay            → packages/replay (T3), off the request path
 *   buildDrill / buildPlaylist / buildWarmup → packages/drills (T4), validated, `AI · ` named
 *   write* / startPlaylist / listDrills / features → bridge + adapter (T1/T2)
 * Throw `UnavailableError` when openVaim isn't attached or the feature's probe failed.
 */
import type { AiDrill, AiPlaylist, CoachConfig, DrillRef, DrillTemplate, FeatureMatrix, MetricComparison, PlaylistStep, UndoSnapshot, WarmupFocus, WeaknessReport } from "@vaim-coach/contracts";
import type { CoachDb, ReplayFile } from "../db/database.js";

export class UnavailableError extends Error {
  override name = "UnavailableError";
}

export interface CoachServices {
  config(): CoachConfig;
  features(): FeatureMatrix;
  openVaimAttached(): boolean;
  /** Convert + analyse one file. Report progress with db.setFileStatus, finish with db.saveAnalysis. */
  analyzeReplay(file: ReplayFile, db: CoachDb): Promise<void>;
  /** Drills currently in openVaim (user's + ours). */
  listDrills(): Promise<DrillRef[]>;
  buildDrill(template: DrillTemplate, params: Record<string, string | number | boolean>): Promise<AiDrill>;
  buildPlaylist(name: string, steps: PlaylistStep[]): Promise<AiPlaylist>;
  buildWarmup(input: { focus: WarmupFocus; lastReport: WeaknessReport | null; metrics: MetricComparison[] }): Promise<AiPlaylist>;
  /** Write into openVaim; returns the undo snapshot taken before the write. */
  writeDrill(drill: AiDrill): Promise<UndoSnapshot>;
  writePlaylist(playlist: AiPlaylist): Promise<UndoSnapshot>;
  startPlaylist(id: string): Promise<void>;
}
