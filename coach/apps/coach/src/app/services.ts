/**
 * The real CoachServices (Phase 4): replay analysis (T3) + drills/warmups (T4) + writes into
 * openVaim through the bridge and adapter (T1/T2). Every write is validated with planWrite
 * (AI · prefix, scenario rules) before it reaches the page, and returns its undo snapshot.
 */
import {
  UndoSnapshot,
  type AiDrill,
  type AiPlaylist,
  type CoachConfig,
  type DrillRef,
  type Feature,
  type FeatureMatrix,
  type PageToCoach,
} from "@vaim-coach/contracts";
import { buildWarmup, generateDrill, makePlaylist, planWrite, TemplateParams } from "@vaim-coach/drills";
import { z } from "zod";
import { UnavailableError, type CoachServices } from "../api/services.js";
import type { CoachDb, ReplayFile } from "../db/database.js";
import type { CoachToPageBody } from "../bridge/messages.js";

type Ack = Extract<PageToCoach, { type: "ack" }>;

/** What Coach needs from the openVaim page; EmbedChannel provides it. */
export interface PageChannel {
  attached(): boolean;
  features(): FeatureMatrix;
  request(body: CoachToPageBody, opts?: { timeoutMs?: number }): Promise<Ack>;
  post(body: CoachToPageBody): Promise<number>;
  /** Returns an unsubscribe function. */
  onMessage(cb: (m: PageToCoach) => void): () => void;
}

// Adapter ack results (packages/adapter-openvaim). Parsed here: the page is a boundary.
const DrillWriteResult = z.object({ code: z.string().min(1).max(128), created: z.boolean(), before: z.unknown().optional() });
const PlaylistWriteResult = z.object({ before: z.unknown().optional(), dropped: z.array(z.string()).default([]) });

export interface ServicesOptions {
  channel: PageChannel;
  config: () => CoachConfig;
  analyze: (file: ReplayFile, db: CoachDb) => Promise<void>;
  /** Records drills a warmup writes on its own (Operations records the rest). */
  db: () => CoachDb | null;
  now?: () => number;
  ackTimeoutMs?: number;
}

export function createServices(o: ServicesOptions): CoachServices {
  const now = () => new Date((o.now ?? Date.now)());
  const timeoutMs = o.ackTimeoutMs ?? 15_000;

  const need = (feature: Feature) => {
    if (!o.channel.attached()) throw new UnavailableError("openVaim is not attached");
    const f = o.channel.features()[feature];
    if (!f?.ok) throw new UnavailableError(`${feature} is unavailable: ${f?.detail ?? "not reported"}`);
  };

  const ask = async (body: CoachToPageBody, ms = timeoutMs): Promise<unknown> => {
    let ack: Ack;
    try {
      ack = await o.channel.request(body, { timeoutMs: ms });
    } catch (e) {
      throw new UnavailableError(`openVaim did not answer ${body.type}: ${e instanceof Error ? e.message : String(e)}`);
    }
    if (!ack.ok) {
      const err = ack.error ?? "failed";
      throw /unavailable|probe failed|not attached/i.test(err) ? new UnavailableError(err) : new Error(`openVaim refused ${body.type}: ${err}`);
    }
    return ack.result;
  };

  async function writeDrill(drill: AiDrill): Promise<UndoSnapshot> {
    need("drillsWrite");
    const { snapshot } = planWrite(null, { kind: "drill", value: drill }, now());
    const r = DrillWriteResult.parse(await ask({ type: "writeDrill", drill }));
    return UndoSnapshot.parse({ ...snapshot, op: r.created ? "create" : "update", targetId: r.code, before: r.before ?? null });
  }

  async function writePlaylist(playlist: AiPlaylist): Promise<UndoSnapshot> {
    need("playlistsWrite");
    const { snapshot } = planWrite(null, { kind: "playlist", value: playlist }, now());
    const r = PlaylistWriteResult.parse(await ask({ type: "writePlaylist", playlist }));
    return UndoSnapshot.parse({ ...snapshot, op: r.before ? "update" : "create", before: r.before ?? null });
  }

  async function listDrills(): Promise<DrillRef[]> {
    need("drillsRead");
    // The adapter posts a "drills" message, then acks the request.
    let got: DrillRef[] | null = null;
    const off = o.channel.onMessage((m) => {
      if (m.type === "drills") got = m.drills;
    });
    try {
      await ask({ type: "requestDrills" });
      const until = Date.now() + 2_000;
      while (!got && Date.now() < until) await new Promise((r) => setTimeout(r, 20));
    } finally {
      off();
    }
    if (!got) throw new UnavailableError("openVaim sent no drill list");
    return got;
  }

  return {
    config: o.config,
    features: () => o.channel.features(),
    openVaimAttached: () => o.channel.attached(),
    analyzeReplay: o.analyze,
    listDrills,
    buildDrill: async (template, params) => generateDrill(template, TemplateParams.parse(params), now()),
    buildPlaylist: async (name, steps) => makePlaylist(name, steps, now()),

    async buildWarmup({ focus, lastReport }) {
      const catalog = await listDrills().catch((e: unknown) => {
        if (e instanceof UnavailableError) return [] as DrillRef[];
        throw e;
      });
      const w = buildWarmup({ catalog, now: now(), report: lastReport, focus });
      // Generated drills go in first; openVaim assigns their codes, so the playlist points at those.
      const codes = new Map<string, string>();
      for (const d of w.drills) {
        const snapshot = await writeDrill(d);
        codes.set(d.item.shareCode, snapshot.targetId);
        await o.db()?.recordDrill({ drill: d, template: null, params: { warmup: true }, snapshot });
      }
      return { ...w.playlist, items: w.playlist.items.map((s) => ({ ...s, code: codes.get(s.code) ?? s.code })) };
    },

    writeDrill,
    writePlaylist,
    async startPlaylist(id) {
      need("playlistStart");
      await ask({ type: "startPlaylist", playlistId: id });
    },
  };
}
