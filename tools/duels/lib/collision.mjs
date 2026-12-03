// Collision ray casting for the duel setup tools.
//
// Reads an upstream map's collision sidecar and builds a BVH over its walkable triangle
// set. Coordinates are studio meters, +Y up, matching drill docs/TRACES.md. Verified
// 2026-12-02 against traces/ascent-step.jsonl and ascent-wall.jsonl: grounded feet sit on
// the floor ray hit (0 m on flat ground, 0.033 m on slopes at the 0.42 m capsule radius).
import { existsSync, readFileSync } from 'node:fs';
import { join } from 'node:path';

// Upstream's walkable ground rule: cos(44.765 degrees). docs/TRACES.md.
export const WALK_COS = Math.cos((44.765 * Math.PI) / 180);

const LEAF_TRIS = 8;

function buildTriangleSoup(collision) {
  const names = collision.walkSets ?? ['pawn', 'greybox'];
  // Upstream's row-major matrices already convert local vertices to studio meters. Most
  // maps store centimeter vertices, Icebox and Pearl store GLB metres; the matrix carries
  // the scale either way, so no extra factor belongs here.
  const out = [];
  for (const name of names) {
    const set = collision.sets?.[name];
    if (!set || !set.count) continue;
    for (let i = 0; i < set.count; i++) {
      const prim = collision.prims[set.prim[i]];
      const m = set.m;
      const o = i * 12;
      const det =
        m[o] * (m[o + 5] * m[o + 10] - m[o + 6] * m[o + 9]) -
        m[o + 1] * (m[o + 4] * m[o + 10] - m[o + 6] * m[o + 8]) +
        m[o + 2] * (m[o + 4] * m[o + 9] - m[o + 5] * m[o + 8]);
      const flip = det > 0;
      for (let t = 0; t < prim.tris; t++) {
        const ia = prim.idx[t * 3];
        const ib = prim.idx[t * 3 + (flip ? 2 : 1)];
        const ic = prim.idx[t * 3 + (flip ? 1 : 2)];
        for (const v of [ia, ib, ic]) {
          const lx = prim.pos[v * 3];
          const ly = prim.pos[v * 3 + 1];
          const lz = prim.pos[v * 3 + 2];
          out.push(
            m[o] * lx + m[o + 1] * ly + m[o + 2] * lz + m[o + 3],
            m[o + 4] * lx + m[o + 5] * ly + m[o + 6] * lz + m[o + 7],
            m[o + 8] * lx + m[o + 9] * ly + m[o + 10] * lz + m[o + 11],
          );
        }
      }
    }
  }
  return Float64Array.from(out);
}

class Bvh {
  constructor(tris) {
    this.tris = tris;
    this.count = tris.length / 9;
    const order = new Int32Array(this.count);
    const cx = new Float32Array(this.count);
    const cy = new Float32Array(this.count);
    const cz = new Float32Array(this.count);
    for (let i = 0; i < this.count; i++) {
      order[i] = i;
      const o = i * 9;
      cx[i] = (tris[o] + tris[o + 3] + tris[o + 6]) / 3;
      cy[i] = (tris[o + 1] + tris[o + 4] + tris[o + 7]) / 3;
      cz[i] = (tris[o + 2] + tris[o + 5] + tris[o + 8]) / 3;
    }
    this.cx = cx;
    this.cy = cy;
    this.cz = cz;
    this.minX = [];
    this.minY = [];
    this.minZ = [];
    this.maxX = [];
    this.maxY = [];
    this.maxZ = [];
    this.left = [];
    this.right = [];
    this.start = [];
    this.countAt = [];
    this.root = this.#build(order, 0, this.count);
    this.leafOrder = order;
  }

  #build(order, lo, hi) {
    const node = this.minX.length;
    let minX = Infinity;
    let minY = Infinity;
    let minZ = Infinity;
    let maxX = -Infinity;
    let maxY = -Infinity;
    let maxZ = -Infinity;
    let cminX = Infinity;
    let cminY = Infinity;
    let cminZ = Infinity;
    let cmaxX = -Infinity;
    let cmaxY = -Infinity;
    let cmaxZ = -Infinity;
    for (let i = lo; i < hi; i++) {
      const t = order[i] * 9;
      for (let k = 0; k < 3; k++) {
        const x = this.tris[t + k * 3];
        const y = this.tris[t + k * 3 + 1];
        const z = this.tris[t + k * 3 + 2];
        if (x < minX) minX = x;
        if (y < minY) minY = y;
        if (z < minZ) minZ = z;
        if (x > maxX) maxX = x;
        if (y > maxY) maxY = y;
        if (z > maxZ) maxZ = z;
      }
      const c = order[i];
      if (this.cx[c] < cminX) cminX = this.cx[c];
      if (this.cy[c] < cminY) cminY = this.cy[c];
      if (this.cz[c] < cminZ) cminZ = this.cz[c];
      if (this.cx[c] > cmaxX) cmaxX = this.cx[c];
      if (this.cy[c] > cmaxY) cmaxY = this.cy[c];
      if (this.cz[c] > cmaxZ) cmaxZ = this.cz[c];
    }
    this.minX.push(minX);
    this.minY.push(minY);
    this.minZ.push(minZ);
    this.maxX.push(maxX);
    this.maxY.push(maxY);
    this.maxZ.push(maxZ);
    this.left.push(-1);
    this.right.push(-1);
    this.start.push(lo);
    this.countAt.push(hi - lo);
    const ex = cmaxX - cminX;
    const ey = cmaxY - cminY;
    const ez = cmaxZ - cminZ;
    if (hi - lo <= LEAF_TRIS || Math.max(ex, ey, ez) < 1e-6) return node;
    const axis = ex >= ey && ex >= ez ? 0 : ey >= ez ? 1 : 2;
    const array = axis === 0 ? this.cx : axis === 1 ? this.cy : this.cz;
    const sub = Array.from(order.subarray(lo, hi));
    sub.sort((a, b) => array[a] - array[b] || a - b);
    order.set(sub, lo);
    const mid = (lo + hi) >> 1;
    this.start[node] = 0;
    this.countAt[node] = 0;
    this.left[node] = this.#build(order, lo, mid);
    this.right[node] = this.#build(order, mid, hi);
    return node;
  }

  // Returns { t, x, y, z, nx, ny, nz } for the nearest triangle hit along a unit
  // direction, or null. Triangles are double sided.
  raycast(ox, oy, oz, dx, dy, dz, maxDist = Infinity) {
    const ix = 1 / (dx || 1e-30);
    const iy = 1 / (dy || 1e-30);
    const iz = 1 / (dz || 1e-30);
    const stack = new Int32Array(96);
    let sp = 0;
    stack[sp++] = this.root;
    let best = maxDist;
    let bx = 0;
    let by = 0;
    let bz = 0;
    let bnx = 0;
    let bny = 0;
    let bnz = 0;
    let found = false;
    const tris = this.tris;
    while (sp > 0) {
      const node = stack[--sp];
      let tmin = (this.minX[node] - ox) * ix;
      let tmax = (this.maxX[node] - ox) * ix;
      if (tmin > tmax) [tmin, tmax] = [tmax, tmin];
      let a = (this.minY[node] - oy) * iy;
      let b = (this.maxY[node] - oy) * iy;
      if (a > b) [a, b] = [b, a];
      if (a > tmin) tmin = a;
      if (b < tmax) tmax = b;
      a = (this.minZ[node] - oz) * iz;
      b = (this.maxZ[node] - oz) * iz;
      if (a > b) [a, b] = [b, a];
      if (a > tmin) tmin = a;
      if (b < tmax) tmax = b;
      if (tmax < 0 || tmin > best) continue;
      if (this.left[node] < 0) {
        const s = this.start[node];
        const e = s + this.countAt[node];
        for (let i = s; i < e; i++) {
          const o = orderless(this, i);
          const t = rayTriangle(tris, o, ox, oy, oz, dx, dy, dz, best);
          if (t !== null && t < best) {
            best = t;
            bx = ox + dx * t;
            by = oy + dy * t;
            bz = oz + dz * t;
            const p = o * 9;
            const e1x = tris[p + 3] - tris[p];
            const e1y = tris[p + 4] - tris[p + 1];
            const e1z = tris[p + 5] - tris[p + 2];
            const e2x = tris[p + 6] - tris[p];
            const e2y = tris[p + 7] - tris[p + 1];
            const e2z = tris[p + 8] - tris[p + 2];
            bnx = e1y * e2z - e1z * e2y;
            bny = e1z * e2x - e1x * e2z;
            bnz = e1x * e2y - e1y * e2x;
            const len = Math.hypot(bnx, bny, bnz) || 1;
            bnx /= len;
            bny /= len;
            bnz /= len;
            found = true;
          }
        }
      } else {
        stack[sp++] = this.left[node];
        stack[sp++] = this.right[node];
      }
    }
    return found ? { t: best, x: bx, y: by, z: bz, nx: bnx, ny: bny, nz: bnz } : null;
  }
}

// The BVH sorts an order array that the class keeps private on purpose; leaves store the
// sorted slot range, so this helper needs the instance. Kept outside the class to keep the
// traversal loop free of destructuring.
function orderless(bvh, slot) {
  return bvh.leafOrder[slot];
}

function rayTriangle(tris, tri, ox, oy, oz, dx, dy, dz, maxDist) {
  const o = tri * 9;
  const e1x = tris[o + 3] - tris[o];
  const e1y = tris[o + 4] - tris[o + 1];
  const e1z = tris[o + 5] - tris[o + 2];
  const e2x = tris[o + 6] - tris[o];
  const e2y = tris[o + 7] - tris[o + 1];
  const e2z = tris[o + 8] - tris[o + 2];
  const px = dy * e2z - dz * e2y;
  const py = dz * e2x - dx * e2z;
  const pz = dx * e2y - dy * e2x;
  const det = e1x * px + e1y * py + e1z * pz;
  if (det > -1e-12 && det < 1e-12) return null;
  const inv = 1 / det;
  const tx = ox - tris[o];
  const ty = oy - tris[o + 1];
  const tz = oz - tris[o + 2];
  const u = (tx * px + ty * py + tz * pz) * inv;
  if (u < 0 || u > 1) return null;
  const qx = ty * e1z - tz * e1y;
  const qy = tz * e1x - tx * e1z;
  const qz = tx * e1y - ty * e1x;
  const v = (dx * qx + dy * qy + dz * qz) * inv;
  if (v < 0 || u + v > 1) return null;
  const t = (e2x * qx + e2y * qy + e2z * qz) * inv;
  return t > 1e-6 && t <= maxDist ? t : null;
}

export class MapGeometry {
  constructor(mapId, collision, minimap) {
    this.mapId = mapId;
    this.collision = collision;
    this.minimap = minimap;
    this.tris = buildTriangleSoup(collision);
    this.bvh = new Bvh(this.tris);
    let minX = Infinity;
    let minY = Infinity;
    let minZ = Infinity;
    let maxX = -Infinity;
    let maxY = -Infinity;
    let maxZ = -Infinity;
    for (let i = 0; i < this.tris.length; i += 3) {
      const x = this.tris[i];
      const y = this.tris[i + 1];
      const z = this.tris[i + 2];
      if (x < minX) minX = x;
      if (y < minY) minY = y;
      if (z < minZ) minZ = z;
      if (x > maxX) maxX = x;
      if (y > maxY) maxY = y;
      if (z > maxZ) maxZ = z;
    }
    this.bounds = { minX, minY, minZ, maxX, maxY, maxZ };
  }

  raycast(origin, dir, maxDist = Infinity) {
    return this.bvh.raycast(origin.x, origin.y, origin.z, dir.x, dir.y, dir.z, maxDist);
  }

  // Nearest downward surface below (x, z), searching from fromY down maxDown meters.
  // Skips surfaces too steep to stand on.
  floorAt(x, z, fromY, maxDown = 4) {
    let y = fromY;
    const floorTop = fromY - maxDown;
    for (let i = 0; i < 8 && y > floorTop; i++) {
      const hit = this.bvh.raycast(x, y, z, 0, -1, 0, y - floorTop);
      if (!hit) return null;
      if (hit.ny >= WALK_COS) return hit;
      y = hit.y - 0.01;
    }
    return null;
  }

  // All walkable downward surfaces under (x, z) from fromY, top to bottom.
  floorCandidates(x, z, fromY, maxDown = 8) {
    const out = [];
    let y = fromY;
    const floorTop = fromY - maxDown;
    for (let i = 0; i < 8 && y > floorTop; i++) {
      const hit = this.bvh.raycast(x, y, z, 0, -1, 0, y - floorTop);
      if (!hit) break;
      if (hit.ny >= WALK_COS) {
        if (!out.some((h) => Math.abs(h.y - hit.y) < 0.02)) out.push(hit);
      }
      y = hit.y - 0.01;
    }
    return out;
  }

  insideBounds(x, z, margin = 0.6) {
    const b = this.bounds;
    return x > b.minX + margin && x < b.maxX - margin && z > b.minZ + margin && z < b.maxZ - margin;
  }
}

const MAP_DIRS = ['app/site/aim-maps', 'base/aim-maps'];

function findMapFile(upstreamDir, mapId, suffix) {
  for (const dir of MAP_DIRS) {
    const path = join(upstreamDir, dir, `${mapId}${suffix}`);
    if (existsSync(path)) return path;
  }
  return null;
}

export function loadGeometry(upstreamDir, mapId) {
  const collisionPath = findMapFile(upstreamDir, mapId, '.collision.json');
  const minimapPath = findMapFile(upstreamDir, mapId, '.minimap.json');
  if (!collisionPath) throw new Error(`No collision file for map ${mapId} under ${upstreamDir}`);
  if (!minimapPath) throw new Error(`No minimap file for map ${mapId} under ${upstreamDir}`);
  const collision = JSON.parse(readFileSync(collisionPath, 'utf8'));
  const minimap = JSON.parse(readFileSync(minimapPath, 'utf8'));
  return new MapGeometry(mapId, collision, minimap);
}
