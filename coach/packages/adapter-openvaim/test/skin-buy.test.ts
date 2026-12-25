import { describe, expect, it } from "vitest";
import { minifyCss } from "@vaim-coach/ui-theme";
import { BUY_COSTS, BUY_CSS } from "../src/hooks/skin/buy.js";
import { SKIN_CSS } from "../src/hooks/skin/index.js";

const CSS = minifyCss(BUY_CSS);

/** Top-level style-rule preludes (rules inside @media count as top level); @keyframes bodies are skipped. */
function topSelectors(css: string): string[] {
  const out: string[] = [];
  const stack: boolean[] = [];
  let start = 0;
  for (let i = 0; i < css.length; i++) {
    const ch = css[i];
    if (ch === "{") {
      const prelude = css.slice(start, i).trim();
      if (prelude.startsWith("@keyframes")) {
        let depth = 1, j = i + 1;
        for (; j < css.length && depth; j++) depth += css[j] === "{" ? 1 : css[j] === "}" ? -1 : 0;
        i = j - 1; start = j; continue;
      }
      if (stack.every(Boolean) && !prelude.startsWith("@")) out.push(prelude);
      stack.push(/^@(media|supports)/.test(prelude));
      start = i + 1;
    } else if (ch === "}") { stack.pop(); start = i + 1; }
    else if (ch === ";") start = i + 1;
  }
  expect(stack.length).toBe(0);
  return out;
}
function splitList(sel: string): string[] {
  const parts: string[] = [];
  let depth = 0, cur = "";
  for (const ch of sel) {
    if (ch === "(" || ch === "[") depth++;
    if (ch === ")" || ch === "]") depth--;
    if (ch === "," && depth === 0) { parts.push(cur); cur = ""; } else cur += ch;
  }
  return [...parts, cur].map((s) => s.trim()).filter(Boolean);
}
const keyframes = () => [...CSS.matchAll(/@keyframes ([\w-]+)\{((?:[^{}]*\{[^{}]*\})*)\}/g)].map((m) => ({ name: m[1] ?? "", body: m[2] ?? "" }));
const ms = (v: string) => (v.endsWith("ms") ? Number(v.slice(0, -2)) : Number(v.slice(0, -1)) * 1000);

describe("buy menu skin css", () => {
  it("is non-empty, balanced and part of the skin", () => {
    expect(CSS.length).toBeGreaterThan(2000);
    expect(CSS.split("{").length).toBe(CSS.split("}").length);
    expect(SKIN_CSS).toContain(CSS.slice(0, 200));
  });

  it("only styles the buy menu, only while the skin is on (never the HUD or crosshair)", () => {
    const sels = topSelectors(CSS).flatMap(splitList);
    expect(sels.length).toBeGreaterThanOrEqual(4);
    for (const s of sels) {
      expect(s, s).toMatch(/^html\[data-vc-skin\]/);
      expect(s, s).toMatch(/\.al-buy/);
      expect(s, s).not.toMatch(/hud|crosshair|reticle|al-training-active\)/i);
    }
  });

  it("is cheap to draw during a round: no backdrop blur, no blur, no animated shadows, nothing infinite", () => {
    expect(CSS).toContain("backdrop-filter:none!important");
    expect(CSS).not.toMatch(/backdrop-filter:(?!none)/);
    expect(CSS).not.toMatch(/blur\(|infinite|drop-shadow/);
    for (const m of CSS.matchAll(/transition:([^;}]*)/g)) expect(m[1], m[0]).not.toMatch(/box-shadow|width|height|top|left|margin|padding|all/);
  });

  it("animates only opacity / translate / scale, one shot, within 250 ms including delays", () => {
    const frames = keyframes();
    expect(frames.length).toBeGreaterThanOrEqual(3);
    for (const { name, body } of frames) {
      const props = [...body.matchAll(/([a-z-]+):/g)].map((m) => m[1]);
      for (const p of props) expect(["opacity", "translate", "scale"], `${name}: ${p}`).toContain(p);
    }
    const shorthands = [...CSS.matchAll(/animation:(vc-buy-[\w-]+) (\d+m?s) \S+ (?:(\d+m?s) )?both/g)];
    expect(shorthands.length).toBeGreaterThan(4);
    const delays = [...CSS.matchAll(/animation-delay:(\d+m?s)/g)].map((m) => ms(m[1] ?? "0"));
    expect(delays.length).toBeLessThanOrEqual(8); // column stagger, not per tile
    const maxDelay = Math.max(0, ...delays);
    for (const m of shorthands) {
      const dur = ms(m[2] ?? "0"), delay = ms(m[3] ?? "0ms");
      expect(dur + delay, m[0]).toBeLessThanOrEqual(250);
      if (m[1] === "vc-buy-rise") expect(dur + Math.max(delay, maxDelay), m[0]).toBeLessThanOrEqual(250);
    }
  });

  it("moves only with full motion and no OS reduce preference; reduced = fade; off stops the hover nudge", () => {
    const gate = CSS.indexOf("@media (prefers-reduced-motion:no-preference){");
    expect(gate).toBeGreaterThan(0);
    expect(CSS.slice(0, gate)).not.toMatch(/animation:vc-buy/);
    expect(CSS).toMatch(/\[data-vc-motion=reduced\][^{]*\.al-buy\{animation:vc-buy-in \d+ms linear both\}/);
    expect(CSS).toMatch(/\[data-vc-motion=off\][^{]*\{transition:none!important;scale:none!important\}/);
    expect(CSS).toMatch(/@media \(prefers-reduced-motion:reduce\)\{[^}]*transition:none!important/);
  });

  it("staggers by column with selectors that survive minifying (escaped space)", () => {
    for (const x of [20, 174, 379, 609, 832]) expect(CSS).toContain(`[style*="left:\\20 ${x}px"]`);
  });

  it("restyles without hiding any of openVaim's controls or moving the stage", () => {
    expect(CSS).not.toMatch(/display:none|visibility:hidden/);
    expect(CSS).not.toMatch(/al-buy-(stage|tile|detail)\{[^}]*(left|top|width|height):/);
  });

  it("labels decorative credit costs by the names openVaim puts first in each tile's aria-label", () => {
    expect(Object.keys(BUY_COSTS)).toContain("Vandal");
    expect(CSS).toContain('.al-buy-tile[aria-label^="Vandal"]{--vc-buy-cost:"2,900"}');
    expect(CSS).toContain('.al-buy-tile[aria-label^="Classic"]{--vc-buy-cost:"FREE"}');
    expect(CSS).toContain("content:var(--vc-buy-cost,none)!important");
  });
});
