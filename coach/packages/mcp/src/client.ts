/**
 * Local API client (contracts api.ts). Coach counts as offline when api.json is
 * missing or stale (dead pid, refused connection, wrong token): the caller then
 * falls back to the read-only DB or the inbox.
 */
import { apiRpcPath, ErrorBody, type McpToolName } from "@vaim-coach/contracts";
import { readApiInfo } from "@vaim-coach/coach/data";

export type RpcResult =
  | { kind: "ok"; body: unknown }
  | { kind: "error"; status: number; error: ErrorBody["error"] }
  | { kind: "offline"; reason: string };

/** analyze_replay waits up to 20 s server-side for the analysis. */
const TIMEOUT_MS: Partial<Record<McpToolName, number>> = { analyze_replay: 60_000 };
const DEFAULT_TIMEOUT_MS = 10_000;

function pidAlive(pid: number): boolean {
  try {
    process.kill(pid, 0);
    return true;
  } catch (e) {
    return (e as NodeJS.ErrnoException).code === "EPERM";
  }
}

export async function callLocalApi(apiJson: string, tool: McpToolName, input: unknown): Promise<RpcResult> {
  const info = readApiInfo(apiJson);
  if (!info) return { kind: "offline", reason: "api.json missing" };
  if (!pidAlive(info.pid)) return { kind: "offline", reason: "api.json is stale (Coach not running)" };

  let res: Response;
  try {
    res = await fetch(`http://127.0.0.1:${info.port}${apiRpcPath(tool)}`, {
      method: "POST",
      headers: { authorization: `Bearer ${info.token}`, "content-type": "application/json" },
      body: JSON.stringify(input),
      signal: AbortSignal.timeout(TIMEOUT_MS[tool] ?? DEFAULT_TIMEOUT_MS),
    });
  } catch (e) {
    if (e instanceof Error && e.name === "TimeoutError") return { kind: "error", status: 504, error: { code: "internal", message: `Coach did not answer ${tool} in time` } };
    return { kind: "offline", reason: `Local API unreachable: ${e instanceof Error ? e.message : String(e)}` };
  }
  // A token mismatch means api.json belongs to an earlier Coach whose port got reused.
  if (res.status === 401) return { kind: "offline", reason: "Local API rejected the token in api.json" };

  const body: unknown = await res.json().catch(() => null);
  if (res.ok) return { kind: "ok", body };
  const err = ErrorBody.safeParse(body);
  return {
    kind: "error",
    status: res.status,
    error: err.success ? err.data.error : { code: "internal", message: `Local API answered ${res.status}` },
  };
}
