/**
 * Coach composition root (Phase 4). Electron-free so the whole flow is testable in Node:
 * embed/host.ts passes the channel to the game's page and the viewer window; tests pass fakes.
 */
import { join } from "node:path";
import type { GameInstall } from "@vaim-coach/adapter-openvaim/clip-assets";
import { mapWalls } from "@vaim-coach/adapter-openvaim/map-walls";
import type { AiConnectResult, AiConnectState, AiConnectTarget, ClaudeConnectResult, CoachConfig, ImportPick, PanelState } from "@vaim-coach/contracts";
import type { ParserPack } from "@vaim-coach/replay";
import { ingestExport } from "@vaim-coach/replay";
import { startCoachData, type CoachData } from "../api/index.js";
import { fileLogger, type Logger } from "../api/log.js";
import type { CoachServices } from "../api/services.js";
import { resolvePaths, type CoachPaths } from "../db/paths.js";
import { MinimapStore } from "../viewer/minimaps.js";
import { ViewerService, type PovOptions, type ViewerWindow } from "../viewer/service.js";
import { agentNames } from "./agents.js";
import { ASK_AI, aiConnectState, connectAi, connectClaude, disconnectClaude } from "./claude-connect.js";
import { createAnalyzer, type MatchLoader } from "./analyzer.js";
import { CoachController } from "./controller.js";
import { createServices, type PageChannel } from "./services.js";
import { detectMe } from "./identity-detect.js";
import { ParserUpdater } from "./parser-updater.js";
import { loadConfig, loadIdentity, loadLook, loadParserPack, saveIdentity, saveLook } from "./settings.js";
import { createViewerSource } from "./viewer-source.js";

export interface StartCoachOptions {
  channel: PageChannel;
  viewerWindow: ViewerWindow;
  paths?: CoachPaths;
  log?: Logger;
  version?: string;
  /** Tests: synthetic vrfkit export + ingest. */
  loader?: MatchLoader;
  workerUrl?: URL;
  /** null disables minimaps (tests, offline). Default: valorant-api.com, cached in <home>/maps. */
  minimaps?: MinimapStore | null;
  /** 3D clip player. Omitted: minimap viewer only. */
  pov?: Omit<PovOptions, "look">;
  /**
   * "Connect to Claude": Coach's exe and the bundled MCP server (dist/mcp.mjs, unpacked). Omitted (tests, dev
   * without a build): connecting answers ok:false with what to do instead.
   */
  claude?: { exe: string; script: string };
  /** Coach's own updater (electron-updater in the packaged app). */
  coachUpdates?: { status(): PanelState["update"]["coach"]; check(): Promise<void> };
  /**
   * false (the game started Coach in the background): nothing is downloaded until the user imports replays or opens
   * Coach; see Coach.allowDownloads. Default true.
   */
  autoDownload?: boolean;
  /** Downloads just became allowed (once). */
  onDownloadsAllowed?: () => void;
  /** Parser pack auto-install. Default: from this repo's published releases; null disables (tests). */
  parser?: ParserUpdater | null;
  demosSettleMs?: number;
  analyzeWaitMs?: number;
  /** Replays home Import: Coach's own file/folder picker (Electron dialog). Omitted: Import answers "failed". */
  pickReplays?: (pick: ImportPick) => Promise<readonly string[] | null>;
}

export interface Coach {
  data: CoachData;
  services: CoachServices;
  controller: CoachController;
  viewer: ViewerService;
  paths: CoachPaths;
  /** "Connect to Claude" (tray, 3D player): registers the MCP server with Claude Desktop / Claude Code. */
  connectClaude(): Promise<ClaudeConnectResult>;
  disconnectClaude(): Promise<ClaudeConnectResult>;
  /** Settings "AI coach" in openVaim: Claude or ChatGPT (desktop, via the Codex config). */
  connectAi(target: AiConnectTarget): Promise<AiConnectResult>;
  aiState(): Promise<AiConnectState>;
  /** From now on Coach may install a newer replay reader by itself (no effect when it already may). */
  allowDownloads(): void;
  stop(): Promise<void>;
}

export async function startCoach(o: StartCoachOptions): Promise<Coach> {
  const paths = o.paths ?? resolvePaths();
  const log = o.log ?? fileLogger(paths.logs, "coach");

  // Re-read on every analysis so a PUUID or parser pack added while Coach runs is picked up.
  let config: CoachConfig = await loadConfig(paths, log);
  let meSubject: string | null = (await loadIdentity(paths, log)).meSubject;
  let pack: ParserPack | null = await loadParserPack(paths, log);
  const reload = async () => {
    config = await loadConfig(paths, log);
    meSubject = (await loadIdentity(paths, log)).meSubject;
    pack = await loadParserPack(paths, log);
  };

  const names = o.loader ? async () => ({}) : agentNames({ file: join(paths.home, "agents.json"), log });
  const loader: MatchLoader | undefined = o.loader;
  const ingest = loader
    ? (dir: string) => loader.ingest(dir)
    : async (dir: string) => ingestExport({ exportDir: dir, agentNames: await names() });
  const analyzer = createAnalyzer({
    paths,
    log,
    config: () => config,
    meSubject: () => meSubject,
    detectMe: async (subjects) => {
      const r = await detectMe(subjects, config.demos.folder ?? paths.demos);
      if (r.subject) log.info("identity found on this PC", { via: r.via });
      return r.subject;
    },
    rememberMe: async (subject) => {
      meSubject = subject;
      await saveIdentity(paths, { meSubject: subject });
    },
    parserPack: () => pack,
    ...(o.pov ? { walls: mapWallsFrom(o.pov.game, log) } : {}),
    ...(loader ? { loader } : { ingest }),
    ...(o.workerUrl ? { workerUrl: o.workerUrl } : {}),
  });

  let data: CoachData | null = null;
  let controller: CoachController | null = null;
  let look = await loadLook(paths, log);
  const services = createServices({
    channel: o.channel,
    config: () => config,
    db: () => data?.db ?? null,
    analyze: async (file, db) => {
      await reload();
      await analyzer(file, db); // the controller hears from ops when it ended
    },
  });

  data = await startCoachData({
    services,
    paths,
    log,
    ...(o.version ? { version: o.version } : {}),
    ...(o.demosSettleMs === undefined ? {} : { demosSettleMs: o.demosSettleMs }),
    ...(o.analyzeWaitMs === undefined ? {} : { analyzeWaitMs: o.analyzeWaitMs }),
  });
  const { db, ops } = data;

  const claude = (connect: boolean) => async (): Promise<ClaudeConnectResult> => {
    if (!o.claude) {
      log.warn("connect to claude: no MCP server in this build");
      return { ok: false, message: "This copy can't be connected to Claude. Install the game with its setup file, then try again.", clients: [] };
    }
    return (connect ? connectClaude : disconnectClaude)({ ...o.claude, log });
  };
  const ai = {
    connect: async (target: AiConnectTarget): Promise<AiConnectResult> =>
      o.claude ? connectAi({ ...o.claude, log }, target) : { target, ...(await claude(true)()) },
    state: async (): Promise<AiConnectState> =>
      o.claude ? aiConnectState({ ...o.claude, log }) : { clients: [], command: null, ask: ASK_AI },
  };

  const viewerLog = (level: "info" | "warn" | "error", msg: string, d?: Record<string, unknown>) => log[level](msg, d);
  const minimaps = o.minimaps === undefined ? new MinimapStore({ dir: `${paths.home}/maps`, log: viewerLog }) : o.minimaps;
  const source = createViewerSource({ paths, db, ingest, meSubject: () => meSubject });
  const viewer = new ViewerService({
    db,
    source,
    pov: o.pov ? { ...o.pov, look: () => look } : null,
    window: o.viewerWindow,
    minimaps,
    config: () => config,
    onReviewed: () => void controller?.refreshAll(),
    onTrain: async (id, matchId, mode) => {
      if (!o.channel.attached() || !(await (id === null ? controller?.trainDeaths(matchId, mode) : controller?.train(id, matchId)))?.playlist) throw new Error("openVaim is not running");
      viewer.close();
    },
    onClaude: claude(true),
    log: viewerLog,
  });

  controller = new CoachController({
    channel: o.channel,
    data,
    services,
    viewer,
    log,
    ui: () => config.ui,
    ai,
    ...(o.pickReplays ? { pickReplays: o.pickReplays } : {}),
    onImport: () => allowDownloads(),
    onRound: (playing) => ops.hold(playing),
    matches: {
      ...(minimaps ? { map: (raw: string) => minimaps.info(raw) } : {}),
      agents: names,
    },
    onLook: (l) => {
      look = l;
      return saveLook(paths, l);
    },
    updates: {
      coach: () => o.coachUpdates?.status() ?? "current",
      parser: () => (pack ? "current" : "waiting"),
      checkCoach: async () => {
        await Promise.all([o.coachUpdates?.check(), refreshParser()]);
      },
    },
  });
  controller.start();
  const trainer = controller;
  data.ops.setTrainer({ fight: (id, matchId) => trainer.train(id, matchId), deaths: (matchId) => trainer.trainDeaths(matchId) });

  // Parser pack: install/update in the background, then retry replays that were waiting for it.
  const parser = o.parser === undefined ? new ParserUpdater({ paths, log }) : o.parser;
  let parserTag: string | null = null;
  async function refreshParser(): Promise<void> {
    if (!parser) return;
    const st = await parser.ensure();
    if (st.status !== "current" || st.tag === parserTag) return;
    parserTag = st.tag;
    pack = await loadParserPack(paths, log);
    if (!pack) return;
    log.info("parser pack ready, retrying waiting replays", { tag: st.tag });
    await data?.ops.retryWaiting();
  }
  let mayDownload = false;
  function allowDownloads(): void {
    if (mayDownload) return;
    mayDownload = true;
    o.onDownloadsAllowed?.();
    void refreshParser().catch((e: unknown) => log.warn("parser check failed", { error: String(e) }));
  }
  if (o.autoDownload !== false) allowDownloads();
  await data.ops.resume().catch((e: unknown) => log.error("unfinished replays not resumed", { error: String(e) }));
  void controller.importQueued();
  // Until a pack is installed, look again now and then: a pack published while Coach sits in the tray is picked up.
  const parserTimer = setInterval(() => {
    if (!pack && mayDownload) void refreshParser().catch((e: unknown) => log.warn("parser check failed", { error: String(e) }));
  }, PARSER_RETRY_MS);
  parserTimer.unref();

  const ctl = controller;
  const d = data;
  log.info("coach started", { version: o.version ?? null, home: paths.home, parserPack: !!pack, meSubject: !!meSubject });

  return {
    data: d,
    services,
    controller: ctl,
    viewer,
    paths,
    connectClaude: claude(true),
    disconnectClaude: claude(false),
    connectAi: ai.connect,
    aiState: ai.state,
    allowDownloads,
    async stop() {
      clearInterval(parserTimer);
      ctl.stop();
      viewer.close();
      await d.stop();
    },
  };
}

/** Map collision from the openVaim install for line of sight, read once per map. A missing install or map is not cached. */
function mapWallsFrom(game: () => Promise<GameInstall | null>, log: Logger): (map: string) => Promise<Float32Array | null> {
  const cache = new Map<string, Float32Array>();
  return async (map) => {
    const key = map.toLowerCase();
    const hit = cache.get(key);
    if (hit) return hit;
    const install = await game();
    if (!install) return null;
    const walls = await mapWalls(install, map);
    if (!walls) {
      log.info("no map collision in openVaim, using the walk grid", { map });
      return null;
    }
    cache.set(key, walls);
    return walls;
  };
}

export { CoachController, TRAIN_PLAYLIST, type UpdateStatus } from "./controller.js";
export { createServices, type PageChannel } from "./services.js";
export { createAnalyzer, exportDirFor, type MatchLoader } from "./analyzer.js";
const PARSER_RETRY_MS = 6 * 3_600_000;

export { ParserUpdater, ParserPackManifest } from "./parser-updater.js";
export { detectMe } from "./identity-detect.js";
export { connectClaude, disconnectClaude, connectAi, connectAll, disconnectAll, refreshAi, aiConnectState, claudeDesktopDirs, mcpLaunch, ASK_CLAUDE, ASK_AI, type ClaudeConnectOptions } from "./claude-connect.js";
export { loadConfig, loadIdentity, saveIdentity, loadParserPack, identityPath, parserPackPath } from "./settings.js";
