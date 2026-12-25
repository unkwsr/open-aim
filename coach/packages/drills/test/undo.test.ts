import { describe, expect, it } from "vitest";
import { generateDrill, makePlaylist, NotOursError, planWrite, undoWrite } from "../src/index.js";
import { NOW } from "./helpers.js";

const drill = (s: number) => ({ kind: "drill" as const, value: generateDrill("micro_flick", { severity: s }, NOW) });

describe("undo", () => {
  it("create → delete", () => {
    const { write, snapshot } = planWrite(null, drill(0.5), NOW);
    expect(write.op).toBe("create");
    expect(undoWrite(snapshot)).toEqual({ kind: "drill", op: "delete", targetId: write.targetId, value: null });
  });

  it("update → old value; delete → re-create", () => {
    const a = drill(0.2), b = drill(0.9);
    const up = planWrite(a, b, NOW);
    expect(up.write.op).toBe("update");
    expect(undoWrite(up.snapshot).value).toEqual(a.value);
    const del = planWrite(b, null, NOW);
    expect(undoWrite(del.snapshot)).toMatchObject({ op: "create", value: b.value });
  });

  it("works for playlists", () => {
    const p = { kind: "playlist" as const, value: makePlaylist("Mix", [{ code: "aaaa000000000001", rounds: 2 }], NOW) };
    expect(undoWrite(planWrite(null, p, NOW).snapshot).op).toBe("delete");
  });

  it("refuses to touch anything not named AI · …", () => {
    const mine = drill(0.5);
    const user = { kind: "drill" as const, value: { ...mine.value, item: { ...mine.value.item, name: "My drill" } } };
    expect(() => planWrite(user as never, mine, NOW)).toThrow(NotOursError);
    expect(() => planWrite(user as never, null, NOW)).toThrow(NotOursError);
  });

  it("validates a drill before planning its write", () => {
    const bad = drill(0.5);
    bad.value = { ...bad.value, scene: { ...bad.value.scene, doc: "{}" } };
    expect(() => planWrite(null, bad, NOW)).toThrow(/not valid/);
  });
});
