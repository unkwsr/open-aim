/**
 * Map walls for line-of-sight checks: a triangle soup (9 numbers per triangle,
 * replay cm, Z up) sorted into a 2D grid of columns. `blocked(a, b)` walks the
 * columns under the segment (Amanatides & Woo) and tests each triangle once
 * (Möller–Trumbore, both faces). No allocation per query: ~1-5 µs a line on a
 * VALORANT map's ~20k collision triangles.
 */
export class Walls {
  /** Per triangle: v0 (3), e1 (3), e2 (3). */
  private readonly geo: Float32Array;
  /** Per triangle: z min, z max. */
  private readonly zr: Float32Array;
  /** Cell c holds the triangles list[start[c] .. start[c + 1]). */
  private readonly start: Uint32Array;
  private readonly list: Uint32Array;
  /** Last ray that tested each triangle (a triangle spans several cells). */
  private readonly seen: Uint32Array;
  private ray = 0;
  private readonly x0: number;
  private readonly y0: number;
  private readonly nx: number;
  private readonly ny: number;
  readonly count: number;

  constructor(tris: Float32Array, private readonly cellCm = 400) {
    const n = Math.floor(tris.length / 9);
    const v = (k: number) => tris[k] ?? 0;
    this.count = n;
    this.geo = new Float32Array(n * 9);
    this.zr = new Float32Array(n * 2);
    this.seen = new Uint32Array(n);
    let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
    for (let t = 0; t < n; t++) {
      const o = t * 9;
      for (let k = 0; k < 9; k += 3) {
        x0 = Math.min(x0, v(o + k));
        x1 = Math.max(x1, v(o + k));
        y0 = Math.min(y0, v(o + k + 1));
        y1 = Math.max(y1, v(o + k + 1));
      }
      for (let k = 0; k < 3; k++) {
        this.geo[o + k] = v(o + k);
        this.geo[o + 3 + k] = v(o + 3 + k) - v(o + k);
        this.geo[o + 6 + k] = v(o + 6 + k) - v(o + k);
      }
      this.zr[t * 2] = Math.min(v(o + 2), v(o + 5), v(o + 8));
      this.zr[t * 2 + 1] = Math.max(v(o + 2), v(o + 5), v(o + 8));
    }
    if (n === 0) x0 = y0 = x1 = y1 = 0;
    this.x0 = Math.floor(x0 / cellCm) * cellCm;
    this.y0 = Math.floor(y0 / cellCm) * cellCm;
    this.nx = Math.floor((x1 - this.x0) / cellCm) + 1;
    this.ny = Math.floor((y1 - this.y0) / cellCm) + 1;

    // Two passes (count, fill) into a compact CSR layout.
    const cells = (t: number, fn: (c: number) => void) => {
      const o = t * 9;
      const i0 = this.ci(Math.min(v(o), v(o + 3), v(o + 6)));
      const i1 = this.ci(Math.max(v(o), v(o + 3), v(o + 6)));
      const j0 = this.cj(Math.min(v(o + 1), v(o + 4), v(o + 7)));
      const j1 = this.cj(Math.max(v(o + 1), v(o + 4), v(o + 7)));
      for (let i = i0; i <= i1; i++) for (let j = j0; j <= j1; j++) fn(i * this.ny + j);
    };
    const start = new Uint32Array(this.nx * this.ny + 1);
    for (let t = 0; t < n; t++) cells(t, (c) => (start[c + 1] = (start[c + 1] ?? 0) + 1));
    for (let c = 1; c < start.length; c++) start[c] = (start[c] ?? 0) + (start[c - 1] ?? 0);
    this.start = start;
    this.list = new Uint32Array(start[start.length - 1] ?? 0);
    const fill = start.slice(0, -1);
    for (let t = 0; t < n; t++) {
      cells(t, (c) => {
        const at = fill[c] ?? 0;
        this.list[at] = t;
        fill[c] = at + 1;
      });
    }
  }

  private ci(x: number): number {
    return Math.min(this.nx - 1, Math.max(0, Math.floor((x - this.x0) / this.cellCm)));
  }

  private cj(y: number): number {
    return Math.min(this.ny - 1, Math.max(0, Math.floor((y - this.y0) / this.cellCm)));
  }

  /** Is there a wall strictly between a and b? */
  blocked(a: { x: number; y: number; z: number }, b: { x: number; y: number; z: number }): boolean {
    if (this.count === 0) return false;
    const ax = a.x, ay = a.y, az = a.z;
    const dx = b.x - ax, dy = b.y - ay, dz = b.z - az;
    const zlo = Math.min(az, b.z), zhi = Math.max(az, b.z);
    if (this.ray === 0xffffffff) {
      this.seen.fill(0);
      this.ray = 0;
    }
    const ray = ++this.ray;
    const cs = this.cellCm;

    // Clip the 2D segment to the grid: outside it there are no walls.
    let tIn = 0, tOut = 1;
    const clip = (p: number, d: number, lo: number, hi: number): boolean => {
      if (d === 0) return p >= lo && p <= hi;
      const u = (lo - p) / d, w = (hi - p) / d;
      tIn = Math.max(tIn, Math.min(u, w));
      tOut = Math.min(tOut, Math.max(u, w));
      return true;
    };
    if (!clip(ax, dx, this.x0, this.x0 + this.nx * cs) || !clip(ay, dy, this.y0, this.y0 + this.ny * cs) || tIn > tOut) return false;

    let i = this.ci(ax + dx * tIn);
    let j = this.cj(ay + dy * tIn);
    const si = dx > 0 ? 1 : dx < 0 ? -1 : 0;
    const sj = dy > 0 ? 1 : dy < 0 ? -1 : 0;
    const ddx = si ? cs / Math.abs(dx) : Infinity;
    const ddy = sj ? cs / Math.abs(dy) : Infinity;
    let ti = si ? (this.x0 + (i + (si > 0 ? 1 : 0)) * cs - ax) / dx : Infinity;
    let tj = sj ? (this.y0 + (j + (sj > 0 ? 1 : 0)) * cs - ay) / dy : Infinity;
    const g = this.geo, zr = this.zr, list = this.list, start = this.start, seen = this.seen;
    for (;;) {
      const c = i * this.ny + j;
      for (let k = start[c] ?? 0, end = start[c + 1] ?? 0; k < end; k++) {
        const t = list[k] ?? 0;
        if (seen[t] === ray) continue;
        seen[t] = ray;
        if ((zr[t * 2 + 1] ?? 0) < zlo || (zr[t * 2] ?? 0) > zhi) continue;
        // Möller–Trumbore, both faces, within the open segment.
        const o = t * 9;
        const e1x = g[o + 3] ?? 0, e1y = g[o + 4] ?? 0, e1z = g[o + 5] ?? 0;
        const e2x = g[o + 6] ?? 0, e2y = g[o + 7] ?? 0, e2z = g[o + 8] ?? 0;
        const px = dy * e2z - dz * e2y, py = dz * e2x - dx * e2z, pz = dx * e2y - dy * e2x;
        const det = e1x * px + e1y * py + e1z * pz;
        if (det > -1e-9 && det < 1e-9) continue;
        const inv = 1 / det;
        const sx = ax - (g[o] ?? 0), sy = ay - (g[o + 1] ?? 0), sz = az - (g[o + 2] ?? 0);
        const u = (sx * px + sy * py + sz * pz) * inv;
        if (u < 0 || u > 1) continue;
        const qx = sy * e1z - sz * e1y, qy = sz * e1x - sx * e1z, qz = sx * e1y - sy * e1x;
        const w = (dx * qx + dy * qy + dz * qz) * inv;
        if (w < 0 || u + w > 1) continue;
        const f = (e2x * qx + e2y * qy + e2z * qz) * inv;
        if (f > 0 && f < 1) return true;
      }
      if (Math.min(ti, tj) > tOut) return false;
      if (ti < tj) {
        i += si;
        ti += ddx;
      } else {
        j += sj;
        tj += ddy;
      }
      if (i < 0 || j < 0 || i >= this.nx || j >= this.ny) return false;
    }
  }
}
