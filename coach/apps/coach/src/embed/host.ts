/**
 * The built-in Coach: everything Coach does, in a utility process of the game (vAim), so that a crash or a heavy
 * analysis never touches it. No window, no tray, no debug port. main.ts in the game's main process starts it, hands
 * it the page's messages and does what needs a window.
 */
import { existsSync } from "node:fs";
import { readFile } from "node:fs/promises";
import { constants, setPriority } from "node:os";
import { join } from "node:path";
import { pathToFileURL } from "node:url";
import { fileLogger, type Logger } from "../api/log.js";
import { connectAll, disconnectAll, refreshAi, startCoach, type Coach } from "../app/index.js";
import { resolvePaths, type CoachPaths } from "../db/paths.js";
import { EmbedChannel } from "./page-channel.js";
import type { HostInit, MainCalls, ToHost, ToMain } from "./protocol.js";
import { closeOldCoach, uninstallOldCoach } from "./retire.js";

/** Electron's utility process port to the main process. */
interface ParentPort {
  postMessage(m: ToMain): void;
  on(event: "message", cb: (e: { data: ToHost }) => void): void;
}
const port = (process as unknown as { parentPort: ParentPort }).parentPort;

const DB_TRIES = 8;
const TIDY_AFTER_MS = 30_000;

/** Numbered questions to the main process and their answers. */
class Questions {
  private n = 0;
  private readonly open = new Map<number, { resolve(v: unknown): void; reject(e: Error): void }>();
  ask(send: (n: number) => ToMain): Promise<unknown> {
    const n = ++this.n;
    return new Promise((resolve, reject) => {
      this.open.set(n, { resolve, reject });
      port.postMessage(send(n));
    });
  }
  answer(n: number, ok: boolean, value: unknown): void {
    const q = this.open.get(n);
    this.open.delete(n);
    if (ok) q?.resolve(value);
    else q?.reject(new Error(String(value)));
  }
}
const questions = new Questions();
const deliveries = new Questions();
const call = <K extends keyof MainCalls>(name: K, ...args: MainCalls[K]["args"]) =>
  questions.ask((n) => ({ t: "call", n, name, args }) as ToMain) as Promise<MainCalls[K]["result"]>;

let coach: Coach | null = null;
/** Connecting the assistants, while that runs. */
let assistants: Promise<unknown> = Promise.resolve();
/** The connector for them; null when they are none of this Coach's business (test profile, portable game). */
let connector: Parameters<typeof refreshAi>[0] | null = null;
let channel: EmbedChannel | null = null;
/** Messages that came while Coach was still starting. */
const early: ToHost[] = [];
const povClosed = new Map<number, () => void>();
let povKey = 0;

async function open(init: HostInit, paths: CoachPaths, log: Logger, page: EmbedChannel): Promise<Coach> {
  const claude = { exe: init.exe, script: join(init.dir, "mcp.mjs") };
  return startCoach({
    channel: page,
    paths,
    log,
    version: init.version,
    viewerWindow: {
      show: async (p) => void (await call("showViewer", p)),
      showPov: async (url, onClosed, over) => {
        const key = ++povKey;
        povClosed.set(key, onClosed);
        await call("showPov", url, key, over ?? null);
        return () => void call("hidePov", key).catch(() => undefined);
      },
    },
    pov: { game: async () => init.game, pageJs: () => readFile(join(init.dir, "pov.js"), "utf8") },
    // The replay reader (58 MB) is only fetched for someone who uses replays: on the first import, or to keep one current.
    autoDownload: existsSync(join(paths.home, "parser", "pack.json")),
    workerUrl: pathToFileURL(join(init.dir, "worker.mjs")),
    ...(init.mcp && !init.isolated ? { claude } : {}),
    pickReplays: (pick) => call("pickReplays", pick),
  });
}

async function start(init: HostInit): Promise<void> {
  const paths = resolvePaths();
  const log = fileLogger(paths.logs, "coach");
  process.on("uncaughtException", (e) => log.error("uncaught", { error: e.stack ?? e.message }));
  process.on("unhandledRejection", (e) => log.error("unhandled rejection", { error: String(e) }));
  try {
    // The game goes first; the replay reader and the analysis inherit this.
    setPriority(constants.priority.PRIORITY_BELOW_NORMAL);
  } catch (e) {
    log.warn("priority not lowered", { error: String(e) });
  }

  if (init.mcp && !init.isolated) connector = { exe: init.exe, script: join(init.dir, "mcp.mjs"), log };
  const old = process.platform === "win32" && !init.isolated;
  const page = new EmbedChannel(async (msg) => (await deliveries.ask((n) => ({ t: "deliver", n, msg }))) === true, { ...log, debug: () => {} });
  for (let i = 1; !coach; i++) {
    if (old) await closeOldCoach(paths, log);
    try {
      coach = await open(init, paths, log, page);
    } catch (e) {
      // The database opens for one program at a time: a Coach that is just closing still holds it.
      if (i >= DB_TRIES || !/lock|being used by another process|cannot open file/i.test(String(e))) throw e;
      log.warn("Coach's data is in use, trying again", { error: String(e).slice(0, 300) });
      await new Promise((r) => setTimeout(r, 1_500));
    }
  }
  channel = page;
  for (const m of early.splice(0)) handle(m);
  let result = { ok: true, message: "" };
  if (init.connect && connector) {
    const connecting = connectAll(connector); // before the page asks who is connected
    assistants = connecting;
    result = await connecting;
  }
  port.postMessage({ t: "ready", ...result });
  // After a crash the page still has its adapter, which said hello to the Coach before this one: ask what it can do.
  void page.post({ type: "reprobe" }).catch(() => undefined);

  if (init.isolated) return;
  // Claude and ChatGPT that were connected through the separate Coach (or through a game folder that moved).
  if (connector && !init.connect) await refreshAi(connector, init.source);
  if (old) setTimeout(() => void uninstallOldCoach(paths, log), TIDY_AFTER_MS).unref();
}

async function stop(): Promise<void> {
  // The game does not wait for a replay that is being read; it is read again at the next start.
  await Promise.race([coach?.stop(), new Promise((r) => setTimeout(r, 1_500))]).catch(() => undefined);
  process.exit(0);
}

function handle(m: ToHost): void {
  switch (m.t) {
    case "init":
      return void start(m.init).catch((e: unknown) => {
        port.postMessage({ t: "failed", error: e instanceof Error ? (e.stack ?? e.message) : String(e) });
      });
    case "delivered":
      return deliveries.answer(m.n, true, m.ok);
    case "answer":
      return questions.answer(m.n, m.ok, m.value);
    case "stop":
      return void stop();
    case "off":
      // Not in the middle of connecting them.
      return void assistants.then(() => (connector ? disconnectAll(connector) : undefined)).finally(stop);
  }
  if (!coach || !channel) return void early.push(m);
  const c = coach;
  switch (m.t) {
    case "page":
      return channel.receive(m.json);
    case "pageGone":
      return channel.pageGone();
    case "import":
      return void c.controller.importQueued();
    case "povClosed":
      povClosed.get(m.key)?.();
      povClosed.delete(m.key);
      return;
    case "markReviewed":
      return void c.viewer.markReviewed(m.req).then(
        (value) => port.postMessage({ t: "reviewed", n: m.n, ok: true, value }),
        (e: unknown) => port.postMessage({ t: "reviewed", n: m.n, ok: false, value: e instanceof Error ? e.message : String(e) }),
      );
  }
}

port.on("message", (e) => handle(e.data));
