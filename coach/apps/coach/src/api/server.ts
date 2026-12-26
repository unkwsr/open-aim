/**
 * Local API (contracts api.ts): 127.0.0.1 only, random port, bearer token.
 *   GET  /v1/health
 *   POST /v1/rpc/<tool>   body = tool input, 200 = tool output, else ErrorBody
 * Port + token are published in api.json for the MCP server.
 */
import { randomBytes, timingSafeEqual } from "node:crypto";
import { rmSync } from "node:fs";
import { createServer, type IncomingMessage, type Server, type ServerResponse } from "node:http";
import type { AddressInfo } from "node:net";
import { API_HEALTH_PATH, API_VERSION, ApiInfo, Health, MCP_TOOLS, McpToolName, type ErrorBody, type ErrorCode } from "@vaim-coach/contracts";
import { z, ZodError } from "zod";
import type { CoachPaths } from "../db/paths.js";
import { readApiInfo, writeApiInfo } from "./api-file.js";
import type { Logger } from "./log.js";
import { BadRequestError, NotFoundError, type Operations } from "./ops.js";
import { UnavailableError } from "./services.js";

const MAX_BODY = 1024 * 1024;
const ALLOWED_HOSTS = new Set(["127.0.0.1", "localhost"]);
const RPC_PREFIX = `/${API_VERSION}/rpc/`;

class HttpError extends Error {
  constructor(
    readonly status: number,
    readonly code: ErrorCode,
    message: string,
  ) {
    super(message);
  }
}

function toHttpError(e: unknown): HttpError {
  if (e instanceof HttpError) return e;
  if (e instanceof ZodError) return new HttpError(400, "bad_request", z.prettifyError(e));
  if (e instanceof BadRequestError) return new HttpError(400, "bad_request", e.message);
  if (e instanceof NotFoundError) return new HttpError(404, "not_found", e.message);
  if (e instanceof UnavailableError) return new HttpError(503, "feature_unavailable", e.message);
  return new HttpError(500, "internal", e instanceof Error ? e.message : "internal error");
}

async function readJson(req: IncomingMessage): Promise<unknown> {
  const chunks: Buffer[] = [];
  let size = 0;
  for await (const c of req as AsyncIterable<Buffer>) {
    size += c.length;
    if (size > MAX_BODY) throw new HttpError(413, "bad_request", "body too large");
    chunks.push(c);
  }
  if (!size) return {};
  try {
    return JSON.parse(Buffer.concat(chunks).toString("utf8"));
  } catch {
    throw new HttpError(400, "bad_request", "body is not valid JSON");
  }
}

export interface LocalApiOptions {
  ops: Operations;
  paths: CoachPaths;
  log: Logger;
  version?: string;
  inboxPending?: () => number;
  replaysPending?: () => Promise<number>;
}

export class LocalApi {
  private server: Server | null = null;
  readonly token = randomBytes(32).toString("hex");
  private readonly expected = Buffer.from(`Bearer ${this.token}`);
  info: ApiInfo | null = null;

  constructor(private readonly opts: LocalApiOptions) {}

  async start(): Promise<ApiInfo> {
    const server = createServer((req, res) => void this.handle(req, res));
    await new Promise<void>((ok, fail) => {
      server.once("error", fail);
      server.listen(0, "127.0.0.1", () => ok());
    });
    this.server = server;
    const { port } = server.address() as AddressInfo;
    this.info = ApiInfo.parse({ port, token: this.token, pid: process.pid, startedAt: Date.now(), version: this.opts.version ?? "dev" });
    writeApiInfo(this.opts.paths.apiJson, this.info);
    this.opts.log.info("local api listening", { port });
    return this.info;
  }

  async stop(): Promise<void> {
    const server = this.server;
    this.server = null;
    if (readApiInfo(this.opts.paths.apiJson)?.token === this.token) rmSync(this.opts.paths.apiJson, { force: true });
    if (!server) return;
    server.closeAllConnections();
    await new Promise<void>((ok) => server.close(() => ok()));
    this.opts.log.info("local api stopped");
  }

  private async health(): Promise<Health> {
    const s = this.opts.ops.services;
    return Health.parse({
      ok: true,
      version: this.opts.version ?? "dev",
      openVaimAttached: s.openVaimAttached(),
      features: s.features(),
      queue: { replays: (await this.opts.replaysPending?.()) ?? 0, inbox: this.opts.inboxPending?.() ?? 0 },
    });
  }

  private async handle(req: IncomingMessage, res: ServerResponse): Promise<void> {
    const started = Date.now();
    const path = new URL(req.url ?? "/", "http://127.0.0.1").pathname;
    let status = 200;
    let payload: unknown;
    try {
      // DNS-rebinding guard: a web page can reach 127.0.0.1 but cannot forge Host, and always sends Origin on POST.
      const host = (req.headers.host ?? "").replace(/:\d+$/, "");
      if (!ALLOWED_HOSTS.has(host) || req.headers.origin) throw new HttpError(403, "unauthorized", "forbidden");
      const got = Buffer.from(req.headers.authorization ?? "");
      if (got.length !== this.expected.length || !timingSafeEqual(got, this.expected)) {
        throw new HttpError(401, "unauthorized", "missing or wrong token");
      }

      if (path === API_HEALTH_PATH) {
        if (req.method !== "GET") throw new HttpError(405, "bad_request", "use GET");
        payload = await this.health();
      } else if (path.startsWith(RPC_PREFIX)) {
        const tool = McpToolName.safeParse(path.slice(RPC_PREFIX.length));
        if (!tool.success) throw new HttpError(404, "not_found", `unknown tool ${path.slice(RPC_PREFIX.length)}`);
        if (req.method !== "POST") throw new HttpError(405, "bad_request", "use POST");
        payload = await this.opts.ops.call(tool.data, await readJson(req));
      } else {
        throw new HttpError(404, "not_found", `no route ${path}`);
      }
    } catch (e) {
      const he = toHttpError(e);
      status = he.status;
      payload = { error: { code: he.code, message: he.message } } satisfies ErrorBody;
      if (status >= 500 && status !== 503) this.opts.log.error("api error", { path, error: he.message });
    }
    const text = JSON.stringify(payload);
    res.writeHead(status, { "content-type": "application/json; charset=utf-8", "content-length": Buffer.byteLength(text), "cache-control": "no-store" });
    res.end(text);
    this.opts.log.info("api", { method: req.method, path, status, ms: Date.now() - started });
  }
}

/** Every tool the API serves, for tests and the MCP smoke check. */
export const RPC_TOOLS = Object.keys(MCP_TOOLS) as McpToolName[];
