import { describe, expect, it } from "vitest";
import { minifyCss } from "@vaim-coach/ui-theme";
import { SCREENS_CSS } from "../src/hooks/skin/screens.js";
import { SKIN_CSS } from "../src/hooks/skin/index.js";

const CSS = minifyCss(SCREENS_CSS);

interface Block { path: string[]; decls: string }
interface Keyframes { name: string; body: string }

/** Walks (nested) CSS: every declaration block with the chain of preludes above it, plus each @keyframes body. */
function walk(css: string): { blocks: Block[]; keyframes: Keyframes[] } {
  const blocks: Block[] = [], keyframes: Keyframes[] = [], stack: string[] = [], text: string[] = [""];
  let start = 0;
  for (let i = 0; i < css.length; i++) {
    const ch = css[i];
    if (ch === "{") {
      const prelude = css.slice(start, i).trim();
      if (prelude.startsWith("@keyframes")) {
        let depth = 1, j = i + 1;
        for (; j < css.length && depth; j++) depth += css[j] === "{" ? 1 : css[j] === "}" ? -1 : 0;
        keyframes.push({ name: prelude.slice(10).trim(), body: css.slice(i + 1, j - 1) });
        i = j - 1; start = j; continue;
      }
      stack.push(prelude); text.push(""); start = i + 1;
    } else if (ch === "}") {
      text[text.length - 1] += css.slice(start, i);
      const decls = text.pop() ?? "";
      if (decls.trim()) blocks.push({ path: [...stack], decls });
      stack.pop(); start = i + 1;
    } else if (ch === ";") {
      text[text.length - 1] += css.slice(start, i + 1); start = i + 1;
    }
  }
  expect(stack.length).toBe(0);
  return { blocks, keyframes };
}
const { blocks, keyframes } = walk(CSS);
const ownKeyframes = new Set(keyframes.map((k) => k.name));

describe("skin screens css", () => {
  it("is part of the skin and balanced", () => {
    expect(CSS.length).toBeGreaterThan(5000);
    expect(SKIN_CSS).toContain(CSS.slice(0, 200));
    expect(CSS.split("{").length).toBe(CSS.split("}").length);
  });

  it("only applies while the skin is on", () => {
    for (const b of blocks) {
      const firstRule = b.path.find((p) => !p.startsWith("@")) ?? "";
      expect(firstRule, b.path.join(" > ")).not.toBe("");
      for (const sel of firstRule.split(/,(?![^(]*\))/)) expect(sel.trim(), firstRule).toMatch(/^html\[data-vc-skin\]/);
    }
  });

  it("keyframes move only compositor properties", () => {
    expect(keyframes.length).toBeGreaterThan(5);
    for (const k of keyframes) {
      const props = [...k.body.matchAll(/([a-z-]+):/g)].map((m) => m[1]);
      for (const p of props) expect(["opacity", "translate", "scale", "rotate", "clip-path", "--vc-sc-on"], `${k.name}: ${p}`).toContain(p);
    }
  });

  it("every animation is gated by the motion level, and full motion also by the OS preference", () => {
    const animated = blocks.filter((b) => /(^|;)animation(-name)?:(?!none)/.test(b.decls));
    expect(animated.length).toBeGreaterThan(20);
    for (const b of animated) {
      const where = b.path.join(" > ");
      const name = /animation(?:-name)?:([a-z0-9-]+)/.exec(b.decls)?.[1] ?? "";
      expect(ownKeyframes.has(name), `${where}: ${name}`).toBe(true);
      expect(where, where).toMatch(/data-vc-motion=(full|reduced)/);
      if (where.includes("data-vc-motion=full")) expect(where, where).toContain("@media (prefers-reduced-motion:no-preference)");
      expect(b.decls, where).not.toMatch(/infinite/);
    }
  });

  it("never animates during a round, except the loading cover and the results (pointer is free there)", () => {
    for (const b of blocks.filter((x) => /(^|;)animation:(?!none)/.test(x.decls))) {
      const where = b.path.join(" > ");
      if (where.includes(":not(.al-training-active)")) continue;
      expect(where, where).toMatch(/\.al-wkload|\.al-result-overlay|data-vc-motion=reduced\]:not\(#vc\):not\(#es\) body :is\(\.al-wkload/);
    }
  });

  it("keeps staggers capped and only uses cheap transitions", () => {
    for (const m of CSS.matchAll(/sibling-index\(\)/g)) expect(CSS.slice(m.index - 4, m.index)).toBe("min(");
    for (const m of CSS.matchAll(/transition:([^;}]+)/g)) {
      for (const part of (m[1] ?? "").split(/,(?![^(]*\))/)) {
        const prop = part.trim().split(" ")[0];
        expect(["color", "background-color", "box-shadow", "border-color", "opacity", "transform", "translate", "scale", "rotate", "filter", "none"], part).toContain(prop);
      }
    }
    expect(CSS).not.toMatch(/backdrop-filter:(?!none)/);
  });

  it("leaves the in-round HUD alone", () => {
    expect(CSS).not.toMatch(/frame-meter|kill-?feed|al-hud|crosshair-hud|movement-hud|\.al-timer/);
  });

  it("replays nothing on redraw-heavy screens outside their entry window", () => {
    const windowed = blocks.filter((b) => b.path.some((p) => p.startsWith("@container style(--vc-sc-on:1)")));
    expect(windowed.map((b) => b.path.at(-1) ?? "").join(" ")).toMatch(/tw-card/);
    // the cards themselves never animate outside the window
    const cardsOutside = blocks.filter((b) => (b.path.at(-1) ?? "").includes(".tw-card") && /animation:(?!none)/.test(b.decls) && !windowed.includes(b));
    expect(cardsOutside).toEqual([]);
  });
});
