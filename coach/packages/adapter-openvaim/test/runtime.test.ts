// @vitest-environment happy-dom
/* eslint-disable @typescript-eslint/no-non-null-assertion -- test lookups on a known fixture */
// @vitest-environment-options { "url": "http://localhost:8000/aim" }
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { AI_PREFIX, BRIDGE_BINDING, BRIDGE_PROTOCOL, CoachToPage, Feature, PageToCoach } from "@vaim-coach/contracts";
import * as contracts from "@vaim-coach/contracts";
import * as local from "../src/constants.js";
import { createRuntime, type Runtime } from "../src/runtime.js";
import { installGame, aiDrill } from "./fixtures/game.js";

const sent: PageToCoach[] = [];
let rt: Runtime;
let bindingUp = true;
const send = (json: string) => { if (!bindingUp) return false; sent.push(PageToCoach.parse(JSON.parse(json))); return true; }; // Coach-side parse
const flushAsync = () => new Promise((r) => setTimeout(r, 0));
const msg = (type: string, extra: Record<string, unknown> = {}, id = `c-${type}`) => CoachToPage.parse({ ...extra, v: BRIDGE_PROTOCOL, id, type });
const ackOf = (id: string) => sent.find((m) => m.type === "ack" && m.id === id) as Extract<PageToCoach, { type: "ack" }> | undefined;
const setLock = (on: boolean) => {
  Object.defineProperty(document, "pointerLockElement", { configurable: true, get: () => (on ? document.body : null) });
  document.dispatchEvent(new Event("pointerlockchange"));
};

beforeEach(async () => {
  rt?.dispose();
  sent.length = 0;
  bindingUp = true;
  setLock(false);
  installGame();
  rt = createRuntime({ send });
  await flushAsync();
});

describe("contract constants", () => {
  it("match @vaim-coach/contracts", () => {
    expect([local.AI_PREFIX, local.BRIDGE_BINDING, local.BRIDGE_PROTOCOL]).toEqual([AI_PREFIX, BRIDGE_BINDING, BRIDGE_PROTOCOL]);
    // BRIDGE_RECEIVE moves into contracts with T1's PR #3; compare once it is there.
    const receive = (contracts as Record<string, unknown>).BRIDGE_RECEIVE;
    if (receive !== undefined) expect(local.BRIDGE_RECEIVE).toBe(receive);
  });
});

describe("bridge runtime", () => {
  it("says hello with the openVaim version, then reports the full feature matrix", () => {
    expect(sent[0]).toMatchObject({ type: "hello", openVaimVersion: "1.6.2", url: "http://localhost:8000/aim" });
    const features = sent.find((m) => m.type === "features") as Extract<PageToCoach, { type: "features" }>;
    expect(Object.keys(features.features).sort()).toEqual([...Feature.options].sort());
  });

  it("acks every request with its id", async () => {
    await rt.receive(msg("requestPlaylists"));
    expect(ackOf("c-requestPlaylists")).toMatchObject({ ok: true, error: null });
    expect(sent.some((m) => m.type === "playlists" && m.playlists.length === 2)).toBe(true);
    await rt.receive(JSON.stringify(msg("requestResults", { since: 0 })));
    expect(sent.some((m) => m.type === "roundResults" && m.results.length === 2)).toBe(true);
  });

  it("writes and logs an AI drill, refuses a player one, rejects bad messages", async () => {
    await rt.receive(msg("writeDrill", { drill: aiDrill() }));
    expect(ackOf("c-writeDrill")).toMatchObject({ ok: true, result: { created: true } });
    expect(sent.some((m) => m.type === "log" && m.msg.includes("wrote drill"))).toBe(true);
    await rt.receive(msg("deleteAiItem", { kind: "drill", targetId: "1111111111111111" }));
    expect(ackOf("c-deleteAiItem")).toMatchObject({ ok: false, error: expect.stringContaining("belongs to the player") });
    await rt.receive({ v: 1, id: "c-bad", type: "setBadge", count: -1 });
    expect(ackOf("c-bad")).toMatchObject({ ok: false, error: expect.stringContaining("count") });
  });

  it("refuses an op whose probe fails", async () => {
    delete (window as unknown as Record<string, unknown>).__aimPlaylist;
    await rt.receive(msg("startPlaylist", { playlistId: "ai000001" }));
    expect(ackOf("c-startPlaylist")).toMatchObject({ ok: false, error: expect.stringContaining("playlistStart unavailable") });
  });

  it("panel: button toggles it, panelState renders clips and sets the badge, clicks go to Coach", async () => {
    document.querySelector<HTMLButtonElement>(".vc-coach-btn")!.click();
    expect(sent.some((m) => m.type === "panelOpened")).toBe(true);
    const coachBtn = document.querySelector<HTMLButtonElement>(".vc-coach-btn")!;
    expect(coachBtn.classList.contains("is-on")).toBe(true);
    expect(coachBtn.dataset.state).toBe("connecting");
    const clip = (i: number) => ({ id: `clip${i}`, round: 7, t_round: "1:23", t_replay_ms: 812345, enemy_agent: "Jett", weapon: "Vandal", dominant: "xhair_yaw_err", value: 12, z: 2.4, outcome: "lost", line: `R7 1:23 · crosshair 12° left of Jett's peek · lost (${i})` });
    await rt.receive(msg("panelState", { state: { unreviewed: 3, lastReplay: { matchId: "m1", map: "Ascent", score: "13–11", status: "analysed" }, clips: [clip(1), clip(2), clip(3)], health: "degraded", update: { coach: "current", openVaim: "available", parser: "current" } } }));
    expect(document.querySelectorAll(".vc-panel :is(.vc-cp-watch,.vc-cp-more)")).toHaveLength(3); // three clips, all in reach
    expect(document.querySelector(".vc-coach-btn .vc-badge")!.textContent).toBe("3");
    expect(document.querySelector(".vc-panel .vc-dot")!.getAttribute("data-health")).toBe("degraded");
    expect(coachBtn.dataset.state).toBe("ready");
    document.querySelector<HTMLButtonElement>(".vc-cp-watch")!.click();
    expect(sent.some((m) => m.type === "watchClip" && m.clipId === "clip1")).toBe(true);
    [...document.querySelectorAll<HTMLButtonElement>(".vc-panel button")].find((b) => b.textContent === "Update all")!.click();
    expect(sent.some((m) => m.type === "updateAll")).toBe(true);
  });

  it("sends nothing while the pointer is locked, then flushes", async () => {
    setLock(true);
    const before = sent.length;
    await rt.receive(msg("setBadge", { count: 1 }));
    expect(sent.slice(before).filter((m) => m.type !== "pointerLock")).toHaveLength(0);
    setLock(false);
    expect(ackOf("c-setBadge")).toMatchObject({ ok: true });
  });

  it("tells Coach about rounds in the native engine, which never locks the page's mouse", async () => {
    const said = () => sent.flatMap((m) => (m.type === "pointerLock" ? [m.locked] : []));
    document.body.classList.add("al-training-active");
    await flushAsync();
    expect(said()).toEqual([true]);
    document.body.classList.remove("al-training-active");
    await flushAsync();
    expect(said()).toEqual([true, false]);
  });

  it("queues until the binding exists", async () => {
    bindingUp = false;
    await rt.receive(msg("reprobe"));
    expect(ackOf("c-reprobe")).toBeUndefined();
    bindingUp = true;
    rt.flush();
    expect(ackOf("c-reprobe")).toMatchObject({ ok: true });
  });
});

describe("Coach on a native page is opt-in", () => {
  const html = document.documentElement;
  const setting = (v: "on" | "off" | null) => {
    if (v) html.dataset.vcCoach = v; else delete html.dataset.vcCoach;
    window.dispatchEvent(new Event("vc-coach-change"));
  };
  const btn = () => document.querySelector<HTMLButtonElement>(".vc-coach-btn");
  const state = { unreviewed: 3, lastReplay: null, clips: [], health: "ok", update: { coach: "current", openVaim: "current", parser: "current" } };
  beforeEach(async () => {
    rt.dispose();
    installGame();
    html.setAttribute("data-vc-native", "1");
    delete html.dataset.vcCoach;
    rt = createRuntime({ send });
    await flushAsync();
  });
  afterEach(() => { html.removeAttribute("data-vc-native"); delete html.dataset.vcCoach; });

  it("shows nothing while the setting is missing or off, whatever Coach sends", async () => {
    for (const v of [null, "off"] as const) {
      setting(v);
      await rt.receive(msg("panelState", { state }));
      await rt.receive(msg("setBadge", { count: 5 }));
      expect(ackOf("c-setBadge")).toMatchObject({ ok: true }); // hidden, not broken
      document.querySelector(".hall-topnav-right")?.append(document.createElement("i")); // the game redraws its bar
      await new Promise((r) => requestAnimationFrame(r));
      expect(btn()).toBeNull();
      expect(document.querySelector(".vc-badge")).toBeNull();
      expect(document.querySelector(".vc-cp")).toBeNull();
    }
    expect(rt.features().lobbyButton?.ok).toBe(true); // off by choice is not a failing feature
  });

  it("keeps drills, playlists and the match list working while hidden", async () => {
    await rt.receive(msg("writeDrill", { drill: aiDrill() }));
    expect(ackOf("c-writeDrill")).toMatchObject({ ok: true });
    await rt.receive(msg("matchList", { matches: [] }));
    expect(ackOf("c-matchList")).toMatchObject({ ok: true });
  });

  it("follows the setting live: on brings the button with what Coach last said, off takes button and screen away", async () => {
    await rt.receive(msg("panelState", { state }));
    setting("on");
    expect(btn()?.dataset.state).toBe("empty");
    expect(btn()?.querySelector(".vc-badge")?.textContent).toBe("3");
    expect(document.querySelector<HTMLElement>(".vc-cp")?.hidden).toBe(true); // it never opens by itself
    btn()?.click();
    expect(document.querySelector<HTMLElement>(".vc-cp")?.hidden).toBe(false);
    setting("off");
    expect(btn()).toBeNull();
    expect(document.querySelector(".vc-cp")).toBeNull();
    setting("on");
    expect(btn()?.classList.contains("is-on")).toBe(false);
    rt.dispose();
    setting("off");
    expect(btn()).not.toBeNull(); // a disposed runtime no longer listens
  });

  it("ignores the setting on plain openVaim", async () => {
    html.removeAttribute("data-vc-native");
    setting("off");
    rt.dispose();
    installGame();
    rt = createRuntime({ send });
    await flushAsync();
    expect(btn()).not.toBeNull();
  });
});
