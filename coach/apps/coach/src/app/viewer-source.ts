/** ViewerSource (T6 port): rebuilds a match from its kept Parquet export plus what DuckDB stored. */
import { existsSync } from "node:fs";
import { resolveIdentity, type MatchData } from "@vaim-coach/replay";
import type { CoachDb } from "../db/database.js";
import type { CoachPaths } from "../db/paths.js";
import type { ViewerMatchData, ViewerSource } from "../viewer/service.js";
import { exportDirFor } from "./analyzer.js";

export function createViewerSource(o: {
  paths: CoachPaths;
  db: CoachDb;
  ingest: (exportDir: string) => Promise<MatchData>;
  meSubject: () => string | null;
}): ViewerSource {
  return {
    mapOf: async (matchId) => (await o.db.getReplay(matchId))?.map ?? null,
    async loadMatch(matchId): Promise<ViewerMatchData | null> {
      const replay = await o.db.getReplay(matchId);
      if (!replay?.sourceSha256) return null;
      const dir = exportDirFor(o.paths, replay.sourceSha256);
      if (!existsSync(dir)) return null;
      const [match, cal, engagements] = await Promise.all([
        o.ingest(dir),
        o.db.getCalibration(matchId),
        o.db.listEngagements({ matchId, limit: 10_000 }),
      ]);
      const meSubject = o.meSubject();
      if (!cal || !meSubject) return null;
      // The export has no team ids; without them every teammate would be drawn as an enemy.
      const id = resolveIdentity(match, meSubject);
      const players = id.ok ? match.players.map((p) => ({ ...p, team: id.teamOf.get(p.subject) ?? p.team })) : match.players;
      return { match: { ...match, players }, meSubject, eyeZ: cal.eyeOffset[2], headZ: cal.headOffsetStanding[2], engagements };
    },
  };
}
