// @vitest-environment happy-dom
/* eslint-disable @typescript-eslint/no-non-null-assertion -- test lookups on a panel we just built */
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import type { PanelState } from "@vaim-coach/contracts";
import { ANSWER_MS, createPanel, EMPTY_STATE, INTRO_MS, METRIC_TEXT, panelMode, type PanelAction, type PanelMode, type PanelView } from "../src/ui/panel-view.js";
import { CSS, NATIVE_CSS, STYLE_ID } from "../src/ui/styles.js";
import { THEME_STYLE_ID } from "../src/theme.js";

const clip = (i: number, outcome: PanelState["clips"][number]["outcome"] = "lost") => ({
  id: `clip${i}`, round: 7, t_round: "1:23", t_replay_ms: 1000, enemy_agent: "Jett", weapon: "Vandal",
  dominant: "xhair_yaw_err" as const, value: 12, z: 2.4, outcome, line: `R7 1:23 · <b>crosshair</b> 12° left (${i})`,
});
const FULL: PanelState = {
  unreviewed: 2, lastReplay: { matchId: "m1", map: "Ascent", score: "13–11", status: "done", agent: "Sova", fights: 31 },
  clips: [{ ...clip(1), dominant: "flick_err", value: 6.2, usual: 2.4, z: 3.1 }, clip(2, "traded"), { ...clip(3, "won"), dominant: "t_first_shot", value: 340, usual: 200, z: 1.6 }], health: "degraded",
  update: { coach: "available", openVaim: "current", parser: "current" },
};

describe("Coach panel", () => {
  let actions: PanelAction[];
  let panel: PanelView;
  beforeEach(() => {
    vi.useFakeTimers();
    document.head.replaceChildren();
    document.body.replaceChildren();
    actions = [];
    panel = createPanel(document.body, (a) => actions.push(a));
  });
  afterEach(() => { panel.destroy(); vi.useRealTimers(); });

  it("injects the shared theme and its own styles once, inside a .vc-root dialog", () => {
    createPanel(document.body, () => undefined).destroy();
    expect(document.querySelectorAll(`#${THEME_STYLE_ID}`)).toHaveLength(1);
    expect(document.querySelectorAll(`#${STYLE_ID}`)).toHaveLength(1);
    expect(panel.element.classList.contains("vc-root")).toBe(true);
    expect(panel.element.getAttribute("role")).toBe("dialog");
    for (const css of [CSS, NATIVE_CSS]) expect(css).not.toContain("${"); // every short name in the template resolved
  });

  it("says it in plain words: the match, the one thing to fix with the usual value, then the others in the same shape", () => {
    panel.setState(FULL);
    const el = panel.element, text = (sel: string, from: ParentNode = el) => from.querySelector(sel)!.textContent;
    expect(text(".vc-cp-map")).toBe("Ascent");
    expect(text(".vc-cp-score")).toBe("Won 13–11");
    expect(text(".vc-cp-meta")).toBe("Last match · as Sova · 31 fights measured");
    const first = el.querySelector(".vc-cp-lead")!;
    expect(text(".vc-cp-tag", first)).toBe("Fix this first");
    expect(text(".vc-cp-say", first)).toBe("Your flick landed 6.2° off the head");
    expect(text(".vc-cp-usual", first)).toBe("You usually miss by 2.4°.");
    expect(text(".vc-cp-means", first)).toBe("Flick error: the gap between your crosshair and the head at your first shot. Lower is better.");
    expect(text(".vc-cp-where", first)).toBe("Round 8 at 1:23, Vandal, against Jett. You lost this fight.");
    expect(el.querySelector(".vc-cp-pic svg")).not.toBeNull();
    const cols = [...el.querySelectorAll<HTMLElement>(".vc-cp-col")];
    expect(cols.map((c) => text(".vc-cp-tag", c))).toEqual(["Then this", "After that", "Over time"]);
    expect(text(".vc-cp-say", cols[0])).toBe("Your crosshair was 12° to the left of the enemy");
    // no baseline yet: said so, and no scale is drawn against a made-up value
    expect(text(".vc-cp-usual", cols[0])).toContain("needs more fights");
    expect(cols[0]!.querySelector(".vc-cp-scale")).toBeNull();
    expect(text(".vc-cp-say", cols[1])).toBe("You took 340 ms to shoot");
    expect(cols[1]!.querySelector<HTMLElement>(".vc-cp-scale")!.style.getPropertyValue("--v")).toBe("56.6%"); // usual = a third
    // every number that names a weakness is there once
    for (const v of ["6.2°", "12°", "340 ms"]) expect(el.textContent.split(v)).toHaveLength(2);
    expect(el.querySelector(".vc-dot")!.getAttribute("data-health")).toBe("degraded");
    expect(text(".vc-cp-update")).toContain("Coach update available");
  });

  it("keeps every clip of one weakness in reach, and data as text only", () => {
    panel.setState({ ...FULL, clips: [clip(1), { ...clip(2), round: 11, z: 1.1 }], lastReplay: { ...FULL.lastReplay!, map: "<b>x</b>" } });
    expect(panel.element.querySelector(".vc-cp-map")!.textContent).toBe("<b>x</b>");
    expect(panel.element.querySelector(".vc-cp-map b")).toBeNull();
    const more = panel.element.querySelector<HTMLButtonElement>(".vc-cp-more")!;
    expect(more.textContent).toBe("Also round 12, 1:23");
    more.click();
    expect(actions).toEqual([{ type: "watchClip", clipId: "clip2" }]);
  });

  it("draws every metric without a broken number", () => {
    for (const dominant of Object.keys(METRIC_TEXT) as (keyof typeof METRIC_TEXT)[]) for (const [value, usual] of [[0.4, 0.2], [-30, null], [0, 0], [900, 200]] as const) {
      panel.setState({ ...FULL, clips: [{ ...clip(1), dominant, value, usual }] });
      expect(panel.element.querySelector(".vc-cp-pic")!.outerHTML).not.toMatch(/NaN|Infinity|undefined/);
      expect(panel.element.querySelector(".vc-cp-lead")!.textContent).not.toMatch(/NaN|undefined/);
    }
  });

  it("sends every action and keeps events away from the game", () => {
    panel.setState(FULL);
    panel.show();
    const outside = vi.fn();
    document.body.addEventListener("click", outside);
    document.body.addEventListener("keydown", outside);
    const btn = (text: string, scope: ParentNode = panel.element) => [...scope.querySelectorAll<HTMLButtonElement>("button")].find((b) => b.textContent === text)!;
    btn("Watch the moment").click();
    btn("Train it", panel.element.querySelector(".vc-cp-col")!).click();
    btn("Start a warmup").click();
    btn("Update all").click();
    panel.element.dispatchEvent(new KeyboardEvent("keydown", { bubbles: true, key: "w" }));
    expect(actions).toEqual([{ type: "watchClip", clipId: "clip1" }, { type: "trainClip", clipId: "clip2" }, { type: "runWarmup" }, { type: "updateAll" }]);
    expect(outside).not.toHaveBeenCalled();
    panel.element.querySelector<HTMLButtonElement>(".vc-cp-close")!.click();
    expect(panel.isOpen()).toBe(false);
  });

  it("plays the intro once per open, not on re-renders, and hides at once", () => {
    const el = panel.element;
    expect(el.hidden).toBe(true);
    panel.show();
    expect(el.hidden).toBe(false);
    expect(el.dataset.intro).toBe("");
    expect(el.classList.contains("vc-in")).toBe(true);
    panel.setState(FULL);
    // Parts are cued in reading order: match, thing to fix, picture, the columns left to right.
    const at = [".vc-cp-head", ".vc-cp-lead", ".vc-cp-pic", ".vc-cp-col", ".vc-cp-time"].map((sel) => parseInt(el.querySelector<HTMLElement>(sel)!.style.getPropertyValue("--vc-at"), 10));
    expect(at).toEqual([...at].sort((x, y) => x - y));
    expect(new Set(at).size).toBe(5);
    expect(el.dataset.intro).toBe("");
    vi.advanceTimersByTime(INTRO_MS);
    expect(el.dataset.intro).toBeUndefined();
    panel.setState({ ...FULL, unreviewed: 1 });
    expect(el.dataset.intro).toBeUndefined();
    panel.hide();
    expect(el.hidden).toBe(true);
    expect(el.dataset.state).toBe("closed");
    expect(panel.toggle()).toBe(true);
    expect(el.dataset.intro).toBe("");
    expect(panel.toggle()).toBe(false);
    expect(el.hidden).toBe(true);
    expect(el.dataset.intro).toBeUndefined();
  });
});

describe("Coach screen states, Esc and outside clicks", () => {
  const modes: PanelMode[] = [];
  const opens: boolean[] = [];
  let panel: PanelView;
  const at = (status: string): PanelState => ({ ...EMPTY_STATE, lastReplay: { matchId: "m", map: "Bind", score: "13-4", status } });
  beforeEach(() => {
    vi.useFakeTimers();
    document.body.replaceChildren();
    modes.length = 0; opens.length = 0;
    panel = createPanel(document.body, () => undefined, { mode: (m) => modes.push(m), open: (o) => opens.push(o) });
  });
  afterEach(() => { panel.destroy(); vi.useRealTimers(); });

  it("derives what Coach is doing from the state and the link", () => {
    expect(panelMode(EMPTY_STATE, null)).toBe("connecting");
    expect(panelMode(EMPTY_STATE, false)).toBe("offline");
    expect(panelMode({ ...EMPTY_STATE, health: "down" }, true)).toBe("offline");
    expect(panelMode(EMPTY_STATE, true)).toBe("empty");
    for (const s of ["queued", "converting", "ingesting", "analyzing"]) expect(panelMode(at(s), true)).toBe("analyzing");
    expect(panelMode(at("waiting_for_parser"), true)).toBe("waiting");
    expect(panelMode(at("failed"), true)).toBe("failed");
    expect(panelMode(at("done"), true)).toBe("ready");
  });

  it("says Coach is not running when it does not answer, and recovers when a state arrives", () => {
    expect(panel.mode()).toBe("connecting");
    panel.show();
    panel.awaitAnswer();
    vi.advanceTimersByTime(ANSWER_MS);
    expect(panel.mode()).toBe("offline");
    expect(panel.element.dataset.mode).toBe("offline");
    expect(panel.element.querySelector(".vc-cp-status")!.textContent).toBe("Not connected");
    panel.setState(at("ingesting"));
    expect(panel.mode()).toBe("analyzing");
    expect([...panel.element.querySelectorAll(".vc-cp-steps li")].map((l) => (l as HTMLElement).dataset.step)).toEqual(["done", "done", "now", "next"]);
    expect(modes).toEqual(["offline", "analyzing"]);
    panel.awaitAnswer();
    panel.setState(at("done")); // an answer in time keeps the link
    vi.advanceTimersByTime(ANSWER_MS);
    expect(panel.mode()).toBe("ready");
  });

  it("fills the same places in every state: match line, stage, three columns", () => {
    const say = () => panel.element.querySelector(".vc-cp-lead .vc-cp-say")!.textContent;
    const shape = () => [".vc-cp-head", ".vc-cp-lead .vc-cp-tag", ".vc-cp-lead .vc-cp-usual", ".vc-cp-col"].map((s) => panel.element.querySelectorAll(s).length);
    expect(say()).toBe("Connecting to Coach");
    const states: [PanelState, string, boolean][] = [
      [EMPTY_STATE, "Play a VALORANT match", true], [at("converting"), "Coach is reading your match", false], [at("failed"), "Coach couldn't read this match", true],
      [at("waiting_for_parser"), "Coach can't read this patch yet", true], [at("done"), "Nothing stood out", true], [{ ...EMPTY_STATE, health: "down" }, "Coach is not running", false],
    ];
    for (const [state, headline, warmup] of states) {
      panel.setState(state);
      expect(say()).toBe(headline);
      expect(shape()).toEqual([1, 1, 1, 3]);
      expect(!!panel.element.querySelector(".vc-cp-warm")).toBe(warmup);
      expect(panel.element.querySelector(".vc-cp-pic")).toBeNull(); // nothing measured, nothing drawn
    }
    expect(panel.element.querySelector(".vc-cp-update")).toBeNull(); // no "everything is up to date" filler
  });

  it("closes on Esc before the page sees it, and on a press outside it", () => {
    const page = vi.fn();
    document.addEventListener("keydown", page);
    panel.show();
    expect(opens).toEqual([true]);
    const esc = new KeyboardEvent("keydown", { key: "Escape", bubbles: true, cancelable: true });
    document.body.dispatchEvent(esc);
    expect(panel.isOpen()).toBe(false);
    expect(esc.defaultPrevented).toBe(true);
    expect(page).not.toHaveBeenCalled();
    expect(opens).toEqual([true, false]);
    document.body.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true }));
    expect(page).toHaveBeenCalledTimes(1); // closed: Esc belongs to the page again
    panel.show();
    const bar = document.createElement("nav");
    document.body.append(bar);
    bar.dispatchEvent(new Event("pointerdown", { bubbles: true }));
    expect(panel.isOpen()).toBe(false);
    document.removeEventListener("keydown", page);
  });
});

describe("panel metric units", () => {
  it("mirror the contract's METRIC_UNITS", async () => {
    const { METRIC_UNITS } = await import("@vaim-coach/contracts");
    const { metricValue } = await import("../src/ui/panel-view.js");
    for (const [m, u] of Object.entries(METRIC_UNITS)) {
      expect(metricValue(m as keyof typeof METRIC_UNITS, 0.5).unit).toBe(u === "deg" ? "°" : u === "ms" ? "ms" : "%");
    }
  });
});
