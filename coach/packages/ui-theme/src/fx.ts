// Motion v1: the logo-sting primitives (VCT-style glitch reveal, masked display word, HUD corner markers, wordmark
// dash assemble). Each class plays ONCE when it is applied (or when its element is inserted / shown again); re-add the
// class to replay. Compositor-only: every keyframe moves transform, opacity or clip-path. Nothing loops.
// Ships with THEME_FULL_CSS only (the in-page adapter bundle never carries it). The keyframes are public, so a screen
// can run the same beats from its own intro selector (e.g. `.vc-sh.vc-sh-in .vc-sh-title{animation:vc-glitch …}`).
//
// - .vc-glitch-in: the element appears in stepped horizontal slices that jump sideways (~500 ms, steps).
//   Add .vc-glitch-gx for the offset ghost blocks (paper + coral rects that flash beside it; uses ::before).
// - .vc-mask-word: display text filled with an image or gradient (--vc-mask: any background-image, e.g. map art) via
//   background-clip:text. Enters in blocks: stepped rect clips, with a solid paper bar riding the reveal (::after).
// - .vc-hud: crosshair corner markers around a panel (::before brackets + dots, ::after "+" and edge ticks). Draws in.
//   --vc-hud-o (offset outside the box, default 10px), --vc-hud-d (delay).
// - .vc-dash-mark: a wordmark with dashes either side ( -WORD- ). Letters assemble through closing slits while the
//   dashes grow outward. Dashes are ::before/::after.
// Shared knobs: --vc-fx-d (delay; inherits, so set it on the part itself), --vc-fx-ms (duration scale, 1 = default).

export const FX_KEYFRAMES = ["vc-glitch", "vc-glitch-gx", "vc-mask-wipe", "vc-mask-bar", "vc-hud-in", "vc-hud-tick", "vc-dash-slit", "vc-dash-grow", "vc-block-wipe"] as const;

const D = "var(--vc-fx-d,0ms)";
/** The HUD has its own delay var: it usually wraps other sting parts, which inherit --vc-fx-d. */
const HD = "var(--vc-hud-d,0ms)";
const MS = (ms: number) => `calc(${ms}ms * var(--vc-fx-ms,1))`;
/** A filled rect for backgrounds. */
const R = (c: string, pos: string, size: string) => `linear-gradient(${c} 0 0) ${pos}/${size} no-repeat`;
const P = "var(--vc-hud-c,rgba(236,232,225,.62))";
const DOT = "var(--vc-hud-dot,var(--vc-paper))";
/** Corner L (len l) at a background position. */
const L = (pos: string, l: string) => `${R(P, pos, `${l} 1px`)},${R(P, pos, `1px ${l}`)}`;
/** 12-point "comb" polygon: the full box with two vertical slits [a,b] and [c,d] (nonzero fill leaves the slits empty). */
const SLIT = (a: string, b: string, c: string, d: string, l = "0%", r = "100%") =>
  `polygon(${l} 0,${a} 0,${a} 100%,${b} 100%,${b} 0,${c} 0,${c} 100%,${d} 100%,${d} 0,${r} 0,${r} 100%,${l} 100%)`;

export const FX_CSS = `
@keyframes vc-glitch{0%{clip-path:inset(50% -12% 50% -12%);transform:translate3d(-20px,0,0)}9%{clip-path:inset(10% -12% 68% -12%);transform:translate3d(18px,0,0)}18%{clip-path:inset(60% -12% 12% -12%);transform:translate3d(-13px,0,0)}27%{clip-path:inset(0 -12% 54% -12%);transform:translate3d(9px,0,0)}36%{clip-path:inset(34% -12% 30% -12%);transform:translate3d(-16px,0,0)}46%{clip-path:inset(0 -12% 20% -12%);transform:translate3d(5px,0,0)}58%{clip-path:inset(44% -12% 0 -12%);transform:translate3d(-6px,0,0)}70%{clip-path:inset(0 -12% 6% -12%);transform:translate3d(3px,0,0)}82%{clip-path:inset(0 -12% 0 -12%);transform:translate3d(-2px,0,0)}to{clip-path:inset(-12%);transform:none}}
@keyframes vc-glitch-gx{0%{opacity:0;transform:none}9%{opacity:1;transform:translate3d(22px,0,0)}18%{opacity:1;transform:translate3d(-34px,10px,0)}27%{opacity:0}36%{opacity:1;transform:translate3d(12px,-8px,0) scaleX(1.6)}50%{opacity:1;transform:translate3d(-6px,4px,0) scaleX(.6)}62%{opacity:0}to{opacity:0}}
@keyframes vc-mask-wipe{0%{clip-path:inset(0 100% 0 0)}10%{clip-path:inset(34% 82% 30% 0)}20%{clip-path:inset(0 64% 46% 6%)}30%{clip-path:inset(18% 46% 0 0)}42%{clip-path:inset(0 30% 22% 0)}54%{clip-path:inset(8% 14% 0 0)}66%{clip-path:inset(0 4% 12% 0)}78%{clip-path:inset(0 0 0 0)}to{clip-path:inset(0 0 0 0)}}
@keyframes vc-mask-bar{0%{clip-path:inset(0 100% 0 0)}8%{clip-path:inset(28% 74% 18% 0)}18%{clip-path:inset(0 56% 46% 10%)}28%{clip-path:inset(12% 36% 0 24%)}40%{clip-path:inset(0 18% 30% 44%)}52%{clip-path:inset(46% 0 0 60%)}64%{clip-path:inset(0 0 64% 82%)}76%,to{clip-path:inset(0 0 0 100%)}}
@keyframes vc-block-wipe{0%{clip-path:inset(0 100% 0 0)}45%{clip-path:inset(0 0 0 0)}to{clip-path:inset(0 0 0 100%)}}
@keyframes vc-hud-in{0%{opacity:0;transform:scale(1.14)}28%{opacity:1}40%{opacity:.25}55%{opacity:1;transform:scale(.99)}to{opacity:1;transform:none}}
@keyframes vc-hud-tick{0%{opacity:0;transform:translate3d(0,-4px,0)}40%{opacity:1;transform:none}55%{opacity:0}70%,to{opacity:1;transform:none}}
@keyframes vc-dash-slit{0%{clip-path:${SLIT("50%", "50%", "50%", "50%", "50%", "50%")}}14%{clip-path:${SLIT("30%", "44%", "58%", "60%", "18%", "82%")}}28%{clip-path:${SLIT("22%", "40%", "61%", "70%", "4%", "96%")}}44%{clip-path:${SLIT("36%", "44%", "66%", "70%", "0%", "100%")}}60%{clip-path:${SLIT("40%", "43%", "80%", "80%", "0%", "100%")}}76%,to{clip-path:${SLIT("50%", "50%", "80%", "80%", "0%", "100%")}}}
@keyframes vc-dash-grow{0%{transform:scaleX(0)}40%{transform:scaleX(.35)}60%{transform:scaleX(1.25)}to{transform:none}}

.vc-glitch-in{animation:vc-glitch ${MS(480)} steps(1,end) ${D} backwards}
:where(.vc-glitch-gx){position:relative}
.vc-glitch-gx::before{content:"";position:absolute;inset:-8% -14%;z-index:1;pointer-events:none;opacity:0;
 background:${R("var(--vc-paper)", "2% 30%", "16% 18%")},${R("var(--vc-coral)", "96% 66%", "12% 14%")},${R("var(--vc-paper)", "46% 94%", "24% 5%")},${R("var(--vc-coral)", "20% 6%", "5% 4%")};
 animation:vc-glitch-gx ${MS(480)} steps(1,end) ${D} both}

.vc-mask-word{--es-head:var(--vc-display);position:relative;display:inline-block;font-family:var(--vc-display);font-weight:900;text-transform:uppercase;line-height:.82;
 color:transparent;-webkit-text-fill-color:transparent;
 background:var(--vc-mask,linear-gradient(104deg,#f4f1ec 0 34%,var(--vc-coral) 34% 36%,#ece8e1 36% 58%,#b9b3aa 58% 61%,#ece8e1 61%)) var(--vc-mask-pos,50% 50%)/cover;
 -webkit-background-clip:text;background-clip:text;animation:vc-mask-wipe ${MS(620)} steps(1,end) ${D} backwards}
.vc-mask-word::after{content:"";position:absolute;inset:6% -2%;pointer-events:none;background:${R("var(--vc-coral)", "100% 0", "6px 100%")},var(--vc-paper);
 clip-path:inset(0 0 0 100%);animation:vc-mask-bar ${MS(620)} steps(1,end) ${D} both}

:where(.vc-hud){position:relative}
.vc-hud::before,.vc-hud::after{content:"";position:absolute;inset:calc(-1 * var(--vc-hud-o,10px));pointer-events:none}
.vc-hud::before{--l:var(--vc-hud-l,14px);background:${L("0 0", "var(--l)")},${L("100% 0", "var(--l)")},${L("0 100%", "var(--l)")},${L("100% 100%", "var(--l)")},
 ${R(DOT, "6px 6px", "2px 2px")},${R(DOT, "calc(100% - 6px) calc(100% - 6px)", "2px 2px")},${R(DOT, "calc(100% - 6px) 6px", "2px 2px")},${R(DOT, "6px calc(100% - 6px)", "2px 2px")};
 animation:vc-hud-in ${MS(520)} var(--vc-ease) ${HD} both}
.vc-hud::after{inset:calc(-1 * var(--vc-hud-o,10px) - 7px);--x:var(--vc-hud-x,var(--vc-coral));
 background:${R("var(--x)", "0 3px", "7px 1px")},${R("var(--x)", "3px 0", "1px 7px")},${R("var(--x)", "100% calc(100% - 3px)", "7px 1px")},${R("var(--x)", "calc(100% - 3px) 100%", "1px 7px")},
 ${R(P, "calc(100% - 26px) 0", "1px 9px")},${R(P, "26px 100%", "1px 9px")},${R(P, "calc(100% - 34px) 4px", "5px 1px")},${R(P, "34px calc(100% - 4px)", "5px 1px")};
 animation:vc-hud-tick ${MS(560)} steps(1,end) calc(${HD} + ${MS(260)}) both}

.vc-dash-mark{--vc-dash:.9em;position:relative;display:inline-block;padding:0 calc(var(--vc-dash) + .2em);animation:vc-dash-slit ${MS(520)} steps(1,end) ${D} backwards}
.vc-dash-mark::before,.vc-dash-mark::after{content:"";position:absolute;top:calc(50% - .05em);width:var(--vc-dash);height:.1em;
 animation:vc-dash-grow ${MS(520)} var(--vc-ease-snap) calc(${D} + ${MS(200)}) backwards}
.vc-dash-mark::before{left:0;transform-origin:right center;background:${R("currentColor", "0 0", "22% 100%")},${R("currentColor", "100% 0", "64% 100%")}}
.vc-dash-mark::after{right:0;transform-origin:left center;background:${R("currentColor", "100% 0", "22% 100%")},${R("currentColor", "0 0", "64% 100%")}}

html[data-vc-motion=reduced] :is(.vc-glitch-in,.vc-mask-word,.vc-dash-mark),html[data-vc-motion=reduced] :is(.vc-hud,.vc-dash-mark)::before,html[data-vc-motion=reduced] :is(.vc-hud,.vc-dash-mark)::after{animation:vc-fade var(--vc-t-fast) linear both!important}
html[data-vc-motion=reduced] .vc-glitch-gx::before,html[data-vc-motion=off] .vc-glitch-gx::before,html[data-vc-motion=reduced] .vc-mask-word::after,html[data-vc-motion=off] .vc-mask-word::after{animation:none!important;opacity:0}
html[data-vc-motion=off] :is(.vc-glitch-in,.vc-mask-word,.vc-dash-mark),html[data-vc-motion=off] :is(.vc-hud,.vc-dash-mark)::before,html[data-vc-motion=off] :is(.vc-hud,.vc-dash-mark)::after{animation:none!important}
@media (prefers-reduced-motion:reduce){:is(.vc-glitch-in,.vc-mask-word,.vc-dash-mark),:is(.vc-hud,.vc-dash-mark)::before,:is(.vc-hud,.vc-dash-mark)::after{animation:none!important}.vc-glitch-gx::before,.vc-mask-word::after{animation:none!important;opacity:0}}
`;
