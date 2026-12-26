import { describe, expect, it } from "vitest";
import { Walls } from "../src/raycast.js";
import { box } from "./synth.js";

const p = (x: number, y: number, z = 100) => ({ x, y, z });

describe("Walls", () => {
  // A wall 1000 cm wide, 50 cm thick, 300 cm high across y = 1000.
  const walls = new Walls(new Float32Array(box([0, 1000, 0], [1000, 1050, 300])));

  it("blocks a line through the wall and not one beside or over it", () => {
    expect(walls.count).toBe(12);
    expect(walls.blocked(p(500, 0), p(500, 2000))).toBe(true);
    expect(walls.blocked(p(500, 2000), p(500, 0))).toBe(true);
    expect(walls.blocked(p(1200, 0), p(1200, 2000))).toBe(false);
    expect(walls.blocked(p(500, 0, 400), p(500, 2000, 400))).toBe(false);
    expect(walls.blocked(p(500, 0, 100), p(500, 2000, 500))).toBe(true);
  });

  it("only counts walls strictly between the two points", () => {
    expect(walls.blocked(p(500, 0), p(500, 900))).toBe(false);
    expect(walls.blocked(p(500, 1100), p(500, 3000))).toBe(false);
  });

  it("handles diagonal, vertical and outside-the-grid lines", () => {
    expect(walls.blocked(p(-5000, -4000), p(5000, 6000))).toBe(true);
    expect(walls.blocked(p(-5000, 0), p(-5000, 3000))).toBe(false);
    expect(walls.blocked(p(500, 1020, -100), p(500, 1020, 500))).toBe(true);
    expect(walls.blocked(p(500, 500), p(500, 500))).toBe(false);
  });

  it("finds thin walls whatever the cell size", () => {
    const tris = new Float32Array([...box([0, 1000, 0], [10000, 1001, 300]), ...box([3000, 3000, 0], [3001, 9000, 300])]);
    for (const cell of [50, 400, 5000]) {
      const w = new Walls(tris, cell);
      expect(w.blocked(p(7777, 0), p(7777, 2000))).toBe(true);
      expect(w.blocked(p(0, 5000), p(9000, 5100))).toBe(true);
      expect(w.blocked(p(0, 2000), p(9000, 2100))).toBe(false);
    }
  });

  it("is empty-safe", () => {
    expect(new Walls(new Float32Array(0)).blocked(p(0, 0), p(10, 10))).toBe(false);
  });
});
