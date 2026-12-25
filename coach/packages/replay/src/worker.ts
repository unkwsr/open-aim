/** Worker-thread entry: runs analyzeMatch off Coach's main thread (README.md rule 5). */
import { parentPort, workerData } from "node:worker_threads";
import { analyzeMatch, type AnalyzeInput } from "./analyze.js";

if (parentPort) {
  try {
    parentPort.postMessage({ ok: true, result: analyzeMatch(workerData as AnalyzeInput) });
  } catch (err) {
    parentPort.postMessage({ ok: false, error: err instanceof Error ? `${err.name}: ${err.message}` : String(err) });
  }
}
