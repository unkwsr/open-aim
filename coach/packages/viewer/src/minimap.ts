import type { MinimapTransform, TrackSample, Vec3 } from "@vaim-coach/contracts";

/** Point on the minimap, normalised to [0, 1] (x right, y down). */
export interface MapPoint {
  x: number;
  y: number;
}

/**
 * World (cm) → minimap, as valorant-api.com documents it: the game's Y axis
 * drives the image's x and the game's X axis drives the image's y.
 *: the axis order must be checked against a known spawn,
 * which is why every direction below is derived by mapping two points.
 */
export function worldToMap(t: MinimapTransform, pos: Vec3): MapPoint {
  return {
    x: pos[1] * t.xMultiplier + t.xScalarToAdd,
    y: pos[0] * t.yMultiplier + t.yScalarToAdd,
  };
}

/** Unit view direction in world space. Yaw grows to the right (UE, left-handed). Pitch: up positive. */
export function viewDir(yawDeg: number, pitchDeg = 0): Vec3 {
  const y = (yawDeg * Math.PI) / 180;
  const p = (pitchDeg * Math.PI) / 180;
  return [Math.cos(p) * Math.cos(y), Math.cos(p) * Math.sin(y), Math.sin(p)];
}

export function add(a: Vec3, b: Vec3, k = 1): Vec3 {
  return [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k];
}

export function dist(a: Vec3, b: Vec3): number {
  return Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

/**
 * Fallback when no minimap is cached (offline, unknown map): fit the round's
 * positions into the square with a margin, keeping valorant-api's axis order.
 */
export function fitTransform(samples: readonly TrackSample[], mapId = "unknown", margin = 0.06): MinimapTransform {
  let minX = Infinity;
  let maxX = -Infinity;
  let minY = Infinity;
  let maxY = -Infinity;
  for (const s of samples) {
    minX = Math.min(minX, s.pos[0]);
    maxX = Math.max(maxX, s.pos[0]);
    minY = Math.min(minY, s.pos[1]);
    maxY = Math.max(maxY, s.pos[1]);
  }
  if (!Number.isFinite(minX)) {
    minX = minY = -1000;
    maxX = maxY = 1000;
  }
  const span = Math.max(maxX - minX, maxY - minY, 1);
  const k = (1 - 2 * margin) / span;
  // Centre the shorter axis.
  const offY = margin + ((span - (maxY - minY)) * k) / 2;
  const offX = margin + ((span - (maxX - minX)) * k) / 2;
  return {
    mapId,
    xMultiplier: k,
    xScalarToAdd: offY - minY * k,
    // Negative like valorant-api's own maps: world +X points up, so the
    // left-handed world is seen from above (not mirrored).
    yMultiplier: -k,
    yScalarToAdd: offX + maxX * k,
    imageUrl: null,
  };
}
