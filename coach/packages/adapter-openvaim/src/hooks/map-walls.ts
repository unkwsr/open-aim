// Map walls of the user's openVaim install, for Coach's line-of-sight check. Node only, read-only:
// nothing is copied, changed or shipped (rules 1 and 8). Not part of the in-page bundle.
// Layout: resources/{site,base}/aim-maps/<map>.collision.json =
//   { prims: [{ name, pos: local UE cm xyz[], idx: [] }], sets: { pawn|projectile|kill|greybox|gameplay:
//     { count, prim: primIndex[count], m: 12 per instance, 3x4 row-major } } }.
// world = m * local is openVaim map space (metres, Y up) = UE (Y, Z, -X) / 100; the instance matrix already
// carries the axis swap and the 0.01 scale.
// Only "pawn" (the blocking volumes players collide with, openVaim's walk set) is used: checked on three
// matches, bullets that hit cross it about as often as wallbangs happen (pistols, SMGs ~0%), while
// "greybox" holds dev blockout meshes and "projectile"/"kill"/"gameplay" are ability, death and door volumes.
import { existsSync, readdirSync } from "node:fs";
import { readFile } from "node:fs/promises";
import { join } from "node:path";
import type { ProbeResult } from "@vaim-coach/contracts";
import { webRoots, type GameInstall } from "./clip-assets.js";
import { fail, ok } from "./types.js";

/** Collision sets that block sight. */
export const SIGHT_SETS = ["pawn"] as const;

interface Prim {
  pos: number[];
  idx: number[];
}
interface Set3x4 {
  count: number;
  prim: number[];
  m: number[];
}

const roots = (game: GameInstall) => webRoots(game).map((r) => join(r, "aim-maps"));
const fileOf = (game: GameInstall, id: string) => roots(game).map((d) => join(d, `${id}.collision.json`)).find(existsSync);

const isNums = (v: unknown): v is number[] => Array.isArray(v) && v.every((n) => typeof n === "number");

/**
 * Triangles of the map's walls in replay space (UE cm, Z up), 9 numbers per triangle.
 * `map`: the replay's map name ("Plummet"), which openVaim uses as file name.
 * null when the install has no collision for that map. Throws on a malformed file.
 */
export async function mapWalls(game: GameInstall, map: string): Promise<Float32Array | null> {
  const id = map.toLowerCase();
  if (!/^[a-z0-9_-]+$/.test(id)) throw new Error(`bad map name ${map}`);
  const file = fileOf(game, id);
  if (!file) return null;
  const j = JSON.parse(await readFile(file, "utf8")) as { prims?: unknown; sets?: Record<string, unknown> };
  if (!Array.isArray(j.prims) || typeof j.sets !== "object" || j.sets === null) throw new Error(`${id}.collision.json: no prims/sets`);
  const prims = j.prims as unknown[];
  const sets = SIGHT_SETS.map((s) => j.sets?.[s] as Partial<Set3x4> | undefined).filter((s): s is Set3x4 => !!s && typeof s.count === "number" && isNums(s.prim) && isNums(s.m));
  let n = 0;
  for (const s of sets) for (let i = 0; i < s.count; i++) n += ((prims[s.prim[i] ?? -1] as Partial<Prim> | undefined)?.idx?.length ?? 0) * 3;
  const out = new Float32Array(n);
  let o = 0;
  for (const s of sets) {
    if (s.prim.length < s.count || s.m.length < s.count * 12) throw new Error(`${id}.collision.json: short set`);
    for (let i = 0; i < s.count; i++) {
      const p = prims[s.prim[i] ?? -1] as Partial<Prim> | undefined;
      if (!p || !isNums(p.pos) || !isNums(p.idx)) throw new Error(`${id}.collision.json: bad prim ${s.prim[i]}`);
      const m = s.m.slice(i * 12, i * 12 + 12) as [number, number, number, number, number, number, number, number, number, number, number, number];
      for (const k of p.idx) {
        const x = p.pos[k * 3], y = p.pos[k * 3 + 1], z = p.pos[k * 3 + 2];
        if (x === undefined || y === undefined || z === undefined) throw new Error(`${id}.collision.json: index out of range`);
        // map space (metres, Y up) -> replay (UE cm): UE = (-mz, mx, my) * 100
        const mx = m[0] * x + m[1] * y + m[2] * z + m[3];
        const my = m[4] * x + m[5] * y + m[6] * z + m[7];
        const mz = m[8] * x + m[9] * y + m[10] * z + m[11];
        out[o++] = -mz * 100;
        out[o++] = mx * 100;
        out[o++] = my * 100;
      }
    }
  }
  return out;
}

export function probe(game: GameInstall): ProbeResult {
  try {
    const maps = roots(game).flatMap((d) => (existsSync(d) ? readdirSync(d) : [])).filter((f) => f.endsWith(".collision.json"));
    return maps.length > 0 ? ok(`${maps.length} maps with collision`) : fail("no map collision in the openVaim install");
  } catch (e) {
    return fail(String(e));
  }
}
