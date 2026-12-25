import { expect, it } from "vitest";
import { CoachController, type ControllerOptions } from "../src/app/controller.js";

it("sends the skin setting once per page load, and again when it changes", async () => {
  const posted: unknown[] = [];
  let ui = { skin: true, motion: "full" as "full" | "reduced" | "off" };
  const o = {
    channel: { post: async (b: unknown) => (posted.push(b), 1) },
    log: { info: () => {}, warn: () => {} },
    ui: () => ui,
  } as unknown as ControllerOptions;
  const c = new CoachController(o);
  await c.sendSkin();
  await c.sendSkin();
  expect(posted).toEqual([{ type: "setSkin", enabled: true, motion: "full" }]);
  ui = { skin: true, motion: "off" };
  await c.sendSkin();
  expect(posted.at(-1)).toEqual({ type: "setSkin", enabled: true, motion: "off" });
  await c.handle({ v: 1, id: "h1", type: "hello", adapterVersion: "x", openVaimVersion: null, url: "http://localhost:8000/aim" });
  await c.sendSkin();
  expect(posted).toHaveLength(3);
});
