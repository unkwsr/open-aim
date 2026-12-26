import { describe, expect, it } from "vitest";
import { minifyCss } from "@vaim-coach/ui-theme";
import { COLLECTION_CSS, FRESH_MS } from "../src/hooks/skin/collection.js";
import { SKIN_CSS } from "../src/hooks/skin/index.js";

const CSS = minifyCss(COLLECTION_CSS);

/** Top-level style-rule preludes (rules inside @media/@container count as top level; nested rules don't). */
function topSelectors(css: string): string[] {
  const out: string[] = [];
  const stack: boolean[] = []; // per open block: does it hold top-level rules (a conditional at-rule)?
  let start = 0;
  for (let i = 0; i < css.length; i++) {
    const ch = css[i];
    if (ch === "{") {
      const prelude = css.slice(start, i).trim();
      if (prelude.startsWith("@keyframes") || prelude.startsWith("@property")) {
        let depth = 1, j = i + 1;
        for (; j < css.length && depth; j++) depth += css[j] === "{" ? 1 : css[j] === "}" ? -1 : 0;
        i = j - 1; start = j; continue;
      }
      if (stack.every(Boolean) && !prelude.startsWith("@")) out.push(prelude);
      stack.push(/^@(media|container|supports)/.test(prelude));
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
    if (ch === "(") depth++;
    if (ch === ")") depth--;
    if (ch === "," && depth === 0) { parts.push(cur); cur = ""; } else cur += ch;
  }
  return [...parts, cur].map((s) => s.trim()).filter(Boolean);
}
const keyframes = () => [...CSS.matchAll(/@keyframes ([\w-]+)\{((?:[^{}]*\{[^{}]*\})*)\}/g)].map((m) => ({ name: m[1] ?? "", body: m[2] ?? "" }));

describe("collection skin css", () => {
  it("is non-empty, balanced and part of the skin", () => {
    expect(CSS.length).toBeGreaterThan(3000);
    expect(CSS.split("{").length).toBe(CSS.split("}").length);
    expect(SKIN_CSS).toContain(CSS.slice(0, 200));
  });

  it("only touches the page (or the overview's own nodes) while the skin is on, never the leaderboards page that borrows .es-col", () => {
    const sels = topSelectors(CSS).flatMap(splitList);
    expect(sels.length).toBeGreaterThan(3);
    for (const s of sels) {
      expect(s, s).toMatch(/^html\[data-vc-skin\]/);
      if (s === "html[data-vc-skin][data-vc-cov]:not(#vc):not(#es)") continue; // the shared detail geometry (custom properties only)
      expect(s, s).toMatch(/\.es-col:not\(\.es-lb\)|#vc-cov|\.vc-cov-(ghost|streak)$/);
    }
  });

  it("lays the detail out like VALORANT's skin screen under the overview's chrome, on the chrome's geometry", () => {
    expect(CSS).toContain("html[data-vc-skin][data-vc-cov]:not(#vc):not(#es){--hd:");
    expect(CSS).toMatch(/data-vc-cov=detail\]:not\(#vc\):not\(#es\) body>\.es-col:not\(\.es-lb\)\{--cx:inherit;--cs:inherit;grid-template-columns:var\(--cs\)/);
    expect(CSS).toContain("grid-template-rows:var(--hd) var(--sh) minmax(0,1fr)");
    expect(CSS).toContain('content:"Levels"');
    // the flyer's shadow layer matches the stage render's own drop shadow, so the hand-over is seamless
    expect(CSS).toContain(".vc-cov-ghost-sh{filter:drop-shadow(0 26px 30px rgba(0,0,0,.55))}");
    expect(CSS).toContain("filter:drop-shadow(0 26px 30px rgba(0,0,0,.55))}"); // .es-col-hero
    expect(CSS).toContain(".vc-cov-img.is-hold{opacity:0!important}");
  });

  it("speaks design system v2: display headings, tier flags, ready-slot card, inspect, shuffle cell, EQUIP strip-to-bar", () => {
    expect(CSS).toContain("font-family:var(--vc-display)!important;font-weight:900!important");
    expect(CSS).toMatch(/\.vc-cov-tile\[data-tier="4"\]\{--tc:/);
    expect(CSS).toContain("vc-cov-unfold"); // openVaim forces clip-path:none on buttons, so gun tiles unfold by transform
    expect(CSS).toContain("animation:vc-tip");
    expect(CSS).toContain("[data-vc-cov-inspect]");
    expect(CSS).toMatch(/\.es-col-row::before\{content:""/);
    expect(CSS).toContain("animation:vc-strip");
    // openVaim forces text-stroke off on everything: the outlined names need !important
    expect(CSS).toMatch(/-webkit-text-stroke:1px rgba\([^)]*\)!important/);
  });

  it("has no rotating ring: nothing on the stage rotates, and the ring keyframes are gone", () => {
    expect(CSS).not.toContain("vc-col-ring");
    expect(CSS).not.toMatch(/\.es-col-stage[^{]*\{[^}]*rotate\(45deg\)/);
  });

  it("hides openVaim's page only behind the overview, and gives each kind of pick its own motion", () => {
    expect(CSS).toContain("html[data-vc-skin][data-vc-cov=overview]:not(#vc):not(#es) body>.es-col:not(.es-lb){display:none!important}");
    for (const pick of ["variant", "weapon"]) expect(CSS).toContain(`[data-vc-col-pick=${pick}]`);
    expect(CSS).toContain("content:var(--vc-col-weapon,\"\")");
  });

  it("animates only compositor-friendly properties", () => {
    const frames = keyframes();
    expect(frames.length).toBeGreaterThan(8);
    for (const { name, body } of frames) {
      const props = [...body.matchAll(/([a-z-]+):/g)].map((m) => m[1]);
      for (const p of props) expect(["opacity", "translate", "scale", "rotate", "transform", "clip-path", "--vc-col-fresh"], `${name}: ${p}`).toContain(p);
    }
    expect(CSS).not.toMatch(/backdrop-filter|infinite/);
  });

  it("every animation it names is defined here", () => {
    const defined = new Set(keyframes().map((k) => k.name));
    const used = new Set([...CSS.matchAll(/(?:animation:|,)(vc-co[lv]-[\w-]+) /g)].map((m) => m[1] ?? ""));
    expect(used.size).toBeGreaterThan(8);
    for (const n of used) expect(defined, n).toContain(n);
  });

  it("plays the open choreography once per open: gated on the stepped --vc-col-fresh window", () => {
    expect(CSS).toContain('@property --vc-col-fresh{syntax:"<number>";inherits:true;initial-value:0}');
    expect(CSS).toContain(`animation:vc-col-fresh ${FRESH_MS}ms steps(1,end)`);
    const gate = CSS.indexOf("@container style(--vc-col-fresh:1)");
    expect(gate).toBeGreaterThan(0);
    expect(CSS.indexOf("animation:vc-col-tile", gate)).toBeGreaterThan(gate); // tile cascade only inside the gate
    expect(CSS.slice(0, gate)).not.toContain("animation:vc-col-tile");
    // animation-* values must not read the animated property (they'd be invalid at computed time)
    expect(CSS).not.toMatch(/animation[^;{}]*var\(--vc-col-fresh\)/);
  });

  it("moves only with full motion, outside rounds and the pause dialog; reduced fades; off and the OS setting stop it", () => {
    const motion = topSelectors(CSS).filter((s) => s.includes("data-vc-motion"));
    expect(motion.some((s) => s.includes("[data-vc-motion=full]") && s.includes("body:not(.al-training-active)>.es-col"))).toBe(true);
    expect(motion.some((s) => s.includes("[data-vc-motion=reduced]"))).toBe(true);
    expect(CSS).toMatch(/html\[data-vc-skin\]\[data-vc-motion=off\] \.es-col:not\(\.es-lb\) \*\{transition:none!important\}/);
    expect(CSS).toMatch(/@media \(prefers-reduced-motion:reduce\)\{[^}]*animation:none!important/);
  });

  it("re-lays the page out without hiding any of openVaim's controls", () => {
    // Under the overview's detail chrome only, openVaim's head and weapon tabs give way to the chrome's back arrow and
    // SKINS / BUDDIES (the overview is the weapon picker); everywhere else (no overview, the pause dialog) they stay.
    const detail = "html[data-vc-skin][data-aim-local][data-vc-cov=detail]:not(#vc):not(#es) body>.es-col:not(.es-lb){";
    const at = CSS.indexOf(detail);
    expect(at).toBeGreaterThan(0);
    expect(CSS.slice(at, at + 1600)).toContain(".es-col-head,.es-col-strip>.es-col-tabs:not(.es-buddy-guns){display:none}");
    const rest = CSS.replace(".es-col-head,.es-col-strip>.es-col-tabs:not(.es-buddy-guns){display:none}", "");
    for (const cls of ["es-col-tile", "es-col-equip", "es-skin-download", "es-skin-delete", "es-col-swatches", "es-col-tabs", "es-buddy-guns", "es-col-hero"]) {
      expect(rest, cls).not.toMatch(new RegExp(`\\.${cls}[^{]*\\{[^}]*(display:none|visibility:hidden)`));
    }
    expect(CSS).toContain(".es-col-strip,.es-col-info{display:contents}");
  });
});
