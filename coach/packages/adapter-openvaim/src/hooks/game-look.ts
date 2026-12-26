// The player's crosshair, aspect ratio and gun position, read from openVaim's settings (never written):
//   localStorage "al-crosshair-v1"         VALORANT crosshair code "0;s;1;P;c;5;h;0;..." (P = primary section)
//   localStorage "al-display-settings-v1"  JSON: aspectMethod fill|letterbox|valorant, screenScaling stretch|fit,
//                                          resolution "native"|"1920x1440", viewModelFov, viewModelHand
// A key that is missing means the game's default.
import type { Crosshair, GameLook } from "@vaim-coach/contracts";
import { fail, guard, ok, type Hook } from "./types.js";

export const CROSSHAIR_KEY = "al-crosshair-v1";
export const DISPLAY_KEY = "al-display-settings-v1";

const COLORS = ["#ffffff", "#00ff00", "#7fff00", "#dfff00", "#ffff00", "#00ffff", "#ff00ff", "#ff0000"];
const SCREEN = 16 / 9;
const clamp = (v: number, lo: number, hi: number) => Math.min(hi, Math.max(lo, v));

/** Primary crosshair of a VALORANT code; keys left out have the game's defaults. null: not a code. */
export function parseCrosshair(code: string): Crosshair | null {
  const parts = code.trim().split(";");
  if (parts[0] !== "0") return null;
  const kv = new Map<string, string>();
  let section = "";
  for (let i = 1; i < parts.length; ) {
    const k = parts[i] ?? "";
    if (k === "P" || k === "A" || k === "S") {
      section = k;
      i++;
    } else {
      if (section === "P") kv.set(k, parts[i + 1] ?? "");
      i += 2;
    }
  }
  const num = (k: string, d: number, hi: number) => {
    const raw = kv.get(k);
    const v = raw ? Number(raw) : NaN;
    return Number.isFinite(v) ? clamp(v, 0, hi) : d;
  };
  const on = (k: string, d: boolean) => num(k, d ? 1 : 0, 1) !== 0;
  const hex = /^[0-9a-f]{6}/i.exec(kv.get("u") ?? "")?.[0];
  const index = num("c", 0, 8);
  const color = (index === 8 || on("b", false)) && hex ? `#${hex}` : (COLORS[index] ?? "#ffffff");
  const lines = ([["0", 6, 3, 0.8], ["1", 2, 10, 0.35]] as const)
    .filter(([p]) => on(`${p}b`, true))
    .map(([p, length, offset, opacity]) => {
      const l = num(`${p}l`, length, 20);
      // "g" unlinks the vertical length; a code with only "v" means the same.
      const own = kv.has(`${p}g`) ? on(`${p}g`, false) : kv.has(`${p}v`);
      return { opacity: num(`${p}a`, opacity, 1), thickness: num(`${p}t`, 2, 10), length: l, vertical: own ? num(`${p}v`, length, 20) : l, offset: num(`${p}o`, offset, 40) };
    });
  return {
    color,
    outline: on("h", true) ? { opacity: num("o", 0.5, 1), thickness: num("t", 1, 6) } : null,
    dot: on("d", false) ? { opacity: num("a", 1, 1), thickness: num("z", 2, 6) } : null,
    lines,
  };
}

/** Where the picture sits on a 16:9 screen and how far the HUD is stretched. */
export function viewOf(d: Record<string, unknown>, screenHeight: number): GameLook["view"] {
  const m = /^(\d{3,4})x(\d{3,4})$/.exec(typeof d["resolution"] === "string" ? d["resolution"] : "");
  const aspect = clamp(m ? Number(m[1]) / Number(m[2]) : SCREEN, 1, 3);
  const height = clamp(Math.round(m ? Number(m[2]) : screenHeight), 240, 8640);
  const method = d["aspectMethod"];
  let w = 1;
  let h = 1;
  if (d["screenScaling"] === "fit") {
    if (aspect < SCREEN) w = aspect / SCREEN;
    else h = SCREEN / aspect;
  }
  if (method === "letterbox") {
    if (aspect < SCREEN) h *= aspect / SCREEN;
    else w *= SCREEN / aspect;
  }
  // "valorant": the world is always 16:9, only the HUD stretches. "fill": the camera has the resolution's shape.
  const hudStretch = method === "letterbox" ? 1 : clamp((SCREEN * w) / h / aspect, 0.5, 2);
  return { cameraAspect: method === "letterbox" || method === "valorant" ? SCREEN : aspect, w, h, hudStretch, height };
}

export function readLook(): GameLook {
  const raw: unknown = JSON.parse(localStorage.getItem(DISPLAY_KEY) ?? "{}");
  const d = raw && typeof raw === "object" ? (raw as Record<string, unknown>) : {};
  const code = localStorage.getItem(CROSSHAIR_KEY);
  const fov = d["viewModelFov"];
  return {
    crosshair: parseCrosshair(code ?? "0;P"),
    view: viewOf(d, (globalThis.screen?.height ?? 1080) * (globalThis.devicePixelRatio || 1)),
    viewModel: { fov: typeof fov === "number" && Number.isFinite(fov) ? clamp(fov, 60, 130) : 70, hand: d["viewModelHand"] === "left" ? "left" : "right" },
  };
}

export const gameLook: Hook = {
  feature: "gameLook",
  probe: () => guard(() => (readLook().crosshair ? ok("crosshair and display settings readable") : fail("crosshair is not a VALORANT code"))),
};
