// @vitest-environment happy-dom
import { GameLook } from "@vaim-coach/contracts";
import { beforeEach, describe, expect, it } from "vitest";
import { CROSSHAIR_KEY, DISPLAY_KEY, gameLook, parseCrosshair, readLook, viewOf } from "../src/hooks/game-look.js";
import { screenRect } from "../src/hooks/page.js";

beforeEach(() => localStorage.clear());

describe("game look", () => {
  it("reads the primary crosshair only, with the game's defaults for what is left out", () => {
    const c = parseCrosshair("0;s;1;P;c;5;h;0;0t;3;0l;2;0o;1;1b;0;A;c;7");
    expect(c).toMatchObject({ color: "#00ffff", outline: null, dot: null });
    expect(c?.lines).toEqual([{ opacity: 0.8, thickness: 3, length: 2, vertical: 2, offset: 1 }]);
    expect(parseCrosshair("0;P")?.lines).toHaveLength(2);
    expect(parseCrosshair("hello")).toBeNull();
  });

  it("4:3 stretched: the world stays 16:9, only the HUD gets wider", () => {
    expect(viewOf({ aspectMethod: "valorant", screenScaling: "stretch", resolution: "1920x1440" }, 1440)).toMatchObject({ cameraAspect: 16 / 9, w: 1, h: 1, height: 1440, hudStretch: expect.closeTo(4 / 3) });
    expect(viewOf({ aspectMethod: "fill", screenScaling: "fit", resolution: "1920x1440" }, 1440)).toMatchObject({ w: 0.75, h: 1, hudStretch: 1 });
    expect(viewOf({}, 1080)).toMatchObject({ w: 1, h: 1, hudStretch: 1, height: 1080 });
  });

  it("is off, not broken, when openVaim's settings change shape", () => {
    expect(GameLook.parse(readLook())).toBeTruthy();
    localStorage.setItem(CROSSHAIR_KEY, "v2:abc");
    expect(gameLook.probe().ok).toBe(false);
    localStorage.setItem(DISPLAY_KEY, "{broken");
    expect(gameLook.probe().ok).toBe(false);
  });

  it("finds the page on screen without the title bar", () => {
    const w = { screenX: 100, screenY: 50, outerWidth: 1016, outerHeight: 739, innerWidth: 1000, innerHeight: 700 } as Window;
    expect(screenRect(w)).toEqual({ x: 108, y: 81, width: 1000, height: 700 });
  });
});
