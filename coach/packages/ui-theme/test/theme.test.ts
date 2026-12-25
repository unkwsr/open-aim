import { describe, expect, it } from "vitest";
import {
  CHEVRON, COLOR, CONTROLS_CSS, DECOR_CSS, DECOR_KEYFRAMES, DECOR_MOTION_CSS, KEYFRAMES, KIT_CSS, MOTION_CSS, NOTCH, NOTCH_EDGE, THEME_CSS, THEME_FULL_CSS, TOKENS_CSS,
  WIPE, FX_CSS, FX_KEYFRAMES, choreograph, cueOf, minifyCss,
} from "../src/index.js";
import { FONTS_CSS } from "../src/fonts.js";

describe("ui-theme", () => {
  it("exposes every color as a --vc- custom property", () => {
    for (const v of Object.values(COLOR)) expect(TOKENS_CSS).toContain(v);
    expect(TOKENS_CSS).toContain("--vc-navy-2:#16222e");
    expect(TOKENS_CSS).toContain("--vc-coral-d:#d93847");
    expect(TOKENS_CSS).toContain("--vc-paper-dim:");
  });
  it("defines every keyframe it names", () => {
    for (const k of KEYFRAMES) expect(MOTION_CSS).toContain(`@keyframes ${k}{`);
  });
  it("animates only compositor properties", () => {
    const bodies = [...MOTION_CSS.matchAll(/@keyframes [\w-]+\{(.*)\}\n/g)].map((m) => m[1] ?? "");
    expect(bodies.length).toBeGreaterThan(5);
    for (const b of bodies) for (const prop of b.matchAll(/([a-z-]+):/g)) expect(["opacity", "transform", "clip-path"]).toContain(prop[1]);
  });
  it("honours reduced motion and the off level", () => {
    expect(THEME_CSS).toContain("prefers-reduced-motion:reduce");
    expect(THEME_CSS).toContain("html[data-vc-motion=off]");
  });
  it("minifies without breaking calc() or selectors", () => {
    expect(minifyCss("a > b {\n  width: calc(100% - 6px);\n}\n/* x */")).toBe("a>b{width:calc(100% - 6px)}");
    // The button family (CTA, secondary, slot, tab, seg, toggle) roughly doubled the kit, the layered hover states
    // (wipe + edge + sweep, brackets, stripe edge, gold tip, press flash, host guard) added ~5 KB; one small static sheet.
    // v3 furniture (bar bevel / index ticks / sheen bands, secondary tick + bevel, ghost brackets, paper EQUIP, tab glow +
    // index, seg foot, toggle hatch, chip marker, slot dash, card ticks) added ~3 KB; --vc-ne is shared, not repeated.
    // Motion v1 button upgrade (split bracket frame with corner squares, wider coral band, frame pull-in) ~0.6 KB.
    expect(THEME_CSS.length).toBeLessThan(35_000);
  });

  it("ships the lobby-load button family and keeps the old class names", () => {
    for (const c of [".vc-btn{", ".vc-btn-primary", ".vc-btn-ghost", ".vc-btn-wide", ".vc-icon-btn{", ".vc-card{", ".vc-chip{",
      ".vc-cta", ".vc-btn-text{", ".vc-btn-danger{", ".vc-tab{", ".vc-tabs{", ".vc-seg{", ".vc-toggle{", ".vc-slot{", ".vc-badge{", ".vc-chev{"]) expect(KIT_CSS).toContain(c);
    expect(NOTCH).toContain("var(--vc-n)");
    expect(CHEVRON).toContain("var(--vc-chev)");
    expect(NOTCH_EDGE.split("linear-gradient").length - 1).toBe(6);
  });
  it("plays control entries once, backwards fill only, so hover owns the resting state", () => {
    const entries = [...KIT_CSS.matchAll(/animation:(vc-[\w-]+) [^;}]*/g)].map((m) => m[0]);
    expect(entries.length).toBeGreaterThan(10);
    for (const e of entries) {
      if (e.includes("infinite")) expect(e).toMatch(/vc-(busy|pulse|stripe-run)/);
      else if (e.startsWith("animation:vc-sheen")) expect(e).toMatch(/ 1$/); // one sweep per hover
      else if (!e.includes("vc-pulse")) expect(e).toMatch(/backwards$/);
    }
    for (const k of entries.map((e) => (e.split(" ")[0] ?? "").slice(10))) expect(MOTION_CSS).toContain(`@keyframes ${k}{`);
  });
  it("layers every button state, compositor-only, with motion fallbacks", () => {
    // secondary: wipe (one transform) carrying the coral edge and the sweep, brackets on the square corners, press flash, gold focus
    expect(KIT_CSS).toContain(".vc-btn:hover::before{transform:none}");
    expect(KIT_CSS).toContain(".vc-btn:hover::after{opacity:1;scale:1}");
    expect(KIT_CSS).toContain(".vc-btn:active::before{--vc-wipe:#fff");
    expect(KIT_CSS).toContain(".vc-btn:focus-visible{--vc-edge:var(--vc-gold);--vc-bk:var(--vc-gold)}");
    expect(WIPE).toContain("var(--vc-wipe-edge,var(--vc-coral))");
    // CTA: stripe edge runs only while hovered, one sheen per hover, both on the label's pseudos
    expect(KIT_CSS).toMatch(/:is\(\.vc-cta,\.vc-btn-primary\):hover>:first-child::before\{opacity:1;animation:vc-stripe-run [^}]*infinite\}/);
    expect(KIT_CSS).toMatch(/:is\(\.vc-cta,\.vc-btn-primary\):hover>:first-child::after\{animation:vc-sheen [^}]* 1\}/);
    expect(KIT_CSS).toContain(":is(.vc-cta,.vc-btn-primary):is([disabled],[aria-disabled=true])::before{background:");
    // slot: lift + the gold tip underline drawing out from the point
    expect(KIT_CSS).toContain(".vc-slot:is(:hover,:focus-visible)::after{opacity:.85;scale:1}");
    // a host page's button transition / focus outline / press transform never wins (id-weight guard)
    expect(KIT_CSS).toMatch(/:is\([^)]*\.vc-btn,[^)]*\):not\(#vc-g\):not\(#vc-h\)\{transition:var\(--vc-tr,none\)\}/);
    expect(KIT_CSS).toMatch(/:is\([^)]*\.vc-cta,[^)]*\):not\(#vc-g\):not\(#vc-h\):focus-visible\{outline:none!important\}/);
    // the hover keyframes move only compositor properties, and their clip keeps them inside the bar (paired inset)
    for (const k of ["vc-sheen", "vc-stripe-run"]) expect(MOTION_CSS).toContain(`@keyframes ${k}{`);
    // motion levels: off kills transitions, reduced / OS setting make the wipes instant and stop the hover loops
    expect(KIT_CSS).toMatch(/html\[data-vc-motion=off\] :is\([^)]*\.vc-btn[^)]*\)::before[^{]*\{transition:none!important\}/);
    expect(KIT_CSS).toMatch(/html\[data-vc-motion=reduced\] :is\([^)]*\)::before[^{]*\{transition-duration:1ms!important\}/);
    expect(KIT_CSS).toMatch(/prefers-reduced-motion:reduce\)\{[^}]*>:first-child::before[^}]*\{animation:none!important\}/);
  });
  it("never puts a pseudo-element inside :is() (it would be dropped, and the rule with it)", () => {
    for (const css of [KIT_CSS, DECOR_CSS]) expect(css).not.toMatch(/:is\([^(){}]*::/);
  });
  it("respects motion levels for control entries", () => {
    expect(KIT_CSS).toContain("html[data-vc-motion=off] :is(.vc-in");
    expect(KIT_CSS).toContain("html[data-vc-motion=reduced] :is(.vc-in");
    expect(KIT_CSS).toMatch(/prefers-reduced-motion:reduce\)\{:is\(\.vc-in/);
  });

  it("defines the decor keyframes, compositor-only, and ships them only in THEME_FULL_CSS", () => {
    for (const k of DECOR_KEYFRAMES) expect(DECOR_MOTION_CSS).toContain(`@keyframes ${k}{`);
    const bodies = [...DECOR_MOTION_CSS.matchAll(/@keyframes [\w-]+\{(.*)\}\n/g)].map((m) => m[1] ?? "");
    expect(bodies.length).toBe(DECOR_KEYFRAMES.length);
    for (const b of bodies) for (const prop of b.matchAll(/([a-z-]+):/g)) expect(["opacity", "transform", "clip-path"]).toContain(prop[1]);
    expect(THEME_CSS).not.toContain("@keyframes vc-diag");
    expect(THEME_FULL_CSS.startsWith(THEME_CSS)).toBe(true);
    expect(THEME_FULL_CSS).toContain("@keyframes vc-diag");
  });
  it("decor entries are one-shot and honour motion levels", () => {
    const entries = [...DECOR_CSS.matchAll(/animation:(vc-[\w-]+) [^;}]*/g)].map((m) => m[0]);
    expect(entries.length).toBeGreaterThan(20);
    for (const e of entries) {
      expect(e).not.toContain("infinite");
      expect(e).toMatch(/(backwards|both)$/);
      const k = (e.split(" ")[0] ?? "").slice(10);
      expect(MOTION_CSS + DECOR_MOTION_CSS).toContain(`@keyframes ${k}{`);
    }
    expect(DECOR_CSS).toContain("html[data-vc-motion=off]");
    expect(DECOR_CSS).toContain("prefers-reduced-motion:reduce");
  });
  it("ships the v2 vocabulary", () => {
    for (const c of [".vc-shard{", ".vc-trace{", ".vc-ruler{", ".vc-edge-label{", ".vc-corners", ".vc-frame2", ".vc-stripe-block{", ".vc-glint",
      ".vc-mark{", ".vc-hex{", ".vc-panel{", ".vc-stat{", ".vc-levels{", ".vc-swatch{", ".vc-display{", ".vc-blackletter{", ".vc-p-frame", ".vc-p-fill", ".vc-p-label", ".vc-p-flash", ".vc-p-stripes"])
      expect(DECOR_CSS).toContain(c);
    expect(TOKENS_CSS).toContain("--vc-display:");
    expect(TOKENS_CSS).toContain("--vc-accent:");
    expect(TOKENS_CSS).toContain("--vc-font-cond:");
    // decor ≈ 16 KB + surfaces / form controls (CONTROLS_CSS) ≈ 13.5 KB + sting primitives (FX_CSS) ≈ 8 KB on top of THEME_CSS.
    expect(THEME_FULL_CSS.length).toBeLessThan(73_500);
  });
  it("ships the motion-v1 sting primitives in THEME_FULL_CSS only: compositor-only, one-shot, with motion fallbacks", () => {
    for (const k of FX_KEYFRAMES) expect(FX_CSS).toContain(`@keyframes ${k}{`);
    const bodies = [...FX_CSS.matchAll(/@keyframes [\w-]+\{(.*)\}\n/g)].map((m) => m[1] ?? "");
    expect(bodies.length).toBe(FX_KEYFRAMES.length);
    for (const b of bodies) for (const prop of b.matchAll(/([a-z-]+):/g)) expect(["opacity", "transform", "clip-path"]).toContain(prop[1]);
    for (const c of [".vc-glitch-in{", ".vc-glitch-gx::before{", ".vc-mask-word{", ".vc-hud::before", ".vc-dash-mark{"]) expect(FX_CSS).toContain(c);
    const entries = [...FX_CSS.matchAll(/animation:(vc-[\w-]+) [^;}]*/g)].map((m) => m[0]);
    expect(entries.length).toBeGreaterThan(6);
    for (const e of entries) {
      expect(e).not.toContain("infinite");
      expect(e).toMatch(/(backwards|both)(!important)?$/);
    }
    expect(FX_CSS).toContain("html[data-vc-motion=off]");
    expect(FX_CSS).toContain("html[data-vc-motion=reduced]");
    expect(FX_CSS).toContain("prefers-reduced-motion:reduce");
    expect(FX_CSS).not.toMatch(/:is\([^(){}]*::/);
    expect(THEME_CSS).not.toContain("vc-glitch");
    expect(THEME_FULL_CSS).toContain(minifyCss(".vc-glitch-in{"));
  });
  it("ships the surfaces and form controls, one-shot and compositor-only", () => {
    for (const c of [".vc-field{", ".vc-input{", ".vc-range{", ".vc-check{", ".vc-list{", ".vc-row{", ".vc-tile{", ".vc-scrim{", ".vc-modal{", ".vc-toast{",
      ".vc-progress{", ".vc-loader{", ".vc-empty{", ".vc-tip{", ".vc-head{"]) expect(CONTROLS_CSS).toContain(c);
    expect(THEME_FULL_CSS).toContain(minifyCss(".vc-modal-foot{display:flex"));
    for (const c of [".vc-btn-paper{", ".vc-ix{", ".vc-tab>small{"]) expect(KIT_CSS).toContain(c);
    const entries = [...CONTROLS_CSS.matchAll(/animation:(vc-[\w-]+) [^;}]*/g)].map((m) => m[0]);
    expect(entries.length).toBeGreaterThan(10);
    for (const e of entries) {
      if (e.includes("infinite")) expect(e).toMatch(/^animation:vc-pulse /); // the loader's three tiny dots only
      else expect(e).toMatch(/(backwards|both)$/);
      expect(MOTION_CSS + DECOR_MOTION_CSS).toContain(`@keyframes ${(e.split(" ")[0] ?? "").slice(10)}{`);
    }
    expect(CONTROLS_CSS).not.toMatch(/:is\([^(){}]*::/);
    expect(CONTROLS_CSS).not.toContain("backdrop-filter");
    expect(CONTROLS_CSS).not.toContain("${");
  });
  it("inlines fonts as data: URLs only (openVaim and the viewer CSP allow no network)", () => {
    expect(FONTS_CSS).not.toMatch(/https?:/i);
    expect(FONTS_CSS).not.toMatch(/url\((?!data:font\/woff2;base64,)/);
    expect(FONTS_CSS.match(/@font-face/g)?.length).toBe(5);
    for (const f of ["Big Shoulders Display", "Barlow", "Barlow Semi Condensed", "Pirata One"]) expect(FONTS_CSS).toContain(`font-family:"${f}"`);
    expect(FONTS_CSS.length).toBeLessThan(120 * 1024);
    expect(THEME_CSS).not.toContain("@font-face");
  });
  it("resolves choreography cues", () => {
    const cues = { art: 380, cta: 1800 };
    expect(cueOf("250", 0)).toBe(250);
    expect(cueOf("art", 0, { cues })).toBe(380);
    expect(cueOf("art+120", 0, { cues })).toBe(500);
    expect(cueOf("cta-100", 0, { cues })).toBe(1700);
    expect(cueOf("", 400, { stagger: 70 })).toBe(470);
    expect(cueOf("nope", 400)).toBe(450);
  });
  it("choreograph cues every element and restarts it", () => {
    const mk = (vc: string) => {
      const classes = new Set<string>(["vc-in"]);
      const style = new Map<string, string>();
      return {
        dataset: { vc }, offsetWidth: 1,
        classList: { add: (c: string) => classes.add(c), remove: (c: string) => classes.delete(c), has: (c: string) => classes.has(c) },
        style: { setProperty: (k: string, v: string) => style.set(k, v) },
        _style: style, _classes: classes,
      };
    };
    const els = [mk("0"), mk(""), mk("cta"), mk("")];
    const root = { querySelectorAll: () => els } as unknown as ParentNode;
    const r = choreograph(root, { cues: { cta: 900 }, stagger: 40 });
    expect(r).toEqual({ count: 4, last: 940 });
    expect(els.map((e) => e._style.get("--vc-at"))).toEqual(["0ms", "40ms", "900ms", "940ms"]);
    for (const e of els) expect(e._classes.has("vc-in")).toBe(true);
  });
});
