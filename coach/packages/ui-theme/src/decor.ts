// Visual language v2: the decoration layer and the multi-part choreography. Opt-in on top of THEME_CSS
// (export THEME_FULL_CSS = everything). This module holds what openVaim's page draws; the rest is in decor-extra.ts,
// so the in-page bundle never carries it.
//
// Vocabulary (see the refs): key art 01 = paper ground, coral angular shards, indigo circuit traces ending in dots or
// bars, edge tick rulers, tiny spaced-caps edge labels with "·" squares and index numbers, navy side bars with
// stepped notches, a vertical wordmark. Client 04 = gold double diagonal stripes in the corners, chevron slots with a
// level hex on top. Champions 03 = charcoal, long gold corner brackets with a hook, hairline double frames, a
// blackletter headline under a small gold kicker.
//
// Choreography: an element with .vc-in (see kit) gets its start time --vc-at; its parts start relative to it:
//   .vc-p-frame   hairline frame draws in (left → right)                  at +0
//   .vc-p-fill    fill wipes down                                         at +--vc-o-fill   (120ms)
//   .vc-p-stripes stripes slide in diagonally                             at +--vc-o-stripes(200ms)
//   .vc-p-label   label rises and fades                                   at +--vc-o-label  (280ms)
//   .vc-p-flash   accent flashes (blink, lock)                            at +--vc-o-flash  (420ms)
//   .vc-p-glint   one light sweep across the element                      at +--vc-o-glint  (520ms)
// Offsets are custom properties, so a surface can retime a part without new CSS. All one-shot, fill backwards,
// compositor-only (transform / opacity / clip-path).

import { DECOR_PAGE_MOTION_CSS } from "./motion.js";
import { THEME_CSS, minifyCss } from "./core.js";

export const G = (c: string, pos: string, size: string) => `linear-gradient(${c} 0 0) ${pos}/${size} no-repeat`;
export const SPACED = "font:600 9px/1 var(--vc-font-cond);letter-spacing:.48em;text-transform:uppercase";


/** The decoration Coach draws inside openVaim: display type, edge labels, traces, ruler, hex. */
export const DECOR_PAGE_CSS = DECOR_PAGE_MOTION_CSS + `
/* ---------- type */
.vc-display{margin:0;font:900 var(--vc-fs,56px)/.86 var(--vc-display);text-transform:uppercase;letter-spacing:.004em}
.vc-edge-label{display:inline-flex;align-items:center;gap:1.1em;${SPACED};color:var(--vc-coral);white-space:nowrap}
.vc-edge-label>b{font:900 10px/1 var(--vc-display);letter-spacing:.08em;color:inherit;opacity:.85}
.vc-edge-label>b::after{content:"//";margin-left:.5em;opacity:.5}
.vc-sep{display:inline-block;width:4px;height:4px;flex:none;background:currentColor}

/* ---------- circuit traces: indigo lines with a dot or bar terminal. Size the box; the line runs along its edges.
   .vc-trace-l (down then across), .vc-trace-j (across then down); the straight ones are in decor-extra.ts. */
.vc-trace{--vc-trace-c:var(--vc-circuit);--vc-tw:2px;position:absolute;pointer-events:none}
.vc-trace::after{content:"";position:absolute;width:8px;height:8px;border-radius:50%;background:var(--vc-trace-c)}
.vc-trace.vc-bar::after{width:12px;height:4px;border-radius:0}
.vc-trace-l{background:${G("var(--vc-trace-c)", "0 0", "var(--vc-tw) 100%")},${G("var(--vc-trace-c)", "0 100%", "100% var(--vc-tw)")}}
.vc-trace-l::after{right:-6px;bottom:-3px}
.vc-trace-j{background:${G("var(--vc-trace-c)", "0 0", "100% var(--vc-tw)")},${G("var(--vc-trace-c)", "100% 0", "var(--vc-tw) 100%")}}
.vc-trace-j::after{right:-3px;bottom:-6px}

/* ---------- rulers, dashes, dots */
.vc-ruler{height:10px;background:repeating-linear-gradient(90deg,currentColor 0 1px,transparent 1px 50px) 0 0/100% 10px no-repeat,repeating-linear-gradient(90deg,currentColor 0 1px,transparent 1px 10px) 0 100%/100% 5px no-repeat;color:var(--vc-line-2)}

/* ---------- level hex badge (top of the ready card) */
.vc-hex{display:inline-grid;place-items:center;min-width:52px;height:22px;padding:0 14px;font:600 12px/1 var(--vc-font-cond);letter-spacing:.06em;color:var(--vc-paper);
 background:${G("var(--vc-paper)", "0 50%", "6px 6px")},${G("var(--vc-paper)", "100% 50%", "6px 6px")},#0d141b;clip-path:polygon(10px 0,calc(100% - 10px) 0,100% 50%,calc(100% - 10px) 100%,10px 100%,0 50%);box-shadow:inset 0 0 0 1px rgba(236,232,225,.6)}

/* ---------- motion levels */
html[data-vc-motion=reduced] .vc-in::before,html[data-vc-motion=reduced] .vc-in::after{animation-name:vc-fade!important;animation-duration:var(--vc-t-fast)!important;animation-delay:0ms!important}
html[data-vc-motion=off] .vc-in::before,html[data-vc-motion=off] .vc-in::after{animation:none!important}
@media (prefers-reduced-motion:reduce){.vc-in::before,.vc-in::after{animation:none!important}}
`;

/** THEME_CSS plus that decoration: what Coach injects into a stock openVaim page. */
export const THEME_PAGE_CSS = THEME_CSS + minifyCss(DECOR_PAGE_CSS);
