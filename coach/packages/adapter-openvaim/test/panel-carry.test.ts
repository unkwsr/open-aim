// @vitest-environment happy-dom
import { beforeEach, describe, expect, it } from "vitest";
import { PanelState } from "@vaim-coach/contracts";
import { EMPTY_STATE, createPanel, type PanelView } from "../src/ui/panel-view.js";

const DAY = 86_400_000;
const carry = {
  metric: "xhair_yaw_err" as const,
  template: "pre_aim_map" as const,
  line: "Crosshair placement: better in your last 3 matches, after 40 pre-aim rounds",
  trend: "better" as const,
  recent: 3,
  matches: [12, 12, 11, 9, 8, 8].map((median, i) => ({ at: 1_766_000_000_000 + i * DAY, median, rounds: [0, 0, 5, 20, 0, 15][i] ?? 0 })),
};

let panel: PanelView;
beforeEach(() => {
  panel?.destroy();
  document.head.replaceChildren();
  panel = createPanel(document.body, () => undefined);
});

describe("panel: training → matches", () => {
  it("names the metric and its trend, says it once in a sentence and draws one bar per match with its value", () => {
    panel.setState(PanelState.parse({ ...EMPTY_STATE, carryOver: [carry] }));
    const box = document.querySelector<HTMLElement>(".vc-panel .vc-cp-trend");
    expect(box?.dataset.trend).toBe("better");
    expect(box?.querySelector(".vc-cp-say")?.textContent).toBe("Crosshair placement: getting better");
    expect(box?.querySelector(".vc-cp-usual")?.textContent).toBe("Better in your last 3 matches, after 40 pre-aim rounds.");
    const bars = box?.querySelector(".vc-cp-bars");
    expect(bars?.getAttribute("aria-label")).toBe(carry.line);
    const cols = [...(bars?.children ?? [])] as HTMLElement[];
    expect(cols.map((c) => c.querySelector("b")?.textContent)).toEqual(["12°", "12°", "11°", "9.0°", "8.0°", "8.0°"]);
    expect(cols.filter((c) => c.className === "is-new")).toHaveLength(3);
    expect(cols[3]?.title).toBe("20 drill rounds before this match");
    // shorter = better
    const h = cols.map((c) => Number(c.querySelector("i")?.style.getPropertyValue("--h")));
    expect(h[0]).toBe(1);
    expect(h[5]).toBeLessThan(h[0] ?? 0);
  });

  it("draws nothing when there is too little data", () => {
    panel.setState(EMPTY_STATE);
    expect(document.querySelector(".vc-cp-trend")).toBeNull();
    panel.setState({ ...EMPTY_STATE, carryOver: [] });
    expect(document.querySelector(".vc-cp-trend")).toBeNull();
  });

  it("the contract refuses fewer than three matches", () => {
    expect(PanelState.safeParse({ ...EMPTY_STATE, carryOver: [{ ...carry, matches: carry.matches.slice(0, 2) }] }).success).toBe(false);
  });
});
