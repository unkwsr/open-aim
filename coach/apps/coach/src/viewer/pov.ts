/**
 * Serves the 3D match player: the page, the match data and the openVaim files it needs, on a random 127.0.0.1
 * port behind a random path, for as long as its window is open. Nothing is recorded, copied or written to disk.
 */
import { randomBytes } from "node:crypto";
import { createReadStream } from "node:fs";
import { createServer, type IncomingMessage, type Server } from "node:http";
import type { AddressInfo } from "node:net";
import type { ClaudeConnectResult } from "@vaim-coach/contracts";
import type { PovMatch, PovSetup } from "@vaim-coach/viewer";
import type { ViewerLog } from "./minimaps.js";

export const POV_CSP =
  "default-src 'none'; script-src 'self' blob: 'unsafe-inline' 'wasm-unsafe-eval'; worker-src blob:; connect-src 'self' blob: data:; img-src blob: data:; font-src data:; style-src 'unsafe-inline'";
const MAX_BODY = 8192;

export interface PovServerOptions {
  /** Known at once: lets the page load the map while the match is read. */
  setup: PovSetup;
  files: Record<string, string>;
  /** Read when the page asks, so the window opens at once. */
  match: () => Promise<{ match: PovMatch; motion: Buffer; files: Record<string, string> }>;
  /** Built packages/viewer/dist/pov.js. */
  pageJs: string;
  onReviewed: (clipId: string) => Promise<void>;
  /** "Train this", or every death / every mistake of the mode (null): make the drill and start it in openVaim. Rejects with a reason to show. */
  onTrain: (clipId: string | null) => Promise<void>;
  /** "Connect to Claude": answered to the page as JSON. Omitted: the page is told it is not available here. */
  onClaude?: () => Promise<Pick<ClaudeConnectResult, "ok" | "message">>;
  /** The page could not start: show something else. */
  onError: (e: Error) => void;
  log: ViewerLog;
}

async function body(req: IncomingMessage): Promise<string> {
  const parts: Buffer[] = [];
  let size = 0;
  for await (const p of req as AsyncIterable<Buffer>) {
    size += p.length;
    if (size > MAX_BODY) throw new Error("body too large");
    parts.push(p);
  }
  return Buffer.concat(parts).toString("utf8");
}

const mime = (f: string) => (f.endsWith(".js") ? "text/javascript" : f.endsWith(".wasm") ? "application/wasm" : "application/octet-stream");

export class PovServer {
  private constructor(
    readonly url: string,
    private readonly server: Server,
  ) {}

  static async start(o: PovServerOptions): Promise<PovServer> {
    const base = `/${randomBytes(16).toString("hex")}/`;
    let { files } = o;
    let failed = false;
    const fail = (e: unknown) => {
      if (!failed) o.onError(e instanceof Error ? e : new Error(String(e)));
      failed = true;
    };
    const post = async (name: string, text: string) => {
      if (name === "error") fail(new Error(`clip player: ${text.slice(0, 2000)}`));
      else if (name === "log") o.log("warn", "pov: page", { msg: text.slice(0, 500) });
      else if (name === "ready") o.log("info", "pov: playing", { ms: Number(text) });
      else if (name.startsWith("train/")) await o.onTrain(decodeURIComponent(name.slice(6)));
      else if (name === "deaths" || name === "set") await o.onTrain(null);
      else if (name.startsWith("reviewed/")) await o.onReviewed(decodeURIComponent(name.slice(9)));
    };
    let match: Promise<{ json: string; motion: Buffer }> | null = null;
    const server = createServer((req, res) => {
      const path = new URL(req.url ?? "/", "http://x").pathname;
      const name = path.startsWith(base) ? path.slice(base.length) : null;
      const send = (type: string, text: string) => res.writeHead(200, { "content-type": type, "content-security-policy": POV_CSP, "cache-control": "no-store" }).end(text);
      const error = (e: unknown) => {
        o.log("warn", "pov: request", { name, error: String(e).slice(0, 300) });
        res.writeHead(500).end();
      };
      if (name === null) res.writeHead(404).end();
      else if (req.method === "POST" && name === "claude") {
        body(req)
          .then(() => o.onClaude?.() ?? { ok: false, message: "Connect to Claude from Coach's tray menu." })
          .then((r) => res.writeHead(200, { "content-type": "application/json", "cache-control": "no-store" }).end(JSON.stringify({ ok: r.ok, message: r.message })), error);
      } else if (req.method === "POST") {
        body(req)
          .then((b) => post(name, b))
          .then(() => res.writeHead(204).end(), error);
      } else if (name === "") {
        send("text/html; charset=utf-8", `<!DOCTYPE html><meta charset="utf-8"><title>Coach · Clip</title><body><script>onerror=onunhandledrejection=(e)=>{fetch("log",{method:"POST",body:String(e.reason??e).slice(0,500)})}</script><script src="pov.js"></script></body>`);
      } else if (name === "pov.js") send("text/javascript; charset=utf-8", o.pageJs);
      else if (name === "setup.json") send("application/json", JSON.stringify(o.setup));
      else if (name === "match.json" || name === "motion.bin") {
        match ??= o.match().then((m) => {
          files = { ...files, ...m.files };
          return { json: JSON.stringify(m.match), motion: m.motion };
        });
        match.then(
          (m) => (name === "match.json" ? send("application/json", m.json) : void res.writeHead(200, { "content-type": "application/octet-stream" }).end(m.motion)),
          (e: unknown) => {
            error(e);
            fail(e);
          },
        );
      } else if (Object.hasOwn(files, name)) {
        const file = files[name] as string;
        res.writeHead(200, { "content-type": mime(file), "cache-control": "no-store" });
        createReadStream(file)
          .on("error", (e) => {
            o.log("warn", "pov: file", { name, error: String(e) });
            res.destroy();
          })
          .pipe(res);
      } else res.writeHead(404).end();
    });
    await new Promise<void>((ok, no) => server.once("error", no).listen(0, "127.0.0.1", ok));
    return new PovServer(`http://127.0.0.1:${(server.address() as AddressInfo).port}${base}`, server);
  }

  close(): void {
    this.server.close();
    this.server.closeAllConnections();
  }
}
