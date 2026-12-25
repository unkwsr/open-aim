import { mkdirSync, mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { AI_PREFIX, DEFAULT_CONFIG, type AiDrill, type AiPlaylist, type CoachConfig, type DrillRef } from "@vaim-coach/contracts";
import type { AnalysisResult, ReplayFile } from "../src/db/database.js";
import { resolvePaths, type CoachPaths } from "../src/db/paths.js";
import { UnavailableError, type CoachServices } from "../src/api/services.js";

export function tempPaths(): { paths: CoachPaths; cleanup: () => void } {
  const root = mkdtempSync(join(tmpdir(), "coach-t5-"));
  const paths = resolvePaths({ VAIM_COACH_HOME: join(root, "VaimCoach"), VAIM_DEMOS_DIR: join(root, "Demos") });
  mkdirSync(paths.demos, { recursive: true });
  return { paths, cleanup: () => rmSync(root, { recursive: true, force: true }) };
}

export const MATCH = "match-0001";

export function analysis(matchId = MATCH, sha: string | null = null, playedAt = 1_766_000_000_000): AnalysisResult {
  const metrics = { xhair_yaw_err: 12, xhair_pitch_err: -2, flick_err: 3, overshoot: 0, t_first_shot: 410, t_first_dmg: 520, moving_shot_share: 0.2, off_head_share: 0.25, settle_ms: 180 };
  const engagements = [1, 2, 3].map((i) => ({
    id: `${matchId}-e${i}`, matchId, round: i + 3, enemyGuid: `g${i}`, enemyAgent: "Jett", weapon: "Vandal",
    firstSightMs: 40_000, firstShotMs: 40_400, firstDmgMs: 40_500, endMs: 42_000, replayMs: 900_000 + i,
    metrics: { ...metrics, xhair_yaw_err: 10 + i }, firstBullet: "body" as const, outcome: "lost" as const,
  }));
  const dominants = ["xhair_yaw_err", "overshoot", "t_first_shot"] as const;
  const clips = engagements.map((e, i) => ({
    id: `${matchId}-c${i + 1}`, matchId, engagementId: e.id, score: 3 - i * 0.5, rank: i + 1,
    round: e.round, t_round: `0:4${i}`, t_replay_ms: e.replayMs, enemy_agent: "Jett", weapon: "Vandal",
    dominant: dominants[i] ?? "xhair_yaw_err", value: 12, z: 2.5, outcome: "lost" as const, line: `R${e.round} 0:4${i} · crosshair 12° left of Jett's peek · lost`,
  }));
  return {
    replay: {
      matchId, sourcePath: "C:/Demos/x.vrf", sourceSha256: sha, status: "done", statusDetail: null, gameBuild: "11.08",
      map: "Ascent", mode: "Competitive", playedAt, addedAt: playedAt, analyzedAt: playedAt, score: "13-9", rounds: 22,
    },
    players: [{ matchId, characterNetGuid: "me", subject: null, riotId: "Player#0000", agent: "Reyna", team: "Blue", isMe: true }],
    calibration: null,
    engagements,
    clips,
    report: {
      version: 1,
      match: { matchId, map: "Ascent", mode: "Competitive", agent: "Reyna", score: "13-9", playedAt, engagements: 3 },
      metrics: [{ metric: "xhair_yaw_err", median: 11, baseline: 6, n: 3, provisional: true }],
      bias: { yawMeanDeg: 4.2, pitchMeanDeg: 1.1, text: "you sit left / low" },
      clips: clips.map(({ matchId: _m, engagementId: _e, score: _s, rank: _r, ...c }) => c),
    },
    baseline: { updatedAt: playedAt, metrics: [{ metric: "xhair_yaw_err", median: 6, mad: 2, n: 3, provisional: true }] },
  };
}

export const aiDrill = (code = "abcdef0123456789", name = `${AI_PREFIX}Micro flick`): AiDrill => ({
  item: { name, description: "generated", type: "basic", mapId: null, shareCode: code, sceneKey: `set-${code}`, sort: 900 },
  scene: { shareCode: code, doc: { blocks: [] }, schemaVersion: 2 },
});

/** Stand-in for the replay / drills / bridge tracks. */
export function fakeServices(opts: { attached?: boolean; analyze?: "ok" | "fail" | "parser" | "slow"; config?: Partial<CoachConfig> } = {}) {
  let attached = opts.attached ?? true;
  const written: (AiDrill | AiPlaylist)[] = [];
  const started: string[] = [];
  let n = 0;
  const need = () => {
    if (!attached) throw new UnavailableError("openVaim is not attached");
  };
  const snap = (kind: "drill" | "playlist", targetId: string, targetName: string) => ({
    id: `undo-${++n}`, at: 1, kind, op: "create" as const, targetId, targetName, before: null, after: { targetId },
  });
  const services: CoachServices = {
    config: () => ({ ...DEFAULT_CONFIG, ...opts.config }),
    features: () => (attached ? { playlistsWrite: { ok: true, detail: "ok" } } : {}),
    openVaimAttached: () => attached,
    async analyzeReplay(file: ReplayFile, db) {
      await db.setFileStatus(file.sha256, "converting");
      if (opts.analyze === "fail") throw new Error("vrfkit crashed");
      if (opts.analyze === "parser") return db.setFileStatus(file.sha256, "waiting_for_parser", "build 11.09 unsupported");
      if (opts.analyze === "slow") await new Promise((r) => setTimeout(r, 300));
      await db.saveAnalysis(analysis(`m-${file.sha256.slice(0, 8)}`, file.sha256));
    },
    async listDrills(): Promise<DrillRef[]> {
      need();
      return [
        { code: "user-drill", name: "My drill", type: "basic", mapId: null, ai: false },
        ...written.filter((w): w is AiDrill => "item" in w).map((d) => ({ code: d.item.shareCode, name: d.item.name, type: d.item.type, mapId: null, ai: true })),
      ];
    },
    buildDrill: async (template) => aiDrill(String(++n).padStart(16, "0"), `${AI_PREFIX}${template}`),
    buildPlaylist: async (name, steps) => ({ id: `pl-${++n}`, name: `${AI_PREFIX}${name}`, items: steps, opts: {} }),
    buildWarmup: async ({ focus }) => ({ id: `wu-${++n}`, name: `${AI_PREFIX}Warmup ${focus}`, items: [{ code: "abcd1234", rounds: 2 }], opts: {} }),
    async writeDrill(d) {
      need();
      written.push(d);
      return snap("drill", d.item.shareCode, d.item.name);
    },
    async writePlaylist(p) {
      need();
      written.push(p);
      return snap("playlist", p.id, p.name);
    },
    async startPlaylist(id) {
      need();
      started.push(id);
    },
  };
  return { services, written, started, setAttached: (v: boolean) => (attached = v) };
}
