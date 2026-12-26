// Bridge runtime: parses CoachToPage, gates every op on its feature probe, replies with "ack",
// queues outgoing messages while the pointer is locked (README.md rule 6). Knows nothing about openVaim:
// everything it touches in the game goes through hooks/.
import { BRIDGE_PROTOCOL } from "./constants.js";
import type { CoachToPage, Feature, FeatureMatrix, ImportPick, MatchSummary, PageToCoach, PanelState, ReplayProgress } from "@vaim-coach/contracts";
import { checkCoachToPage } from "./validate.js";
import { HOOKS } from "./hooks/index.js";
import { probeAll } from "./features.js";
import { isLocked, onRoundChange, onUnlock, watchPage } from "./hooks/page-watch.js";
import { inRound, isStudioPage, screenRect } from "./hooks/page.js";
import { ensureButton, mountLobbyButton, setBadge, setButtonState } from "./hooks/lobby-button.js";
import { panelHost, panelTop, watchPanelVisibility } from "./hooks/panel.js";
import { listResults, onRound } from "./hooks/round-history.js";
import { listAimRounds, onAimRound } from "./hooks/aim-telemetry.js";
import { listPlaylists, writePlaylist, deletePlaylist, resumeStart, startPlaylist } from "./hooks/playlists.js";
import { listDrills, writeDrill, deleteDrill } from "./hooks/drills.js";
import { readLook } from "./hooks/game-look.js";
import { triggerUpdate, updaterInfo } from "./hooks/updater.js";
import { applySkin, dropSkin } from "./hooks/skin.js";
import { mountCollectionOverview } from "./hooks/collection-overview.js";
import { mountBackNav } from "./hooks/back-nav.js";
import { coachShown, nativeUi, watchCoachShown, watchNative } from "./hooks/native.js";
import { dropTheme } from "./theme.js";
import { mountSettingsSection, setConnectResult, setConnectState } from "./hooks/settings-section.js";
import { mountReplaysEntry, nativeReplays, replaysArt, replaysStage, setReplaysActive, setReplaysSummary, type NativeReplays } from "./hooks/replays-home.js";
import { ensureStyles } from "./ui/styles.js";
import { createPanel, type PanelAction, type PanelView } from "./ui/panel-view.js";
import { createReplays, type ReplaysView } from "./ui/replays-view.js";
import { AdapterError } from "./errors.js";

export const ADAPTER_VERSION = "0.1.0";
const OUTBOX_MAX = 200;
const REPROBE_MS = 1000;

type Out = PageToCoach extends infer M ? (M extends PageToCoach ? Omit<M, "v" | "id"> : never) : never;

export interface RuntimeOptions {
  /** Delivers one JSON message to Coach; returns false if the binding is not there (yet). */
  send: (json: string) => boolean;
  url?: string;
  /** Is Coach still connected (its binding there)? Default: yes. A page's own Replays screen asks when it opens. */
  connected?: () => boolean;
}

export interface Runtime {
  receive(message: unknown): Promise<void>;
  features(): FeatureMatrix;
  flush(): void;
  dispose(): void;
}

let seq = 0;
const newId = () => `p${Date.now().toString(36)}-${(++seq).toString(36)}`;
const errText = (e: unknown) => (e instanceof AdapterError ? e.message : `failed: ${e instanceof Error ? e.message : String(e)}`).slice(0, 500);

export function createRuntime(options: RuntimeOptions): Runtime {
  const outbox: string[] = [];
  let matrix: FeatureMatrix = {};
  let panel: PanelView | null = null;
  /** The last panelState from Coach: a panel built later (Coach turned on in a native page's settings) starts with it. */
  let lastState: PanelState | null = null;
  let replays: ReplaysView | null = null;
  /** The last matchList from Coach (null until the first one). */
  let matches: MatchSummary[] | null = null;
  /** The last replayProgress from Coach (null until the first one). */
  let progress: ReplayProgress | null = null;
  /** The page's own Replays screen (vAim main menu) once Coach is connected to it, and how to let go of it. */
  let host: NativeReplays | null = null;
  let hostOff: (() => void) | null = null;
  const disposers: (() => void)[] = [];

  function flush(): void {
    while (outbox.length && !isLocked()) {
      const next = outbox[0];
      if (next === undefined || !options.send(next)) return;
      outbox.shift();
    }
  }

  let alive = true;
  /** Queues a message for Coach; returns its envelope id (null once disposed). */
  function post(message: Out): string | null {
    if (!alive) return null;
    const id = newId();
    outbox.push(JSON.stringify({ v: BRIDGE_PROTOCOL, id, ...message }));
    if (outbox.length > OUTBOX_MAX) outbox.splice(0, outbox.length - OUTBOX_MAX);
    flush();
    return id;
  }

  const log = (level: "debug" | "info" | "warn" | "error", msg: string) => post({ type: "log", level, msg: msg.slice(0, 2000) });

  function reprobe(force = false): FeatureMatrix {
    const next = probeAll(HOOKS);
    if (force || JSON.stringify(next) !== JSON.stringify(matrix)) { matrix = next; post({ type: "features", features: matrix }); }
    return matrix;
  }

  let lastLook = "";
  function sendLook(): void {
    if (!alive || !matrix.gameLook?.ok) return;
    try {
      const look = readLook();
      if (JSON.stringify(look) === lastLook) return;
      lastLook = JSON.stringify(look);
      post({ type: "gameLook", look });
    } catch { /* settings unreadable: Coach keeps the last look */ }
  }

  /** Re-probes one feature right before use, so a probe that failed during page load doesn't block forever. */
  function need(feature: Feature): void {
    const hook = HOOKS.find((h) => h.feature === feature);
    const result = hook ? probeAll([hook])[feature] : undefined;
    if (!result?.ok) throw new AdapterError(`feature ${feature} unavailable: ${result?.detail ?? "no hook"}`);
  }

  function onPanelAction(action: PanelAction): void {
    if (action.type === "runWarmup") post({ type: "runWarmup", focus: "auto" });
    else if (action.type === "watchClip") { sendLook(); post({ ...action, over: screenRect() }); }
    else post(action);
  }

  function ensurePanel(): PanelView | null {
    if (panel?.element.isConnected) return panel;
    const host = panelHost();
    if (!host || isStudioPage() || !coachShown()) return null;
    panel = createPanel(host, onPanelAction, { mode: (m) => setButtonState(m), open: (o) => setButtonState(null, o), art: replaysArt });
    if (lastState) panel.setState(lastState);
    setButtonState(panel.mode());
    return panel;
  }

  function ensureReplays(): ReplaysView | null {
    if (replays?.element.isConnected) return replays;
    const host = panelHost();
    if (!host || isStudioPage()) return null;
    replays = createReplays(host, {
      onWatch(matchId) { sendLook(); post({ type: "watchMatch", matchId, over: screenRect() }); },
      onClose() { setReplaysActive(false); },
      art: replaysArt,
      onImport(pick) { post({ type: "importReplays", pick }); },
    });
    if (matches) replays.setMatches(matches);
    return replays;
  }

  /** The page's Coach setting changed: the button follows at once; turned off, the screen goes too. Replays and drills stay. */
  function coachToggled(): void {
    ensureButton();
    if (!coachShown()) { panel?.destroy(); panel = null; } else if (lastState) ensurePanel(); // the button gets its status dot
  }

  /** Opens the Replays screen over the lobby stage from its picker band: shows the last list at once and asks Coach for a fresh one. */
  function openReplays(): void {
    if (inRound() || host) return;
    const stage = replaysStage();
    const view = stage && ensureReplays();
    if (!stage || !view || view.isOpen()) return;
    panel?.hide();
    view.show(stage);
    setReplaysActive(true);
    post({ type: "replaysOpened" });
  }

  /** A page that draws Replays itself gets Coach as its source; Coach then adds no band or screen of its own. */
  function attachHost(): void {
    const next = nativeReplays();
    if (!next || next === host || !alive) return;
    hostOff?.();
    host = next;
    replays?.hide();
    hostOff = next.connect({
      watch(matchId, mode?: unknown) {
        if (typeof matchId !== "string" || !matchId || inRound()) return;
        sendLook();
        // The page is another program: only a mode Coach knows goes on, anything else opens the match as before.
        const known = mode === "mistakes" || mode === "fatal" || mode === "video";
        post({ type: "watchMatch", matchId: matchId.slice(0, 128), over: screenRect(), ...(known ? { mode } : {}) });
      },
      import(pick: ImportPick) { if (pick === "files" || pick === "folder") post({ type: "importReplays", pick }); },
      refresh() { post({ type: "replaysOpened" }); },
      alive: () => alive && (options.connected?.() ?? true),
    });
    if (matches) next.setMatches(matches);
    if (progress) next.setProgress(progress);
  }

  function setMatchList(list: MatchSummary[]): void {
    matches = list;
    host?.setMatches(list);
    setReplaysSummary(list.length, list.filter((m) => m.status === "ready" && m.unreviewed > 0).length, list[0]?.map ?? null);
    replays?.setMatches(list); // renders now only if the screen is open, else on the next open
  }

  function setPanelState(state: PanelState): void {
    lastState = state;
    setBadge(state.unreviewed);
    ensurePanel()?.setState(state);
  }

  async function handle(msg: CoachToPage): Promise<unknown> {
    switch (msg.type) {
      case "panelState": setPanelState(msg.state); return null;
      case "setBadge": setBadge(msg.count); return null;
      case "matchList": setMatchList(msg.matches); return null;
      case "replayProgress": progress = msg.progress; host?.setProgress(progress); return null;
      case "importStatus": host?.setImportStatus(msg.status); replays?.setImportStatus(msg.status); return null;
      case "setSkin": need("skin"); applySkin(msg.enabled, msg.motion); return null;
      case "requestResults":
        need("roundHistory");
        post({ type: "roundResults", results: listResults(msg.since) });
        // backfill: the stored rounds as "record" AimRounds, so history from before Coach counts too
        if (probeAll(HOOKS.filter((h) => h.feature === "aimTelemetry")).aimTelemetry?.ok) for (const round of listAimRounds(msg.since)) post({ type: "aimRound", round });
        return null;
      case "requestDrills": need("drillsRead"); post({ type: "drills", drills: await listDrills() }); return null;
      case "requestPlaylists": need("playlistsRead"); post({ type: "playlists", playlists: listPlaylists() }); return null;
      case "writeDrill": {
        need("drillsWrite");
        const r = await writeDrill(msg.drill);
        log("info", `wrote drill ${r.code} "${msg.drill.item.name}" (${r.created ? "create" : "update"})`);
        return r;
      }
      case "writePlaylist": {
        need("playlistsWrite");
        const r = writePlaylist(msg.playlist);
        log("info", `wrote playlist ${msg.playlist.id} "${msg.playlist.name}" (${r.before ? "update" : "create"})${r.dropped.length ? `; dropped opts ${r.dropped.join(", ")}` : ""}`);
        return r;
      }
      case "deleteAiItem": {
        need(msg.kind === "drill" ? "drillsWrite" : "playlistsWrite");
        const r = msg.kind === "drill" ? await deleteDrill(msg.targetId) : deletePlaylist(msg.targetId);
        log("info", `deleted ${msg.kind} ${msg.targetId}`);
        return r;
      }
      case "startPlaylist": need("playlistStart"); return startPlaylist(msg.playlistId);
      case "triggerUpdater": need("updaterTrigger"); return triggerUpdate();
      case "reprobe": return reprobe(true);
      case "connectState": setConnectState(msg.state); return null;
      case "connectResult": setConnectResult(msg.requestId, msg.result); return null;
    }
  }

  async function receive(message: unknown): Promise<void> {
    let raw = message;
    try { if (typeof raw === "string") raw = JSON.parse(raw); } catch { log("warn", "unparseable message from Coach"); return; }
    const checked = checkCoachToPage(raw, BRIDGE_PROTOCOL);
    const rawId = (raw as { id?: unknown } | null)?.id;
    /** An ack carries the id of the request it answers. */
    const reply = (id: string, ok: boolean, error: string | null, result?: unknown) => {
      if (!alive) return;
      outbox.push(JSON.stringify({ v: BRIDGE_PROTOCOL, id, type: "ack", ok, error, ...(result === undefined ? {} : { result }) }));
      flush();
    };
    if (typeof checked === "string") {
      const error = `invalid message: ${checked}`.slice(0, 500);
      if (typeof rawId === "string" && rawId) reply(rawId, false, error);
      log("warn", error);
      return;
    }
    try {
      const result = await handle(checked);
      reply(checked.id, true, null, result ?? undefined);
    } catch (e) {
      reply(checked.id, false, errText(e));
      log("warn", `${checked.type} failed: ${errText(e)}`);
    }
  }

  // ── start ──
  matrix = probeAll(HOOKS);
  updaterInfo().then((i) => i.currentVersion, () => null).then((openVaimVersion) =>
    post({ type: "hello", adapterVersion: ADAPTER_VERSION, openVaimVersion, url: options.url ?? location.href }))
    .then(() => { post({ type: "features", features: matrix }); sendLook(); });

  if (!isStudioPage()) {
    ensureStyles(); // the Coach button is styled before the panel's first open
    mountLobbyButton(() => {
      const p = ensurePanel();
      p?.element.style.setProperty("--vc-cp-top", `${panelTop()}px`); // the screen starts under the game's top bar
      if (p?.toggle()) { sendLook(); post({ type: "panelOpened" }); p.awaitAnswer(); }
    });
    disposers.push(watchCoachShown(coachToggled));
    attachHost();
    mountReplaysEntry({ open: openReplays, leave: () => replays?.hide(), place: (rect) => replays?.place(rect) });
    watchPanelVisibility(() => { panel?.hide(); replays?.hide(); });
    disposers.push(mountSettingsSection({ shown: () => void post({ type: "settingsOpened" }), connect: (target) => post({ type: "connectAi", target }) }));
    if (!nativeUi()) { // a native v2 page draws its own Collection and owns Esc (both also re-check at the moment of use)
      disposers.push(mountBackNav()); // Esc steps back through Coach's own screen levels first
      disposers.push(mountCollectionOverview(() => !!matrix.skin?.ok));
      // the page marked itself native after we started: hand the look back to it (the two hooks above check per use)
      disposers.push(watchNative(() => { dropSkin(); dropTheme(); ensureStyles(); coachToggled(); reprobe(true); }));
    }
    resumeStart((e) => log("warn", `playlist not started after the reload: ${errText(e)}`));
  }
  disposers.push(onRound((result) => post({ type: "roundResults", results: [result] })));
  disposers.push(onAimRound((round) => post({ type: "aimRound", round })));
  disposers.push(onRoundChange((locked) => {
    if (locked) { panel?.hide(); replays?.hide(); } // a round started (the native engine only marks the body)
    post({ type: "pointerLock", locked });
    if (!locked) flush();
  }));
  onUnlock(flush);
  let timer: ReturnType<typeof setTimeout> | null = null;
  watchPage(() => {
    if (!host) attachHost(); // the page's UI scripts may define its Replays after the adapter started
    if (timer) return;
    timer = setTimeout(() => { timer = null; reprobe(); }, REPROBE_MS);
  }, { childList: true, subtree: true });

  return {
    receive,
    features: () => matrix,
    flush,
    dispose() {
      alive = false; disposers.forEach((d) => d());
      hostOff?.(); hostOff = null; host = null;
      panel?.destroy(); panel = null;
      replays?.destroy(); replays = null; setReplaysActive(false);
    },
  };
}
