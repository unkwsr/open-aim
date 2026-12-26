/**
 * Coach side of the viewer window: loads a clip's round,
 * builds ClipTracks for every top clip of that match, opens the window and
 * stores "mark reviewed + note" (which clears the panel badge).
 *
 * Ports, wired in apps/coach at integration:
 *   ViewerDb     → T5 CoachDb (getClip / listClips / markReviewed have these shapes)
 *   ViewerSource → replay ingest of the kept Parquet + stored engagements (T3/T5)
 *   ViewerWindow → the Electron BrowserWindow (preload exposes ViewerHost)
 */
import { DEFAULT_CONFIG, DEFAULT_LOOK, type AiDrill, type Clip, type ClipStatus, type CoachConfig, type Engagement, type GameLook, type Replay, type ReplayMode, type ScreenRect, type WriteAck } from "@vaim-coach/contracts";
import { MarkReviewedRequest, ViewerPayload } from "@vaim-coach/viewer";
import { buildClipTrack, type ViewerMatch } from "./build-track.js";
import type { MinimapStore, ViewerLog } from "./minimaps.js";
import { clipAssets, type GameInstall } from "@vaim-coach/adapter-openvaim/clip-assets";
import { mistakesFor, mistakesOf } from "./mistakes.js";
import { deathsOf, momentOf } from "./moment.js";
import { povMatch } from "./pov-scene.js";
import { PovServer } from "./pov.js";

export interface ViewerDb {
  getClip(id: string): Promise<Clip | null>;
  listClips(q: { status?: ClipStatus | "all"; matchId?: string; limit?: number }): Promise<Clip[]>;
  markReviewed(clipId: string, note: string): Promise<Clip | null>;
  /** When given, watchMatch refuses unknown and not-yet-analysed matches before starting the player. */
  getReplay?(matchId: string): Promise<Replay | null>;
}

export interface ViewerMatchData {
  match: ViewerMatch;
  meSubject: string;
  eyeZ: number;
  headZ: number;
  engagements: Engagement[];
}

export interface ViewerSource {
  /** null when the match's Parquet is gone or unreadable. */
  loadMatch(matchId: string): Promise<ViewerMatchData | null>;
  /** Map name, without reading the match. */
  mapOf(matchId: string): Promise<string | null>;
}

export interface ViewerWindow {
  /** Show (or focus) the viewer window; its preload serves `load` with this payload. */
  show(payload: ViewerPayload): Promise<void>;
  /** Show the 3D player at this local address, on top of `over` (the game) when given. Returns how to close it. */
  showPov?(url: string, onClosed: () => void, over?: ScreenRect): Promise<() => void>;
}

export class ViewerError extends Error {
  constructor(
    readonly code: "not_found" | "no_data",
    message: string,
  ) {
    super(message);
    this.name = "ViewerError";
  }
}

export interface PovOptions {
  /** Where the game is, null when it is not installed. */
  game: () => Promise<GameInstall | null>;
  /** Built packages/viewer/dist/pov.js. */
  pageJs: () => Promise<string>;
  /** Crosshair, aspect ratio and gun position from openVaim's settings. */
  look?: () => GameLook;
}

export interface ViewerServiceOptions {
  db: ViewerDb;
  source: ViewerSource;
  window: ViewerWindow;
  minimaps?: MinimapStore | null;
  /** 3D clip player. Without it, without openVaim, or when it fails, Watch opens the minimap viewer. */
  pov?: PovOptions | null;
  config?: () => CoachConfig;
  /** Called after a clip is marked reviewed (refresh the panel badge). */
  onReviewed?: (clip: Clip) => void;
  /** "Train this" in the 3D player, on a clip or any other fight of the match; null is every death, or every mistake `mode` steps through. */
  onTrain?: (id: string | null, matchId: string, mode: ReplayMode) => Promise<void>;
  /** "Connect to Claude" in the 3D player: register Coach's MCP server with Claude (claude-connect.ts). */
  onClaude?: () => Promise<{ ok: boolean; message: string }>;
  log?: ViewerLog;
}

export class ViewerService {
  private readonly log: ViewerLog;
  private pov: { server: PovServer; hide: () => void } | null = null;
  constructor(private readonly o: ViewerServiceOptions) {
    this.log = o.log ?? (() => {});
  }

  /** "Watch" on a clip card: the whole match in 3D, starting at that clip. */
  async watch(clipId: string, over?: ScreenRect): Promise<void> {
    const clip = await this.o.db.getClip(clipId);
    if (!clip) throw new ViewerError("not_found", `clip ${clipId} not found`);
    await this.play(clip.matchId, clip, over);
  }

  /**
   * A match from the Replays home, in the mode picked there: every mistake or the three worst, one after the other,
   * or the whole match from round 1. Without a mode (an older page): the whole match at its first mistake, or
   * from round 1 when it has none. Without the 3D player it falls back to the minimap viewer, which needs a clip.
   */
  async watchMatch(matchId: string, over?: ScreenRect, mode?: ReplayMode): Promise<void> {
    const replay = await this.o.db.getReplay?.(matchId);
    if (replay === null) throw new ViewerError("not_found", `match ${matchId} not found`);
    if (replay && replay.status !== "done") throw new ViewerError("no_data", `match ${matchId} is not analysed yet (${replay.status})`);
    const clips = await this.o.db.listClips({ matchId, status: "all", limit: 50 });
    const first = [...clips].sort((a, b) => a.round - b.round || a.t_replay_ms - b.t_replay_ms || a.rank - b.rank)[0] ?? null;
    await this.play(matchId, first, over, mode);
  }

  /** `mode` given: the page starts where that mode starts, `clip` is only what the minimap fallback opens. */
  private async play(matchId: string, clip: Clip | null, over?: ScreenRect, mode?: ReplayMode): Promise<void> {
    const { pov, window } = this.o;
    const fallback = async (): Promise<void> => {
      if (!clip) throw new ViewerError("no_data", `match ${matchId} has no mistakes to show without the 3D player`);
      await this.open(clip.id);
    };
    const game = window.showPov ? await pov?.game() : null;
    if (!pov || !window.showPov || !game) return fallback();
    const { viewer } = this.o.config?.() ?? DEFAULT_CONFIG;
    const warn = (msg: string) => this.log("warn", "pov: assets", { msg });
    const map = await this.o.source.mapOf(matchId);
    let mapFiles: Record<string, string>;
    try {
      mapFiles = clipAssets(game, map ?? "", [], { agent: null, weapons: [] }, warn).files;
    } catch (e) {
      this.log("warn", "viewer: no 3D map, opening the minimap", { map, error: String(e) });
      return fallback();
    }
    const server = await PovServer.start({
      pageJs: await pov.pageJs(),
      log: this.log,
      setup: { look: pov.look?.() ?? DEFAULT_LOOK, speeds: viewer.speeds, files: Object.keys(mapFiles) },
      files: mapFiles,
      match: async () => {
        const { data, clips } = await this.match(matchId, clip);
        const { players, shots } = data.match;
        const me = players.find((p) => p.subject === data.meSubject);
        const own = { agent: me?.agent ?? null, weapons: shots.flatMap((s) => (s.subject === data.meSubject && s.weapon_name ? [s.weapon_name] : [])) };
        const assets = clipAssets(game, map ?? "", players.flatMap((p) => p.agent ?? []), own, warn);
        return { ...povMatch({ data, clips, startClipId: mode ? null : clip?.id ?? null, ...(mode ? { mode } : {}), viewer, assets }), files: assets.files };
      },
      onReviewed: async (id) => {
        const c = await this.o.db.getClip(id);
        await this.markReviewed({ clipId: id, note: c?.note ?? "" });
      },
      onTrain: async (id) => {
        if (!this.o.onTrain) throw new ViewerError("no_data", "training is not available");
        await this.o.onTrain(id, matchId, mode ?? "video");
      },
      ...(this.o.onClaude ? { onClaude: this.o.onClaude } : {}),
      onError: (e) => {
        this.log("warn", "viewer: 3D player failed, opening the minimap", { matchId, clipId: clip?.id ?? null, error: e.message });
        fallback().catch((x: unknown) => this.log("error", "viewer: minimap failed", { matchId, clipId: clip?.id ?? null, error: String(x) }));
      },
    });
    this.pov?.server.close();
    const now = { server, hide: () => {} };
    this.pov = now;
    now.hide = await window.showPov(server.url, () => server.close(), over);
    this.log("info", "viewer: 3D player opened", { matchId, clipId: clip?.id ?? null, mode: mode ?? null, overGame: !!over });
  }

  /** Closes the 3D player: a round started or Coach quits. */
  close(): void {
    this.pov?.hide();
    this.pov?.server.close();
    this.pov = null;
  }

  /** The fight behind a clip, fight or mistake id as a drill on the same map; null when it can't be rebuilt. */
  async moment(matchId: string, id: string): Promise<AiDrill | null> {
    const data = await this.o.source.loadMatch(matchId);
    if (!data) return null;
    // A death that is no clip is replayed from its last seconds, like "All my deaths"; it may have no fight at all.
    const e = mistakesOf(data, []).find((m) => m.id === id)?.fight ?? data.engagements.find((x) => x.id === id);
    return e ? momentOf(data, e) : null;
  }

  /**
   * Every death of the match as a drill, in order. Named by number only: the next match reuses them instead of filling
   * the lobby, and the name doesn't give away who is coming.
   */
  async deaths(matchId: string): Promise<AiDrill[]> {
    const data = await this.o.source.loadMatch(matchId);
    return data ? deathsOf(data).flatMap((d, i) => momentOf(data, d, `Death ${String(i + 1).padStart(2, "0")}`) ?? []) : [];
  }

  /** Every mistake `mode` steps through as a drill, in match order, named by number like the deaths. */
  async mistakes(matchId: string, mode: ReplayMode): Promise<AiDrill[]> {
    const data = await this.o.source.loadMatch(matchId);
    if (!data) return [];
    const clips = await this.o.db.listClips({ matchId, status: "all", limit: 50 });
    return mistakesFor(mode, mistakesOf(data, clips)).flatMap((m, i) => momentOf(data, m.clip ? data.engagements.find((e) => e.id === m.engagementId) ?? m.fight : m.fight, `Mistake ${String(i + 1).padStart(2, "0")}`) ?? []);
  }

  private async match(matchId: string, clip: Clip | null): Promise<{ data: ViewerMatchData; clips: Clip[] }> {
    const data = await this.o.source.loadMatch(matchId);
    if (!data) {
      this.log("warn", "viewer: match data unavailable", { matchId });
      throw new ViewerError("no_data", `replay data for ${matchId} is not available`);
    }
    const all = (await this.o.db.listClips({ matchId, status: "all", limit: 50 })).sort((a, b) => a.rank - b.rank);
    return { data, clips: !clip || all.some((c) => c.id === clip.id) ? all : [...all, clip] };
  }

  /** Minimap viewer at that clip; J/K moves through the match's other top clips. */
  async open(clipId: string): Promise<ViewerPayload> {
    const payload = await this.payload(clipId);
    await this.o.window.show(payload);
    this.log("info", "viewer: opened", { clipId, clips: payload.clips.length });
    return payload;
  }

  async payload(clipId: string): Promise<ViewerPayload> {
    const clip = await this.o.db.getClip(clipId);
    if (!clip) throw new ViewerError("not_found", `clip ${clipId} not found`);
    const { data, clips } = await this.match(clip.matchId, clip);
    const cfg = this.o.config?.() ?? DEFAULT_CONFIG;
    const tracks = [];
    for (const c of clips) {
      try {
        tracks.push(buildClipTrack({ ...data, clips, clip: c, viewer: cfg.viewer }));
      } catch (e) {
        // One bad clip must not block the others; the requested one is checked below.
        this.log("warn", "viewer: clip track failed", { clipId: c.id, error: String(e) });
      }
    }
    if (!tracks.some((t) => t.clip.id === clip.id)) throw new ViewerError("no_data", `clip ${clip.id} could not be built from the replay`);
    const minimaps = [];
    for (const map of new Set(tracks.map((t) => t.track.map))) {
      const m = await this.o.minimaps?.get(map).catch((e: unknown) => {
        this.log("warn", "viewer: minimap failed", { map, error: String(e) });
        return null;
      });
      if (m) minimaps.push(m);
    }
    return ViewerPayload.parse({
      clips: tracks,
      minimaps,
      startClipId: clip.id,
      review: Object.fromEntries(clips.map((c) => [c.id, { status: c.status, note: c.note }])),
      speeds: cfg.viewer.speeds,
      coneHalfAngleDeg: cfg.engagement.viewConeHalfAngleDeg,
    });
  }

  /** Window → Coach. Input is untrusted (renderer), so it is parsed. */
  async markReviewed(raw: unknown): Promise<WriteAck> {
    const req = MarkReviewedRequest.parse(raw);
    const clip = await this.o.db.markReviewed(req.clipId, req.note);
    if (!clip) throw new ViewerError("not_found", `clip ${req.clipId} not found`);
    this.log("info", "viewer: clip reviewed", { clipId: clip.id, note: req.note.length > 0 });
    this.o.onReviewed?.(clip);
    return { status: "applied", id: clip.id, inboxId: null };
  }
}
