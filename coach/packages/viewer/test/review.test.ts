import { describe, expect, it } from "vitest";
import { advance, causeTags, debuffTitle, endOf, firstMark, markCovering, reviewMarks, reviewSpeed, stepMark, TAIL_MS } from "../src/pov/review.js";
import { PovMark } from "../src/pov/scene.js";

const mark = (id: string, from: number, o: Partial<PovMark> = {}): PovMark =>
  PovMark.parse({ id, top: true, reviewed: false, line: `R1 0:0${id} · x · lost`, enemy: "e", enemyAgent: "Jett", from, sight: from + 2000, to: from + 4000, ...o });

describe("review stepping", () => {
  const a = mark("a", 10_000);
  const b = mark("b", 30_000, { died: true, unseen: true });
  const c = mark("c", 60_000, { debuff: "blind", died: true });
  const fight = mark("f", 20_000, { top: false });
  const list = reviewMarks([c, fight, a, b]);
  const END = 100_000;

  it("takes only the marked mistakes, in match order", () => {
    expect(list.map((m) => m.id)).toEqual(["a", "b", "c"]);
  });

  it("opens with the asked mistake, else the first, and with none when there are none", () => {
    expect(firstMark(list, "b")).toBe(b);
    expect(firstMark(list, "f")).toBe(a);
    expect(firstMark(list, "")).toBe(a);
    expect(firstMark([], "a")).toBeNull();
  });

  it("plays a mistake to a moment after its end and stops there", () => {
    expect(advance(list, a, 12_000, 12_016, END)).toEqual({ t: 12_016, cur: a, ended: false });
    expect(advance(list, a, 14_890, 14_990, END)).toEqual({ t: a.to + TAIL_MS, cur: a, ended: true });
    // never past the end of the match
    expect(endOf(c, 64_500)).toBe(64_499);
  });

  it("free playback after a scrub picks up the next mistake at its start and stops at its end", () => {
    expect(advance(list, null, 20_000, 20_100, END)).toEqual({ t: 20_100, cur: null, ended: false });
    expect(advance(list, null, 29_950, 30_050, END)).toEqual({ t: 30_050, cur: b, ended: false });
    expect(markCovering(list, 31_000, END)).toBe(b);
    expect(markCovering(list, 20_000, END)).toBeNull();
    expect(markCovering(list, b.to + TAIL_MS, END)).toBeNull();
  });

  it("steps to the next and previous mistake, and to none at either end", () => {
    expect(stepMark(list, a, 0, 1)).toBe(b);
    expect(stepMark(list, b, 0, -1)).toBe(a);
    expect(stepMark(list, c, 0, 1)).toBeNull();
    expect(stepMark(list, a, 0, -1)).toBeNull();
    expect(stepMark(list, null, 20_000, 1)).toBe(b);
    expect(stepMark(list, null, 20_000, -1)).toBe(a);
  });

  it("plays at 1x when there is one, else at the fastest speed", () => {
    expect(reviewSpeed([0.25, 0.5, 1])).toBe(1);
    expect(reviewSpeed([0.25, 0.5])).toBe(0.5);
  });

  it("names the cause", () => {
    expect(causeTags(a)).toEqual([]);
    expect(causeTags(b).map((x) => x.text)).toEqual(["Never saw them", "Died"]);
    expect(causeTags(c).map((x) => x.text)).toEqual(["Flashed", "Died"]);
    expect(causeTags(mark("d", 0, { debuff: "concuss" })).map((x) => x.text)).toEqual(["Stunned"]);
    expect(debuffTitle({ kind: "blind", from: 1000, to: 2800 })).toBe("Flashed 1.8 s");
    expect(debuffTitle({ kind: "concuss", from: 0, to: 2500 })).toBe("Stunned 2.5 s");
  });

  it("reads marks of an older Coach (no cause fields) as plain fights", () => {
    expect(a).toMatchObject({ clip: false, died: false, debuff: null, unseen: false });
  });
});
