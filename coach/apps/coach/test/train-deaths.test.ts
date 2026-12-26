import type { AiDrill } from "@vaim-coach/contracts";
import { expect, it } from "vitest";
import { CoachController, type ControllerOptions } from "../src/app/controller.js";

const setup = (codes: string[]) => {
  const calls: unknown[] = [];
  const o = {
    viewer: {
      deaths: async () => codes.map((code) => ({ item: { shareCode: code } }) as unknown as AiDrill),
      mistakes: async (_m: string, mode: string) => codes.map((code) => ({ item: { shareCode: `${mode}-${code}` } }) as unknown as AiDrill),
    },
    data: {
      ops: {
        writeDrill: async (d: AiDrill) => d.item.shareCode,
        call: async (tool: string, args: unknown) => (calls.push([tool, args]), { id: "pl" }),
      },
    },
    log: { info: () => {}, warn: () => {} },
  } as unknown as ControllerOptions;
  return { controller: new CoachController(o), calls };
};

it("plays every death in order, twice each, as one playlist", async () => {
  const { controller, calls } = setup(["d1", "d2"]);
  expect(await controller.trainDeaths("m")).toEqual({ playlist: "pl", drills: ["d1", "d2"], started: true });
  expect(calls).toEqual([
    ["create_playlist", { name: "My deaths", steps: [{ code: "d1", rounds: 2 }, { code: "d2", rounds: 2 }] }],
    ["start_playlist", { id: "pl" }],
  ]);
});

it("says so when there is nothing to replay", async () => {
  const { controller, calls } = setup([]);
  await expect(controller.trainDeaths("m")).rejects.toThrow(/no deaths/);
  expect(calls).toEqual([]);
});

it("plays the mistakes of the player's mode as their own playlist", async () => {
  const { controller, calls } = setup(["d1", "d2"]);
  expect(await controller.trainDeaths("m", "fatal")).toEqual({ playlist: "pl", drills: ["fatal-d1", "fatal-d2"], started: true });
  expect(calls[0]).toEqual(["create_playlist", { name: "My mistakes", steps: [{ code: "fatal-d1", rounds: 2 }, { code: "fatal-d2", rounds: 2 }] }]);
  const none = setup([]);
  await expect(none.controller.trainDeaths("m", "mistakes")).rejects.toThrow(/no mistakes/);
});
