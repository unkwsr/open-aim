import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { mapWalls, probe } from "../src/hooks/map-walls.js";

// Made-up install with openVaim's collision layout; no game data.
// UE (x, y, z) cm -> map (y, z, -x) / 100, then +1 m along map x (= UE +100 cm along y).
const AXIS = [0, 0.01, 0, 1, 0, 0, 0.01, 0, -0.01, 0, 0, 0];
const prims = [
  { name: "Box_For_Volumes", verts: 3, tris: 1, pos: [0, 0, 0, 100, 0, 0, 0, 0, 300], idx: [0, 1, 2] },
  { name: "Other", verts: 3, tris: 1, pos: [0, 0, 0, 1, 0, 0, 0, 1, 0], idx: [0, 1, 2] },
];
const COLLISION = {
  map: "rook",
  space: "studio-m",
  prims,
  walkSets: ["pawn"],
  sets: {
    pawn: { count: 2, tris: 2, prim: [0, 0], m: [...AXIS, ...AXIS.map((v, i) => (i === 11 ? -5 : v))] },
    greybox: { count: 1, tris: 1, prim: [1], m: AXIS },
  },
  noCollision: [],
};

let root = "";
let exe = "";
beforeEach(() => {
  root = mkdtempSync(join(tmpdir(), "vaim-walls-"));
  exe = join(root, "openVaim.exe");
});
afterEach(() => rmSync(root, { recursive: true, force: true }));
const put = (text: string) => {
  const dir = join(root, "resources", "site", "aim-maps");
  mkdirSync(dir, { recursive: true });
  writeFileSync(join(dir, "rook.collision.json"), text);
};

describe("map walls", () => {
  it("reads the pawn set into replay space", async () => {
    put(JSON.stringify(COLLISION));
    expect(probe(exe).ok).toBe(true);
    const w = await mapWalls(exe, "Rook");
    if (!w) throw new Error("no walls");
    expect(w.length).toBe(18);
    const close = (a: ArrayLike<number>, b: number[]) => b.forEach((v, i) => expect(a[i]).toBeCloseTo(v, 3));
    close(w.slice(0, 9), [0, 100, 0, 100, 100, 0, 0, 100, 300]);
    // second instance: 5 m along map -z = +500 cm along UE x
    close(w.slice(9, 12), [500, 100, 0]);
  });

  it("is null without the file and throws on a broken one", async () => {
    expect(probe(exe).ok).toBe(false);
    expect(await mapWalls(exe, "Rook")).toBeNull();
    put('{"prims":[],"sets":{"pawn":{"count":1,"prim":[3],"m":[0,0,0,0,0,0,0,0,0,0,0,0]}}}');
    await expect(mapWalls(exe, "Rook")).rejects.toThrow(/bad prim/);
    await expect(mapWalls(exe, "../x")).rejects.toThrow(/bad map/);
  });
});
