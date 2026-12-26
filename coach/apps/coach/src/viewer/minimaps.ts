/**
 * Minimap transforms + images from valorant-api.com.
 * Coach fetches and caches them under %APPDATA%\VaimCoach\maps; the viewer
 * window only ever gets a data: URL. Any failure degrades to "no minimap"
 * (the viewer then fits the round's positions) and is logged.
 */
import { mkdir, readFile, stat, writeFile } from "node:fs/promises";
import { join } from "node:path";
import { MinimapTransform, z } from "@vaim-coach/contracts";

export const MAPS_API_URL = "https://valorant-api.com/v1/maps";

/** Subset of the valorant-api.com /v1/maps response we use. Parsed: it is external input. */
const ApiMap = z.object({
  displayName: z.string(),
  mapUrl: z.string(),
  displayIcon: z.string().url().nullable(),
  /** Wide banner and full splash, for the Replays home tiles. */
  listViewIcon: z.string().url().nullable().optional(),
  splash: z.string().url().nullable().optional(),
  xMultiplier: z.number(),
  yMultiplier: z.number(),
  xScalarToAdd: z.number(),
  yScalarToAdd: z.number(),
});
const ApiMaps = z.object({ status: z.number(), data: z.array(z.unknown()) });

/** v2 added the tile images; an older cache is refreshed (and still used while offline). */
const CACHE_V = 2;
const CacheFile = z.object({
  v: z.number().optional(),
  fetchedAt: z.number(),
  maps: z.array(MinimapTransform.extend({ displayName: z.string(), tileUrl: z.string().nullable().optional() })),
});
type CacheFile = z.infer<typeof CacheFile>;

export type ViewerLog = (level: "info" | "warn" | "error", msg: string, data?: Record<string, unknown>) => void;

export interface MinimapStoreOptions {
  /** %APPDATA%\VaimCoach\maps */
  dir: string;
  fetch?: typeof fetch;
  log?: ViewerLog;
  /** Refresh the transform list after this long. Default 7 days. */
  maxAgeMs?: number;
  now?: () => number;
}

/** "/Game/Maps/Duality/Duality" → "duality". Replay map names use the same folder name. */
export const mapKey = (s: string) => (/\/Maps\/([^/]+)\//i.exec(s)?.[1] ?? s).toLowerCase();

export class MinimapStore {
  private readonly fetchFn: typeof fetch;
  private readonly log: ViewerLog;
  private list: CacheFile | null = null;
  private fetching: Promise<CacheFile | null> | null = null;
  /** Last failed list fetch: offline, the Replays home must not wait on a timeout per map. */
  private failedAt = Number.NEGATIVE_INFINITY;

  constructor(private readonly opts: MinimapStoreOptions) {
    this.fetchFn = opts.fetch ?? fetch;
    this.log = opts.log ?? (() => {});
  }

  /** Transform for a replay map name ("Ascent", "Duality", "/Game/Maps/…"), image inlined. null when unknown/offline. */
  async get(map: string | null): Promise<MinimapTransform | null> {
    if (!map) return null;
    const list = await this.transforms();
    const key = mapKey(map);
    const hit = list?.maps.find((m) => m.mapId === key || m.displayName.toLowerCase() === key);
    if (!hit) {
      this.log("warn", "viewer: no minimap for map", { map });
      return null;
    }
    const { displayName: _d, tileUrl: _t, ...t } = hit;
    return { ...t, mapId: map, imageUrl: await this.image(hit) };
  }

  /**
   * Display name and an https tile image (listViewIcon, else splash) for a replay map name; nothing is
   * downloaded beyond the cached list. null when the map is unknown or the list was never fetched (offline).
   */
  async info(map: string | null): Promise<{ displayName: string; image: string | null } | null> {
    if (!map) return null;
    const key = mapKey(map);
    const hit = (await this.transforms())?.maps.find((m) => m.mapId === key || m.displayName.toLowerCase() === key);
    if (!hit) return null;
    const image = hit.tileUrl && hit.tileUrl.startsWith("https://") ? hit.tileUrl : null;
    return { displayName: hit.displayName, image };
  }

  private transforms(): Promise<CacheFile | null> {
    this.fetching ??= this.loadList().finally(() => (this.fetching = null));
    return this.fetching;
  }

  private async loadList(): Promise<CacheFile | null> {
    const now = (this.opts.now ?? Date.now)();
    const file = join(this.opts.dir, "maps.json");
    if (!this.list) {
      try {
        this.list = CacheFile.parse(JSON.parse(await readFile(file, "utf8")));
      } catch {
        this.list = null;
      }
    }
    if (this.list?.v === CACHE_V && now - this.list.fetchedAt < (this.opts.maxAgeMs ?? 7 * 86_400_000)) return this.list;
    if (now - this.failedAt < RETRY_MS) return this.list;
    try {
      const res = await this.fetchFn(MAPS_API_URL, { signal: AbortSignal.timeout(10_000) });
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const body = ApiMaps.parse(await res.json());
      const maps: CacheFile["maps"] = [];
      for (const raw of body.data) {
        const m = ApiMap.safeParse(raw);
        if (!m.success) continue; // e.g. the Range has no transform
        maps.push({
          mapId: mapKey(m.data.mapUrl),
          displayName: m.data.displayName,
          xMultiplier: m.data.xMultiplier,
          yMultiplier: m.data.yMultiplier,
          xScalarToAdd: m.data.xScalarToAdd,
          yScalarToAdd: m.data.yScalarToAdd,
          imageUrl: m.data.displayIcon,
          tileUrl: m.data.listViewIcon ?? m.data.splash ?? null,
        });
      }
      this.list = { v: CACHE_V, fetchedAt: now, maps };
      await mkdir(this.opts.dir, { recursive: true });
      await writeFile(file, JSON.stringify(this.list));
    } catch (e) {
      this.failedAt = now;
      this.log("warn", "viewer: minimap list fetch failed, using cache", { error: String(e), cached: !!this.list });
    }
    return this.list;
  }

  private async image(m: MinimapTransform): Promise<string | null> {
    const file = join(this.opts.dir, `${m.mapId.replace(/[^a-z0-9_-]/gi, "_")}.png`);
    try {
      if ((await stat(file)).size > 0) return toDataUrl(await readFile(file));
    } catch {
      // not cached yet
    }
    if (!m.imageUrl) return null;
    try {
      const res = await this.fetchFn(m.imageUrl, { signal: AbortSignal.timeout(15_000) });
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const buf = Buffer.from(await res.arrayBuffer());
      if (buf.length > 8 * 1024 * 1024) throw new Error("minimap image too large");
      await mkdir(this.opts.dir, { recursive: true });
      await writeFile(file, buf);
      return toDataUrl(buf);
    } catch (e) {
      this.log("warn", "viewer: minimap image fetch failed", { map: m.mapId, error: String(e) });
      return null;
    }
  }
}

const RETRY_MS = 5 * 60_000;
const toDataUrl = (b: Buffer) => `data:image/png;base64,${b.toString("base64")}`;
