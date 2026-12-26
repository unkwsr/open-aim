import { Worker } from "node:worker_threads";
import type { AnalyzeInput, AnalyzeResult } from "./analyze.js";

export type WorkerOutcome = { ok: true; result: AnalyzeResult } | { ok: false; error: string };

/**
 * Run the analysis in a worker thread with a time limit. Never throws: a
 * crash, timeout or bad exit comes back as `{ ok: false }` so Coach can log
 * it and carry on.
 */
export function analyzeInWorker(
  input: AnalyzeInput,
  opts: { timeoutMs?: number; maxOldGenerationSizeMb?: number; workerUrl?: URL } = {},
): Promise<WorkerOutcome> {
  const url = opts.workerUrl ?? new URL("./worker.js", import.meta.url);
  return new Promise((resolve) => {
    let done = false;
    const finish = (o: WorkerOutcome) => {
      if (done) return;
      done = true;
      clearTimeout(timer);
      void worker.terminate();
      resolve(o);
    };
    const worker = new Worker(url, {
      workerData: input,
      resourceLimits: { maxOldGenerationSizeMb: opts.maxOldGenerationSizeMb ?? 2048 },
    });
    const timer = setTimeout(() => finish({ ok: false, error: "analysis timed out" }), opts.timeoutMs ?? 60_000);
    worker.once("message", (m: WorkerOutcome) => finish(m));
    worker.once("error", (e: Error) => finish({ ok: false, error: `worker crashed: ${e.message}` }));
    worker.once("exit", (code) => finish({ ok: false, error: `worker exited with code ${code}` }));
  });
}
