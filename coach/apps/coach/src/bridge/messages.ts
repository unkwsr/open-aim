/** What every link to the openVaim page shares (CDP bridge, built-in host): envelopes, acks and parsing. */
import { randomUUID } from "node:crypto";
import { BRIDGE_PROTOCOL, CoachToPage, PageToCoach } from "@vaim-coach/contracts";
import type { Logger as FileLogger } from "../api/log.js";

export interface Logger extends FileLogger {
  debug(msg: string, data?: Record<string, unknown>): void;
}

/** Payloads larger than this from the page are dropped. */
export const MAX_PAYLOAD_BYTES = 256 * 1024;

export type Ack = Extract<PageToCoach, { type: "ack" }>;
type DistributiveOmit<T, K extends PropertyKey> = T extends unknown ? Omit<T, K> : never;
/** A CoachToPage message without the envelope; the bridge fills in `v` and `id`. */
export type CoachToPageBody = DistributiveOmit<CoachToPage, "v" | "id">;

export const envelope = (body: CoachToPageBody): CoachToPage => CoachToPage.parse({ ...body, v: BRIDGE_PROTOCOL, id: randomUUID() });

/** One raw payload from the page, or null (logged) when it is too large or not a PageToCoach. */
export function parsePayload(payload: string, target: string, log: Logger): PageToCoach | null {
  if (payload.length > MAX_PAYLOAD_BYTES) {
    log.warn("bridge.payload_too_large", { target, bytes: payload.length });
    return null;
  }
  try {
    return PageToCoach.parse(JSON.parse(payload));
  } catch (e) {
    log.warn("bridge.bad_message", { target, err: String(e).slice(0, 500) });
    return null;
  }
}

/** Requests waiting for the adapter's `ack` with the same id. */
export class PendingAcks {
  private readonly pending = new Map<string, { resolve(a: Ack): void; reject(e: Error): void; timer: NodeJS.Timeout }>();

  /** Sends `msg` and waits for its ack. Rejects on timeout, or when nothing received it. */
  async request(msg: CoachToPage, deliver: () => Promise<number>, timeoutMs = 10_000): Promise<Ack> {
    const ack = new Promise<Ack>((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pending.delete(msg.id);
        reject(new Error(`no ack for ${msg.type} within ${timeoutMs} ms`));
      }, timeoutMs);
      timer.unref();
      this.pending.set(msg.id, { resolve, reject, timer });
    });
    if ((await deliver()) === 0) this.settle(msg.id, new Error("adapter not loaded in openVaim"));
    return ack;
  }

  settle(id: string, result: Ack | Error): void {
    const p = this.pending.get(id);
    if (!p) return;
    this.pending.delete(id);
    clearTimeout(p.timer);
    if (result instanceof Error) p.reject(result);
    else p.resolve(result);
  }

  failAll(reason: string): void {
    for (const id of [...this.pending.keys()]) this.settle(id, new Error(reason));
  }
}
