import type { Zone } from "./types.js";

/**
 * Blueprint classes of smokes and walls, as seen in replays. Agents not listed are simply not drawn. Wall pieces are
 * measured (spacing of the pieces); smoke radii are approximate.
 */
const ZONES: Record<string, Pick<Zone, "kind" | "size">> = {
  GameObject_Smonk_NewSmoke_C: { kind: "smoke", size: 400 }, // Clove
  GameObject_Smonk_NewSmoke_PDS_C: { kind: "smoke", size: 400 }, // Clove, after death
  Zone_Wraith_4_Smoke_C: { kind: "smoke", size: 410 }, // Omen
  GameObject_Rift_E_SmokeZone_C: { kind: "smoke", size: 475 }, // Astra
  GameObject_Rift_E_SmokeZone_Fake_C: { kind: "smoke", size: 475 }, // Astra, pulled back
  GameObject_Wushu_4_SmokeZone_C: { kind: "smoke", size: 335 }, // Jett
  GameObject_Thorne_E_Wall_Segment_Fortifying_C: { kind: "wall", size: 260 }, // Sage
};
export const ZONE_CLASSES = Object.keys(ZONES);

export interface ZoneRow {
  cls: string;
  x: number;
  y: number;
  z: number;
  yaw: number;
  start: number;
  /** null: still there at the end. */
  end: number | null;
}

export const toZones = (rows: ZoneRow[]): Zone[] =>
  rows.flatMap((r) => {
    const k = ZONES[r.cls];
    return k ? [{ ...k, x: r.x, y: r.y, z: r.z, yaw: r.yaw, start_ms: r.start, end_ms: r.end ?? Number.MAX_SAFE_INTEGER }] : [];
  });
