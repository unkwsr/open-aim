// Shared geometric checks for duel setups. Drafting and validation both call these
// primitives, but each tool makes its own acceptance decisions and samples its own points.
import { WALK_COS } from './collision.mjs';

export const LIMITS = Object.freeze({
  eyeHeight: 1.75, // standing eye height, docs/TRACES.md
  capsuleRadius: 0.42,
  wallClearance: 0.42,
  headroom: 1.78,
  floorTolerance: 0.12,
  minDistance: 8,
  maxDistance: 45,
  meetRadius: 5,
  minSetups: 8,
  maxSetups: 20,
});

const HORIZONTAL = Array.from({ length: 8 }, (_, i) => {
  const a = (i * Math.PI) / 4;
  return { x: Math.cos(a), y: 0, z: Math.sin(a) };
});

export function distance(a, b) {
  return Math.hypot(a.x - b.x, a.z - b.z);
}

export function distance3(a, b) {
  return Math.hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

// Yaw convention from docs/TRACES.md: 0 faces -Z and positive yaw turns toward -X.
export function yawTo(from, to) {
  return Math.atan2(-(to.x - from.x), -(to.z - from.z));
}

export function normalizeYaw(yaw) {
  let y = yaw;
  while (y <= -Math.PI) y += Math.PI * 2;
  while (y > Math.PI) y -= Math.PI * 2;
  return y;
}

// A stand point is a floor position with headroom and capsule clearance from walls.
// expectY anchors it to one floor level so areas never straddle a step or a ledge.
export function standAt(geometry, x, z, expectY, opts = {}) {
  const tolerance = opts.tolerance ?? LIMITS.floorTolerance;
  const clearance = opts.clearance ?? LIMITS.wallClearance;
  const maxDown = opts.maxDown ?? 1.4;
  const floor = geometry.floorAt(x, z, expectY + maxDown, maxDown + tolerance + 0.6);
  if (!floor) return { ok: false, reason: 'no floor' };
  if (Math.abs(floor.y - expectY) > tolerance) return { ok: false, reason: 'floor offset' };
  if (!geometry.insideBounds(x, z)) return { ok: false, reason: 'outside map' };
  if (floor.ny < WALK_COS) return { ok: false, reason: 'too steep' };
  const head = geometry.raycast({ x, y: floor.y + 0.04, z }, { x: 0, y: 1, z: 0 }, LIMITS.headroom);
  if (head) return { ok: false, reason: 'no headroom' };
  for (const dir of HORIZONTAL) {
    const wall = geometry.raycast({ x, y: floor.y + 0.35, z }, dir, clearance);
    if (wall) return { ok: false, reason: 'inside wall' };
  }
  return { ok: true, floor: floor.y, ny: floor.ny };
}

export function eye(point) {
  return { x: point.x, y: point.y + LIMITS.eyeHeight, z: point.z };
}

// True when nothing blocks the eye-height segment between two floor points.
export function eyeLineOfSight(geometry, a, b) {
  const ea = eye(a);
  const eb = eye(b);
  const dx = eb.x - ea.x;
  const dy = eb.y - ea.y;
  const dz = eb.z - ea.z;
  const len = Math.hypot(dx, dy, dz);
  if (len < 0.2) return true;
  const inv = 1 / len;
  const hit = geometry.raycast(ea, { x: dx * inv, y: dy * inv, z: dz * inv }, len - 0.06);
  return !hit;
}

// Walk line: floors at quarters of the segment stay within 0.45 m of the straight line,
// and the segment is clear at knee and chest height. This is a straight-line reachability
// proxy, not a path search; the validator uses the same rule so drafts fail loudly.
export function walkLineClear(geometry, a, b, maxRise = 0.45) {
  for (let i = 1; i <= 3; i++) {
    const t = i / 4;
    const x = a.x + (b.x - a.x) * t;
    const z = a.z + (b.z - a.z) * t;
    const expect = a.y + (b.y - a.y) * t;
    const hit = geometry.floorAt(x, z, expect + 1.0, 2.0);
    if (!hit) return false;
    if (Math.abs(hit.y - expect) > maxRise) return false;
    if (hit.ny < WALK_COS) return false;
  }
  for (const h of [0.9]) {
    const from = { x: a.x, y: a.y + h, z: a.z };
    const dx = b.x - a.x;
    const dy = b.y - a.y;
    const dz = b.z - a.z;
    const len = Math.hypot(dx, dy, dz);
    const inv = 1 / len;
    if (geometry.raycast(from, { x: dx * inv, y: dy * inv, z: dz * inv }, len - 0.06)) return false;
  }
  return true;
}

// Fit the largest axis-aligned 0.9 m-to-0.3 m square around an anchor whose nine sample
// points all pass standAt on the anchor's floor level.
export function fitArea(geometry, anchor, maxHalf = 0.45) {
  const halves = [];
  for (let h = maxHalf; h >= 0.14; h -= 0.06) halves.push(h);
  for (const half of halves) {
    const xs = [anchor.x - half, anchor.x, anchor.x + half];
    const zs = [anchor.z - half, anchor.z, anchor.z + half];
    let floorMin = Infinity;
    let floorMax = -Infinity;
    let ok = true;
    for (const x of xs) {
      for (const z of zs) {
        const s = standAt(geometry, x, z, anchor.y);
        if (!s.ok) {
          ok = false;
          break;
        }
        floorMin = Math.min(floorMin, s.floor);
        floorMax = Math.max(floorMax, s.floor);
      }
      if (!ok) break;
    }
    if (!ok) continue;
    return {
      ok: true,
      half,
      area: [
        [round(anchor.x - half), round(floorMin - 0.02), round(anchor.z - half)],
        [round(anchor.x + half), round(floorMax + 0.02), round(anchor.z + half)],
      ],
      center: { x: anchor.x, y: (floorMin + floorMax) / 2, z: anchor.z },
      floorMin,
      floorMax,
    };
  }
  return { ok: false };
}

export function areaCenter(area) {
  return {
    x: (area[0][0] + area[1][0]) / 2,
    y: (area[0][1] + area[1][1]) / 2,
    z: (area[0][2] + area[1][2]) / 2,
  };
}

// Grid samples across an area box for independent rechecks.
export function areaSamples(area, steps = 3) {
  const out = [];
  for (let i = 0; i < steps; i++) {
    const tx = steps === 1 ? 0.5 : i / (steps - 1);
    for (let j = 0; j < steps; j++) {
      const tz = steps === 1 ? 0.5 : j / (steps - 1);
      out.push({
        x: area[0][0] + (area[1][0] - area[0][0]) * tx,
        z: area[0][2] + (area[1][2] - area[0][2]) * tz,
        y: (area[0][1] + area[1][1]) / 2,
      });
    }
  }
  return out;
}

// Find a spot within meetRadius of `from` that stands, is a walkable straight line from
// `from`, and sees `target`. Points farther from `from` are preferred so the duel opens at
// a sensible distance rather than at the spawn itself.
export const MEET_STATS = {
  calls: 0,
  noVisible: 0,
  noStand: 0,
  noSecondLos: 0,
  noWalk: 0,
  ok: 0,
};

export function meetSpot(geometry, from, target, radius = LIMITS.meetRadius) {
  MEET_STATS.calls++;
  const points = [];
  const step = 0.5;
  for (let dx = -radius; dx <= radius + 1e-9; dx += step) {
    for (let dz = -radius; dz <= radius + 1e-9; dz += step) {
      if (Math.hypot(dx, dz) > radius + 1e-9) continue;
      if (Math.hypot(dx, dz) < 0.35) continue;
      points.push({ x: from.x + dx, z: from.z + dz });
    }
  }
  // Cheap pass first: most spawn areas never see the enemy within the radius at all.
  const visible = [];
  for (const p of points) {
    if (eyeLineOfSight(geometry, { x: p.x, y: from.y, z: p.z }, target)) visible.push(p);
  }
  if (!visible.length) {
    MEET_STATS.noVisible++;
    return null;
  }
  visible.sort((a, b) => distance(b, from) - distance(a, from));
  for (const p of visible) {
    const s = standAt(geometry, p.x, p.z, from.y, { tolerance: 0.6, clearance: 0.08 });
    if (!s.ok) {
      MEET_STATS.noStand++;
      continue;
    }
    const point = { x: p.x, y: s.floor, z: p.z };
    if (!eyeLineOfSight(geometry, point, target)) {
      MEET_STATS.noSecondLos++;
      continue;
    }
    if (!walkLineClear(geometry, from, point)) {
      MEET_STATS.noWalk++;
      continue;
    }
    MEET_STATS.ok++;
    return { point, distance: distance(point, from) };
  }
  return null;
}

// True when no sampled point of either spawn area sees any sampled point of the other.
// Areas are small (0.3 m to 0.9 m), so the nine-point grid covers the practical spread of
// a random spawn position.
export function fullyHidden(geometry, areaA, areaB, steps = 3) {
  const a = areaSamples(areaA, steps);
  const b = areaSamples(areaB, steps);
  for (const p of a) {
    for (const q of b) {
      if (eyeLineOfSight(geometry, p, q)) return false;
    }
  }
  return true;
}

export function round(value, digits = 4) {
  const f = 10 ** digits;
  return Math.round(value * f) / f;
}

export function slug(text) {
  return plainSlug(String(text))
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, '-')
    .replace(/^-+|-+$/g, '');
}

function plainSlug(text) {
  return text.replace(new RegExp('[' + String.fromCharCode(0x2013, 0x2014) + ']', 'g'), ' ');
}
