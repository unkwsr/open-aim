// @vitest-environment happy-dom
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { minifyCss } from "@vaim-coach/ui-theme";
import { BASE_CSS, DISPLAY, LABEL, TRACE, SHARDS } from "../src/hooks/skin/base.js";
import { LOBBY_CSS, MARK_SPLIT, MARK_LOCK } from "../src/hooks/skin/lobby.js";
import { INTRO_CSS, INTRO_ATTR, INTRO_MS, watchIntro } from "../src/hooks/skin/intro.js";

const PARTS = { BASE_CSS, LOBBY_CSS, INTRO_CSS };
const ALL = minifyCss(BASE_CSS + LOBBY_CSS + INTRO_CSS);

/** Selector lists of the top-level style rules (inside @media too; nested rules inherit their parent's scope). */
function selectors(css: string): string[] {
  const out: string[] = [];
  let depth = 0, start = 0;
  const atDepth: boolean[] = []; // true when the block at this depth is an at-rule that holds rules (@media)
  for (let i = 0; i < css.length; i++) {
    const ch = css[i];
    if (ch === "{") {
      const prelude = css.slice(start, i).trim();
      const topLevel = atDepth.every((at) => at);
      if (topLevel && !prelude.startsWith("@")) out.push(prelude);
      if (prelude.startsWith("@keyframes")) { i = css.indexOf("}}", i) + 1; start = i + 1; continue; }
      atDepth.push(prelude.startsWith("@media") || prelude.startsWith("@supports"));
      depth++; start = i + 1;
    } else if (ch === "}") { atDepth.pop(); depth--; start = i + 1; }
    else if (ch === ";") start = i + 1;
  }
  expect(depth).toBe(0);
  return out;
}
/** Splits a selector list on top-level commas (not inside :is()/:not()/:has()). */
function splitList(sel: string): string[] {
  const parts: string[] = [];
  let depth = 0, cur = "";
  for (const ch of sel) {
    if (ch === "(") depth++;
    if (ch === ")") depth--;
    if (ch === "," && depth === 0) { parts.push(cur); cur = ""; } else cur += ch;
  }
  return [...parts, cur].map((s) => s.trim()).filter(Boolean);
}

describe("skin css (base, lobby, intro)", () => {
  it("is non-empty and parses as balanced css", () => {
    for (const [name, css] of Object.entries(PARTS)) {
      expect(css.length, name).toBeGreaterThan(500);
      const min = minifyCss(css);
      expect(min.split("{").length, name).toBe(min.split("}").length);
    }
  });

  it("only touches the page while the skin is on", () => {
    for (const sel of selectors(ALL)) {
      for (const one of splitList(sel)) expect(one, one).toMatch(/^html\[data-vc-skin\]/);
    }
  });

  it("outranks openVaim's `html[data-aim-local]:not(#es) body` scope by an id", () => {
    const scoped = selectors(minifyCss(LOBBY_CSS)).flatMap(splitList).filter((s) => s.includes("body"));
    expect(scoped.length).toBeGreaterThan(0);
    for (const s of scoped) expect(s, s).toContain(":not(#vc)");
  });

  it("keyframes animate only compositor properties, nothing loops, no blur", () => {
    let frames = 0;
    for (const m of ALL.matchAll(/@keyframes([\w-]+)?\s*([\w-]*)\{((?:[^{}]*\{[^{}]*\})*)\}/g)) {
      frames++;
      for (const decl of (m[3] ?? "").matchAll(/([a-z-]+):/g)) {
        expect(["opacity", "transform", "translate", "scale", "clip-path"], `${m[2]} ${decl[1]}`).toContain(decl[1]);
      }
    }
    expect(frames).toBeGreaterThanOrEqual(10);
    expect(ALL).not.toMatch(/infinite|backdrop-filter|filter:blur/);
  });

  it("intro is one-shot: gated by the intro attribute, motion full, no round, no reduced-motion preference", () => {
    const intro = selectors(minifyCss(INTRO_CSS)).flatMap(splitList);
    for (const s of intro) {
      expect(s).toContain(`[${INTRO_ATTR}]`);
      expect(s).toContain("body:not(.al-training-active)");
    }
    expect(INTRO_CSS).toContain("prefers-reduced-motion:no-preference");
    // the attribute stays long enough for the last part: every delay (+ capped stagger) + duration fits in INTRO_MS
    let end = 0;
    for (const m of INTRO_CSS.matchAll(/animation:[\w-]+ (\d+)ms [^;]*? (\d+)ms both(?:;animation-delay:calc\(\d+ms \+ min\(sibling-index\(\) - 1,(\d+)\) \* (\d+)ms\))?/g)) {
      end = Math.max(end, Number(m[1]) + Number(m[2]) + Number(m[3] ?? 0) * Number(m[4] ?? 0));
    }
    expect(end).toBeGreaterThan(1800);
    expect(INTRO_MS).toBeGreaterThanOrEqual(end);
  });

  it("intro has the clip's parts: mark lock, furniture draw-in, slot drops, ready card, strip-to-bar, label fade", () => {
    for (const k of ["vc-sk-mark", "vc-sk-draw", "vc-sk-shard", "vc-sk-slot", "vc-sk-ready", "vc-sk-strip", "vc-sk-uncover", "vc-sk-reveal"]) {
      expect(INTRO_CSS, k).toContain(`animation:${k} `);
    }
  });
});

describe("v2 type and decoration primitives", () => {
  it("type helpers pick the face through --es-head (openVaim gives every element font-family:var(--es-head)!important)", () => {
    expect(DISPLAY).toContain("--es-head:var(--vc-display)");
    expect(LABEL(11, 0.2)).toBe("--es-head:var(--vc-font-cond);font-size:11px!important;letter-spacing:.2em!important;text-transform:uppercase!important");
    expect(LOBBY_CSS).toContain("--es-head:var(--vc-display)");
  });

  it("traces are axis-aligned 2px runs from a corner ending in a dot", () => {
    const t = TRACE("tr", [[250, 0], [250, 120], [420, 120]]);
    expect(t).toBe("var(--vc-sk-ci) right 250px top 0px/2px 120px no-repeat,var(--vc-sk-ci) right 250px top 120px/170px 2px no-repeat,var(--vc-sk-dot) right 416px top 116px/10px 10px no-repeat");
    expect(BASE_CSS).toContain("--vc-sk-ci:linear-gradient(var(--vc-circuit) 0 0)");
  });

  it("shard clusters close every polygon so the links between them have no area", () => {
    expect(SHARDS(["0 0", "1px 0", "0 1px"], ["5px 5px", "6px 5px", "5px 6px"])).toBe("polygon(0 0,1px 0,0 1px,0 0,5px 5px,6px 5px,5px 6px,5px 5px)");
    // the intro mark morphs between two shapes with the same point count
    expect(MARK_SPLIT.split(",").length).toBe(MARK_LOCK.split(",").length);
  });
});

describe("watchIntro", () => {
  const root = () => document.documentElement;
  const lobby = () => '<div class="hall-root"><div class="es-ml"><div class="es-ml-side"></div></div></div>';
  const flush = async () => { await Promise.resolve(); await vi.advanceTimersByTimeAsync(0); };
  let stop: (() => void) | undefined;

  beforeEach(() => {
    vi.useFakeTimers();
    document.body.className = "";
    document.body.innerHTML = "";
    root().setAttribute("data-vc-skin", "");
    root().setAttribute("data-vc-motion", "full");
  });
  afterEach(() => {
    stop?.(); stop = undefined;
    vi.useRealTimers();
    root().removeAttribute("data-vc-skin");
    root().removeAttribute("data-vc-motion");
  });

  it("plays once when the lobby appears and clears itself", async () => {
    stop = watchIntro(document);
    expect(root().hasAttribute(INTRO_ATTR)).toBe(false);
    document.body.innerHTML = lobby();
    await flush();
    expect(root().hasAttribute(INTRO_ATTR)).toBe(true);
    await vi.advanceTimersByTimeAsync(INTRO_MS + 10);
    expect(root().hasAttribute(INTRO_ATTR)).toBe(false);
  });

  it("does not replay on re-renders or tab switches", async () => {
    document.body.innerHTML = lobby();
    stop = watchIntro(document);
    expect(root().hasAttribute(INTRO_ATTR)).toBe(true);
    await vi.advanceTimersByTimeAsync(INTRO_MS + 10);
    document.body.innerHTML = "<div class=\"hall-root\"></div>";
    await flush();
    document.body.innerHTML = lobby();
    await flush();
    expect(root().hasAttribute(INTRO_ATTR)).toBe(false);
  });

  it("stops at once when a round starts and plays again on the way back", async () => {
    document.body.innerHTML = lobby();
    stop = watchIntro(document);
    expect(root().hasAttribute(INTRO_ATTR)).toBe(true);
    document.body.classList.add("al-training-active");
    await flush();
    expect(root().hasAttribute(INTRO_ATTR)).toBe(false);
    document.body.classList.remove("al-training-active");
    await flush();
    expect(root().hasAttribute(INTRO_ATTR)).toBe(true);
  });

  it("never plays with motion off or with the skin off, and is idempotent", async () => {
    root().setAttribute("data-vc-motion", "off");
    document.body.innerHTML = lobby();
    stop = watchIntro(document);
    expect(watchIntro(document)).toBe(stop);
    expect(root().hasAttribute(INTRO_ATTR)).toBe(false);
    stop();
    root().setAttribute("data-vc-motion", "full");
    root().removeAttribute("data-vc-skin");
    stop = watchIntro(document);
    expect(root().hasAttribute(INTRO_ATTR)).toBe(false);
  });

  it("stop() clears a running intro", () => {
    document.body.innerHTML = lobby();
    stop = watchIntro(document);
    expect(root().hasAttribute(INTRO_ATTR)).toBe(true);
    stop(); stop = undefined;
    expect(root().hasAttribute(INTRO_ATTR)).toBe(false);
  });
});
