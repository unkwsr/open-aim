/**
 * The game's side of Coach, loaded by its main process (app/coach-link.js) from the downloaded folder.
 * It starts host.ts as a utility process, puts the adapter into the game's page and carries messages between the two,
 * and opens the windows and the file picker Coach asks for. Nothing here may throw into the game.
 */
import { readFileSync, rmSync } from "node:fs";
import { join } from "node:path";
import { dialog, utilityProcess, type BrowserWindow, type UtilityProcess, type WebContents } from "electron";
import { BRIDGE_BINDING, type ImportPick, type WriteAck } from "@vaim-coach/contracts";
import { readApiInfo } from "../api/api-file.js";
import { deliverExpression, wrapBundle } from "../bridge/inject.js";
import { MAX_PAYLOAD_BYTES } from "../bridge/messages.js";
import { resolvePaths } from "../db/paths.js";
import { OPENVAIM_ORIGINS } from "@vaim-coach/adapter-openvaim";
import { viewerWindow } from "../main/viewer-window.js";
import type { GameInstall } from "@vaim-coach/adapter-openvaim/clip-assets";
import type { HostInit, MainCall, ToHost, ToMain } from "./protocol.js";

export interface EmbedOptions {
  exe: string;
  /** The game's web folders (site, base); default: resources next to the exe. */
  game?: GameInstall;
  version: string;
  isolated?: boolean;
  mcp?: boolean;
  source?: boolean;
  getWindow: () => BrowserWindow | null;
  log?: (line: string) => void;
  /** Coach runs, and with `connect` the assistants are connected: what the player should do now. */
  onReady?: (r: { ok: boolean; message: string }) => void;
  /** Coach is gone for good in this session. */
  onFailed?: () => void;
}

export interface EmbeddedCoach {
  /** Starts Coach if it does not run. false: it failed too often in this session. `connect`: the player just switched it on. */
  start(connect?: boolean): boolean;
  /** Switched off: disconnects the assistants and ends Coach. Resolves once it is gone; start() works again then. */
  off(): Promise<void>;
  running(): boolean;
  /** A message from the adapter; `sender` was checked by the game. */
  fromPage(json: unknown): void;
  importQueued(): void;
  stop(): void;
}

const PAGE_MS = 5_000;
/** Disconnecting runs Claude Code's own command line, which can take a while. */
const OFF_MS = 45_000;
/** Starts after a crash, per session. */
const MAX_STARTS = 4;

export function createEmbeddedCoach(o: EmbedOptions): EmbeddedCoach {
  const log = o.log ?? (() => {});
  const asset = (name: string) => join(__dirname, name);
  const paths = resolvePaths();
  const init: Omit<HostInit, "connect"> = { dir: __dirname, exe: o.exe, game: o.game ?? o.exe, version: o.version, isolated: !!o.isolated, mcp: o.mcp ?? true, source: !!o.source };
  const adapter = wrapBundle(readFileSync(asset("adapter.js"), "utf8"), { allowedOrigins: OPENVAIM_ORIGINS });
  // The binding the adapter calls, over the game's own preload.
  const bind = `window[${JSON.stringify(BRIDGE_BINDING)}]=function(s){window.__aimDesktop.coach.send(s)};`;
  const unbind = `delete window[${JSON.stringify(BRIDGE_BINDING)}]`;

  let host: UtilityProcess | null = null;
  let ready = false;
  let starts = 0;
  let stopping = false;
  let connecting = false;
  let offDone: (() => void) | null = null;
  let watched: WebContents | null = null;
  const povs = new Map<number, () => void>();
  let reviews = 0;
  const reviewing = new Map<number, { resolve(v: WriteAck): void; reject(e: Error): void }>();

  const send = (m: ToHost) => {
    try {
      host?.postMessage(m);
    } catch (e) {
      log(`COACH: ${String(e)}`);
    }
  };
  /** The frame, not the web contents: that one waits until every picture of the page has loaded. */
  const evaluate = async (code: string): Promise<unknown> => {
    const wc = o.getWindow()?.webContents;
    if (!wc || wc.isDestroyed()) return null;
    let timer: NodeJS.Timeout | undefined;
    const late = new Promise((r) => (timer = setTimeout(r, PAGE_MS, null))); // a page that is leaving may never answer
    return Promise.race([wc.mainFrame.executeJavaScript(code).catch(() => null), late]).finally(() => clearTimeout(timer));
  };

  const viewer = viewerWindow({
    home: paths.home,
    asset,
    markReviewed: (req) =>
      new Promise((resolve, reject) => {
        if (!ready) return reject(new Error("Coach is not ready"));
        const n = ++reviews;
        reviewing.set(n, { resolve, reject });
        send({ t: "markReviewed", n, req });
      }),
  });

  function inject(): void {
    if (ready) void evaluate(`${bind}${adapter}`);
  }
  function watchPage(): void {
    const wc = o.getWindow()?.webContents;
    if (!wc || wc.isDestroyed() || wc === watched) return;
    watched = wc;
    wc.on("did-start-navigation", (d) => {
      if (d.isMainFrame && !d.isSameDocument) send({ t: "pageGone" });
    });
    wc.on("dom-ready", inject);
  }

  async function pick(what: ImportPick): Promise<string[] | null> {
    const opts: Electron.OpenDialogOptions = {
      title: what === "folder" ? "Import a folder of replays" : "Import replays",
      defaultPath: paths.demos,
      properties: what === "folder" ? ["openDirectory"] : ["openFile", "multiSelections"],
      ...(what === "folder" ? {} : { filters: [{ name: "VALORANT replays", extensions: ["vrf"] }] }),
    };
    const win = o.getWindow();
    const r = await (win ? dialog.showOpenDialog(win, opts) : dialog.showOpenDialog(opts));
    return r.canceled ? null : r.filePaths;
  }

  async function answer(m: MainCall): Promise<unknown> {
    switch (m.name) {
      case "pickReplays":
        return pick(...m.args);
      case "showViewer":
        await viewer.show(...m.args);
        return null;
      case "showPov": {
        const [url, key, over] = m.args;
        const hide = await viewer.showPov(url, () => {
          povs.delete(key);
          send({ t: "povClosed", key });
        }, over ?? undefined);
        povs.set(key, hide);
        return null;
      }
      case "hidePov":
        povs.get(m.args[0])?.();
        return null;
    }
  }

  function onHost(m: ToMain): void {
    switch (m.t) {
      case "ready":
        ready = true;
        watchPage();
        inject();
        connecting = false;
        o.onReady?.({ ok: m.ok, message: m.message });
        return;
      case "failed":
        log(`COACH: ${m.error}`);
        host?.kill();
        return;
      case "deliver":
        void evaluate(deliverExpression(m.msg)).then((ok) => send({ t: "delivered", n: m.n, ok: ok === true }));
        return;
      case "call":
        void answer(m).then(
          (value) => send({ t: "answer", n: m.n, ok: true, value }),
          (e: unknown) => send({ t: "answer", n: m.n, ok: false, value: String(e) }),
        );
        return;
      case "reviewed": {
        const r = reviewing.get(m.n);
        reviewing.delete(m.n);
        if (m.ok) r?.resolve(m.value as WriteAck);
        else r?.reject(new Error(String(m.value)));
      }
    }
  }

  /** Coach is gone: the page must see that it has no source, and no window of it may stay. */
  function gone(pid: number | undefined): void {
    host = null;
    ready = false;
    void evaluate(unbind);
    for (const hide of [...povs.values()]) hide();
    povs.clear();
    for (const r of reviewing.values()) r.reject(new Error("Coach stopped"));
    reviewing.clear();
    forgetApi(pid);
  }
  /** A Coach that could not say goodbye leaves its address behind; Claude would wait for it. */
  function forgetApi(pid: number | undefined): void {
    try {
      if (pid && readApiInfo(paths.apiJson)?.pid === pid) rmSync(paths.apiJson, { force: true });
    } catch (e) {
      log(`COACH: ${String(e)}`);
    }
  }

  function start(): boolean {
    if (host) return true;
    if (stopping || starts >= MAX_STARTS) {
      if (!stopping) o.onFailed?.();
      return false;
    }
    starts++;
    try {
      const p = utilityProcess.fork(asset("host.cjs"), [], { serviceName: "vAim Coach", stdio: "ignore" });
      host = p;
      let pid: number | undefined;
      p.once("spawn", () => {
        pid = p.pid;
        p.postMessage({ t: "init", init: { ...init, connect: connecting } } satisfies ToHost);
      });
      p.on("message", (m: ToMain) => {
        try {
          onHost(m);
        } catch (e) {
          log(`COACH: ${String(e)}`);
        }
      });
      p.once("exit", (code) => {
        if (host !== p) return;
        const crashed = ready && !stopping;
        gone(pid);
        log(`COACH: stopped (${code})`);
        if (offDone) {
          stopping = false;
          offDone();
        } else if (crashed) setTimeout(start, 5_000).unref();
        else if (!stopping) o.onFailed?.();
      });
      return true;
    } catch (e) {
      host = null;
      log(`COACH: ${String(e)}`);
      return false;
    }
  }

  return {
    start(connect = false) {
      if (!host) {
        connecting = connect;
        if (connect) starts = 0;
      }
      return start();
    },
    off() {
      const p = host;
      if (!p) return Promise.resolve();
      stopping = true;
      return new Promise((resolve) => {
        const late = setTimeout(() => p.kill(), OFF_MS);
        offDone = () => {
          clearTimeout(late);
          offDone = null;
          resolve();
        };
        send({ t: "off" });
      });
    },
    running: () => !!host,
    fromPage(json) {
      if (ready && typeof json === "string" && json.length <= MAX_PAYLOAD_BYTES) send({ t: "page", json });
    },
    importQueued: () => send({ t: "import" }),
    stop() {
      if (stopping) return;
      stopping = true;
      const pid = host?.pid;
      send({ t: "stop" });
      forgetApi(pid);
    },
  };
}
