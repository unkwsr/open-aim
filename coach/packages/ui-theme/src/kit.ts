import { NOTCH, CHEVRON } from "./tokens.js";
// Component styles shared by every Coach surface. All selectors are .vc-* so they never touch openVaim's own UI.
//
// Button / card family: one shape language taken from the VALORANT client lobby load (ref 04): dark chevron-bottom
// slots with hairline frames and a "+" target, the "ready" card that scales up last with a gold outline, and the
// FIND MATCH bar that grows from a coral strip before its label fades in. Every control has its own entry that
// rhymes with that clip, plus hover / press / focus / disabled / busy states.
//
// Entry: add class "vc-in" (optionally --vc-i stagger index, --vc-d delay). It plays once when the element is
// inserted; fill mode is "backwards", so once it ends the resting rules (and hover) own every property again and the
// class can stay. Interactive states move with the individual `translate` / `scale` properties and entries with
// `transform`, so the two never fight. Only transform / opacity / clip-path animate; hover fills and colors use
// short transitions on small boxes. Nothing loops except the busy bar (while aria-busy is set).
//
// States, per control (all compositor-only; transitions come from --vc-tr through one id-weight host guard, so a host
// page's own button transition / focus outline / press transform never wins; focus rings are drawn by the controls):
// - .vc-btn (secondary): notched hairline, faint fill; entry = notch draws open. Hover = a paper fill wipes in behind
//   a slanted coral edge with a light sweep riding ahead of it (one transform, WIPE), brackets close in on the two
//   square corners, the chevron slides. Press = squeeze + white flash. Focus = gold edge + brackets. Disabled = hatch.
//   Variants: -ghost (no fill), -sm, -wide, -danger (hatched coral wipe).
// - .vc-cta / .vc-btn-primary: coral bar in a hairline frame; entry = strip grows into the bar, label fades in. Hover =
//   bar brightens, frame brackets close in, one sheen crosses the bar, a stripe edge runs along its foot (both on the
//   label's own pseudos, positioned on the button), the chevron slides. Press = squeeze + white flash; focus = gold
//   frame; disabled = hatched slate bar; aria-busy = running bar.
// - .vc-slot: chevron-bottom tile; hover lifts, brightens the frame and draws the gold underline along the tip (out
//   from the point); selected = the ready card (gold frame, scale-up); press = settle; disabled = hatched.
// - .vc-btn-text, .vc-icon-btn, .vc-tabs, .vc-seg, .vc-toggle: underline / diamond / underline / paper block / knob.
// Reduced motion: wipes and underlines are instant, the hover loops stop; off: no transitions at all.
//
// Markup notes: a CTA's label goes in a child (<span>) so it can fade in after the bar; an optional <i class="vc-chev">
// draws the chevron that nudges on hover. A slot (<div class="vc-slot">) with no children shows the "+" target.

/** One hairline, drawn with a background gradient (no extra elements, no borders that change layout). */
const LINE = (pos: string, size: string) => `linear-gradient(var(--vc-edge) 0 0) ${pos}/${size} no-repeat`;
/** A 1px diagonal across a box, corner to corner ("to top right" runs top-left to bottom-right, and the reverse). */
const DIAG = (dir: string, pos: string, size: string, w = ".5px") =>
  `linear-gradient(${dir},transparent calc(50% - ${w}),var(--vc-edge) 0 calc(50% + ${w}),transparent 0) ${pos}/${size} no-repeat`;
const N = "var(--vc-n)";
/** Hairline outline of the notched shape (top-left and bottom-right cut by --vc-n), in --vc-edge. A background value. */
export const NOTCH_EDGE = [
  LINE(`${N} 0`, `calc(100% - ${N}) 1px`), LINE("0 100%", `calc(100% - ${N}) 1px`),
  LINE(`0 ${N}`, `1px calc(100% - ${N})`), LINE("100% 0", `1px calc(100% - ${N})`),
  DIAG("to bottom right", "0 0", `${N} ${N}`, ".75px"), DIAG("to bottom right", "100% 100%", `${N} ${N}`, ".75px"),
].join(",");
const C = "var(--vc-chev-in)";
/** Inner hairline frame of a slot (top, sides, the two diagonals of the pointed bottom; depth --vc-chev-in). A background value. */
export const SLOT_EDGE = [
  LINE("0 0", "100% 1px"), LINE("0 0", `1px calc(100% - ${C})`), LINE("100% 0", `1px calc(100% - ${C})`),
  DIAG("to top right", "0 100%", `50.5% ${C}`, ".6px"), DIAG("to bottom right", "100% 100%", `50.5% ${C}`, ".6px"),
].join(",");
/** 3px squares on all four corners (the CTA frame's nodes). */
const SQ4 = ["0 0", "100% 0", "0 100%", "100% 100%"].map((p) => `linear-gradient(var(--vc-edge) 0 0) ${p}/3px 3px no-repeat`).join(",");
/** Corner brackets (top-left + bottom-right) used by the CTA frame. */
const BRACKETS = (s: number) => [LINE("0 0", `${s}px 1px`), LINE("0 0", `1px ${s}px`), LINE("100% 100%", `${s}px 1px`), LINE("100% 100%", `1px ${s}px`),
  LINE("100% 0", `${s}px 1px`), LINE("100% 0", `1px ${s}px`), LINE("0 100%", `${s}px 1px`), LINE("0 100%", `1px ${s}px`)].join(",");
/** The "+" target inside a diamond (empty slot). */
const TARGET = "linear-gradient(var(--vc-paper),var(--vc-paper)) 50% 50%/11px 1px no-repeat,linear-gradient(var(--vc-paper),var(--vc-paper)) 50% 50%/1px 11px no-repeat,"
  + ["0 0", "100% 0", "0 100%", "100% 100%"].map((p, i) => DIAG(i === 0 || i === 3 ? "to bottom right" : "to top right", p, "50% 50%", ".5px")).join(",");

/** Entry animation on the element or a pseudo: runs at the element's start time (--vc-at) plus `at` ms. */
const IN = (k: string, ms: number, at = 0, ease = "var(--vc-ease)") => `animation:${k} ${ms}ms ${ease} calc(var(--vc-at) + ${at}ms) backwards`;
const T = (...p: string[]) => `transition:${p.map((x) => `${x} var(--vc-t) var(--vc-ease)`).join(",")}`;
/** Brackets on the two square corners of a notched box (top-right, bottom-left), in --vc-bk. */
const BK2 = (s: number) => [["100% 0", `${s}px 1px`], ["100% 0", `1px ${s}px`], ["0 100%", `${s}px 1px`], ["0 100%", `1px ${s}px`]]
  .map(([p, z]) => `linear-gradient(var(--vc-bk) 0 0) ${p}/${z} no-repeat`).join(",");
/** 3px corner squares on the two square corners (top-right, bottom-left), in --vc-bk: the split frame's nodes. */
const SQ2 = "linear-gradient(var(--vc-bk) 0 0) 100% 0/3px 3px no-repeat,linear-gradient(var(--vc-bk) 0 0) 0 100%/3px 3px no-repeat";
/**
 * The hover wipe of a box that is 56px wider than its button and slides in from the left (transform only): paper fill
 * (--vc-wipe), a slanted coral edge (--vc-wipe-edge) and a light sweep riding just ahead of it, past the right edge.
 */
export const WIPE = "linear-gradient(112deg,var(--vc-wipe,var(--vc-paper)) calc(100% - 52px),var(--vc-wipe-edge,var(--vc-coral)) 0 calc(100% - 38px),"
  + "transparent 0 calc(100% - 34px),var(--vc-wipe-edge,var(--vc-coral)) 0 calc(100% - 31px),transparent 0 calc(100% - 26px),rgba(255,255,255,.3) 0 calc(100% - 14px),transparent 0)";
/** Static furniture of the coral bars (CTA, primary): inner bevel line, darker foot, three index ticks on the left, a
 * double sheen band toward the right end. Painted over --vc-bar in one background (no extra elements). */
const BAR_DECO = "linear-gradient(rgba(255,255,255,.5) 0 0) 6px 3px/calc(100% - 12px) 1px no-repeat,linear-gradient(rgba(60,0,10,.28) 0 0) 0 100%/100% 3px no-repeat,"
  + "repeating-linear-gradient(90deg,rgba(255,255,255,.7) 0 2px,transparent 2px 5px) 9px 50%/12px 9px no-repeat,"
  + "linear-gradient(112deg,transparent 64%,rgba(255,255,255,.16) 0 71%,transparent 0 74%,rgba(255,255,255,.1) 0 76%,transparent 0)";
/** Secondary furniture: coral index tick on the left edge, inner bevel along the top, top-lit fill. */
const BTN_DECO = `linear-gradient(var(--vc-tick,var(--vc-coral)) 0 0) 0 50%/2px 42% no-repeat,linear-gradient(rgba(236,232,225,.16) 0 0) calc(${N} + 3px) 3px/calc(100% - ${N} - 8px) 1px no-repeat,`
  + "linear-gradient(180deg,rgba(236,232,225,.1),rgba(236,232,225,.035))";
/** Faint diagonal hatch for disabled controls. */
const HATCH = "repeating-linear-gradient(-55deg,rgba(236,232,225,.07) 0 2px,transparent 2px 7px)";
/** Every interactive control of the family (host-page guard, motion levels). */
const FAMILY = ".vc-btn,.vc-cta,.vc-btn-primary,.vc-btn-text,.vc-icon-btn,.vc-tab,.vc-seg>button,.vc-toggle,.vc-slot";
/** Id weight ×2 (two :not() of ids nothing has) so a host page's own `button{transition}` / `:focus-visible{outline}` /
 * `:active{transform}` never wins. */
const HOST = `:is(${FAMILY}):not(#vc-g):not(#vc-h)`;
/** Controls whose pseudos move on hover (wipes, brackets, underlines): instant under reduced motion. */
const MOVERS = ".vc-btn,.vc-cta,.vc-slot,.vc-tab";
const CAPS = "font:600 12px/1 var(--vc-font-cond);letter-spacing:.14em;text-transform:uppercase";

export const KIT_CSS = `
.vc-root{font-family:var(--vc-font);font-weight:500;font-synthesis-weight:none;color:var(--vc-paper);font-size:13px;line-height:1.4;font-variant-numeric:tabular-nums;-webkit-font-smoothing:antialiased;letter-spacing:.01em}
.vc-root *,.vc-root *::before,.vc-root *::after{box-sizing:border-box}
.vc-label{font:600 11px/1.2 var(--vc-font-cond);letter-spacing:.22em;text-transform:uppercase;color:var(--vc-paper-dim)}
.vc-label-gold{color:var(--vc-gold)}
.vc-title{margin:0;font:900 32px/.88 var(--vc-display);text-transform:uppercase;letter-spacing:.005em;color:var(--vc-paper)}
.vc-num{font:900 26px/.9 var(--vc-display);font-variant-numeric:tabular-nums}
.vc-in{--vc-at:calc(var(--vc-i,0) * var(--vc-stagger) + var(--vc-d,0ms))}
.vc-chev{display:inline-block;flex:none;width:7px;height:11px;background:currentColor;clip-path:polygon(0 0,45% 0,100% 50%,45% 100%,0 100%,55% 50%);transition:translate var(--vc-t) var(--vc-ease-snap)}

/* ---------- secondary .vc-btn */
:is(.vc-btn,.vc-seg,.vc-toggle,.vc-input,.vc-tile){--vc-ne:${NOTCH_EDGE}}
.vc-btn{--vc-edge:var(--vc-line-2);--vc-wipe:var(--vc-paper);--vc-wipe-edge:var(--vc-coral);--vc-bk:rgba(236,232,225,.55);position:relative;isolation:isolate;display:inline-flex;align-items:center;justify-content:center;gap:8px;min-height:34px;padding:0 18px;border:0;cursor:pointer;
 ${CAPS};color:var(--vc-paper);background:var(--vc-ne),${BTN_DECO};clip-path:${NOTCH};--vc-tr:translate var(--vc-t) var(--vc-ease),scale 90ms var(--vc-ease),color var(--vc-t-fast) linear}
.vc-btn::before{content:"";position:absolute;top:0;bottom:0;left:0;width:calc(100% + 56px);z-index:-1;pointer-events:none;transform:translate3d(-100%,0,0);transition:transform 420ms var(--vc-ease);
 background:var(--vc-wipe-x,none) 0 0/calc(100% - 50px) 100% no-repeat,${WIPE}}
.vc-btn::after{content:"";position:absolute;inset:5px;pointer-events:none;opacity:.6;scale:1.05 1.2;background:${SQ2},${BK2(7)};${T("opacity", "scale")}}
.vc-btn:hover{color:var(--vc-navy);--vc-bk:var(--vc-bk-h,var(--vc-navy))}
.vc-btn:hover::before{transform:none}
.vc-btn:hover::after{opacity:1;scale:1}
.vc-btn:hover .vc-chev{translate:4px 0}
.vc-btn:active{scale:.96}
.vc-btn:active::before{--vc-wipe:#fff;transition-duration:0s}
.vc-btn:active::after{scale:.9 .78}
.vc-btn:focus-visible{--vc-edge:var(--vc-gold);--vc-bk:var(--vc-gold)}
.vc-btn:focus-visible::after{opacity:1;scale:1}
.vc-btn.vc-in{${IN("vc-notch-in", 420)}}
.vc-btn-ghost{--vc-n:0px;--vc-edge:rgba(236,232,225,.4);background:${BRACKETS(6)},repeating-linear-gradient(90deg,var(--vc-line-2) 0 3px,transparent 3px 6px) 0 100%/100% 1px no-repeat,linear-gradient(var(--vc-line) 0 0) 0 0/100% 1px no-repeat}
.vc-btn-sm{min-height:28px;padding:0 12px;font-size:11px}
.vc-btn-sm::after{inset:3px;background:${SQ2},${BK2(5)}}
.vc-btn-wide{width:100%;min-height:42px;font-size:14px;letter-spacing:.16em}
:is(.vc-btn,.vc-cta,.vc-tab,.vc-seg>button,.vc-toggle,.vc-icon-btn,.vc-slot,.vc-btn-text):is([disabled],[aria-disabled=true]){opacity:.42;pointer-events:none;filter:grayscale(1)}
.vc-btn:is([disabled],[aria-disabled=true]){background:var(--vc-ne),${HATCH}}

/* ---------- primary .vc-cta .vc-btn-primary */
:is(.vc-cta,.vc-btn-primary){--vc-edge:rgba(236,232,225,.55);--vc-bar:var(--vc-coral);position:relative;isolation:isolate;display:inline-flex;align-items:center;justify-content:center;gap:10px;
 min-height:34px;padding:0 20px;border:0;cursor:pointer;overflow:visible;clip-path:none;background:transparent;color:#fff;${CAPS};--vc-tr:translate var(--vc-t) var(--vc-ease),scale 90ms var(--vc-ease)}
:is(.vc-cta,.vc-btn-primary)::before{content:"";position:absolute;inset:0;width:auto;z-index:-1;transform:none;transform-origin:left top;background:${BAR_DECO};background-color:var(--vc-bar);clip-path:polygon(var(--vc-bn,0px) 0,100% 0,100% calc(100% - var(--vc-bn,0px)),calc(100% - var(--vc-bn,0px)) 100%,0 100%,0 var(--vc-bn,0px));transition:background-color var(--vc-t-fast) linear}
:is(.vc-cta,.vc-btn-primary)::after{content:"";position:absolute;inset:-5px;pointer-events:none;background:${SQ4},${BRACKETS(7)},${LINE("0 0", "calc(50% - 16px) 1px")},${LINE("100% 0", "calc(50% - 16px) 1px")},${LINE("0 100%", "calc(50% - 16px) 1px")},${LINE("100% 100%", "calc(50% - 16px) 1px")},
 repeating-linear-gradient(90deg,var(--vc-edge) 0 1px,transparent 1px 6px) 50% calc(100% - 1px)/34% 4px no-repeat,linear-gradient(var(--vc-coral) 0 0) 0 50%/2px 12px no-repeat,linear-gradient(var(--vc-coral) 0 0) 100% 50%/2px 12px no-repeat;opacity:.55;scale:1;${T("opacity", "scale")}}
.vc-btn-primary{--vc-bn:6px;padding-left:30px}
.vc-btn-primary::after{inset:3px;opacity:0;--vc-edge:rgba(255,255,255,.75);scale:1.12 1.4;background:${BRACKETS(6)}}
:is(.vc-cta,.vc-btn-primary)>:first-child::before,:is(.vc-cta,.vc-btn-primary)>:first-child::after{content:"";position:absolute;z-index:-1;pointer-events:none}
:is(.vc-cta,.vc-btn-primary)>:first-child::before{left:0;bottom:0;width:calc(100% + 12px);height:4px;opacity:0;background:linear-gradient(-60deg,transparent 30%,rgba(255,255,255,.5) 30% 60%,transparent 60%) 0 0/12px 100%;clip-path:inset(0 12px 0 0);transition:opacity var(--vc-t-fast) linear}
:is(.vc-cta,.vc-btn-primary)>:first-child::after{inset:0;background:linear-gradient(105deg,transparent 30%,rgba(255,255,255,.4) 50%,transparent 70%);clip-path:inset(0 0 0 100%)}
.vc-btn-primary>:first-child::before{height:3px}
:is(.vc-cta,.vc-btn-primary):hover{--vc-bar:#ff5865;color:#fff}
:is(.vc-cta,.vc-btn-primary):hover::after{opacity:1;scale:1}
:is(.vc-cta,.vc-btn-primary):hover>:first-child::before{opacity:1;animation:vc-stripe-run 520ms linear infinite}
:is(.vc-cta,.vc-btn-primary):hover>:first-child::after{animation:vc-sheen 760ms var(--vc-ease) 1}
:is(.vc-cta,.vc-btn-primary):hover .vc-chev{translate:5px 0}
:is(.vc-cta,.vc-btn-primary):active{scale:.97 .94}
:is(.vc-cta,.vc-btn-primary):active::after{scale:.97 .84;opacity:1}
:is(.vc-cta,.vc-btn-primary):active>:first-child::after{animation:none;clip-path:none;background:rgba(255,255,255,.32)}
:is(.vc-cta,.vc-btn-primary):focus-visible::after{opacity:1;--vc-edge:var(--vc-gold);scale:1}
:is(.vc-cta,.vc-btn-primary):is([disabled],[aria-disabled=true]){--vc-bar:#2a3542;color:var(--vc-paper-dim)}
:is(.vc-cta,.vc-btn-primary):is([disabled],[aria-disabled=true])::before{background:${HATCH},var(--vc-bar)}
.vc-cta{--vc-bn:5px}
.vc-cta{min-height:48px;padding:0 40px;font:900 23px/1 var(--vc-display);letter-spacing:.03em;margin:5px}
.vc-cta.vc-in::after{${IN("vc-draw", 380, 0, "var(--vc-ease-snap)")}}
:is(.vc-cta,.vc-btn-primary).vc-in{animation:none}
:is(.vc-cta,.vc-btn-primary).vc-in::before{${IN("vc-strip", 560, 140, "var(--vc-ease-snap)")}}
:is(.vc-cta,.vc-btn-primary).vc-in>*{${IN("vc-fade", 300, 560, "linear")}}
:is(.vc-cta,.vc-btn-primary,.vc-btn)[aria-busy=true]{pointer-events:none}
:is(.vc-cta,.vc-btn-primary,.vc-btn)[aria-busy=true]>*{opacity:.55}
:is(.vc-cta,.vc-btn-primary,.vc-btn)[aria-busy=true]::after{content:"";inset:auto 0 0;height:2px;opacity:1;scale:1;background:linear-gradient(90deg,rgba(255,255,255,.2),#fff);transform-origin:left center;animation:vc-busy 1.1s var(--vc-ease) infinite}

/* ---------- tertiary .vc-btn-text */
.vc-btn-text{position:relative;display:inline-flex;align-items:center;gap:8px;padding:6px 0;border:0;background:none;cursor:pointer;${CAPS};font-size:11px;letter-spacing:.18em;color:var(--vc-paper-dim);--vc-tr:color var(--vc-t-fast) linear}
.vc-btn-text::before{content:"";flex:none;width:5px;height:5px;background:var(--vc-coral);rotate:45deg;scale:.7;opacity:.7;${T("rotate", "scale", "opacity")}}
.vc-btn-text:hover::before{rotate:225deg;scale:1.2;opacity:1}
.vc-btn-text::after{content:"";position:absolute;left:0;right:0;bottom:2px;height:1px;background:var(--vc-coral);transform:scaleX(0);transform-origin:left center;${T("transform")}}
.vc-btn-text:hover{color:var(--vc-paper)}
.vc-btn-text:hover::after{transform:none}
.vc-btn-text:hover .vc-chev{translate:4px 0}
.vc-btn-text:focus-visible{color:var(--vc-paper)}
.vc-btn-text:focus-visible::after{transform:none;background:var(--vc-gold)}
.vc-btn-text.vc-in{${IN("vc-from-left", 360)}}

/* ---------- danger */
.vc-btn-danger{--vc-edge:rgba(255,70,85,.6);--vc-wipe:var(--vc-coral);--vc-wipe-edge:#fff;--vc-bk:#fff;--vc-bk-h:#fff;--vc-wipe-x:repeating-linear-gradient(-55deg,rgba(255,255,255,.14) 0 3px,transparent 3px 9px);color:var(--vc-coral);background:var(--vc-ne),repeating-linear-gradient(-55deg,rgba(255,70,85,.22) 0 2px,transparent 2px 6px) 100% 0/30% 100% no-repeat,rgba(255,70,85,.06)}
.vc-btn-danger:hover{color:#fff}
.vc-btn-danger:active{color:var(--vc-coral)}

/* ---------- paper (EQUIP): paper block, inner hairline frame that tightens on hover; .is-on = equipped (outline only) */
.vc-btn-paper{--vc-n:0px;--vc-wipe:#fff;--vc-bk:var(--vc-coral);color:var(--vc-navy);background:${LINE("0 100%", "100% 3px").replace("var(--vc-edge)", "var(--vc-coral)")},var(--vc-paper)}
.vc-btn-paper::after{inset:4px;opacity:1;scale:1;background:none;box-shadow:inset 0 0 0 1px rgba(15,25,35,.45)}
.vc-btn-paper:hover::after{scale:.97 .84}
.vc-btn-paper:focus-visible::after{box-shadow:inset 0 0 0 1px var(--vc-gold)}
.vc-btn-paper.is-on{color:var(--vc-paper-dim);background:var(--vc-ne)}
.vc-btn-paper.is-on::after{box-shadow:none}
.vc-btn-paper:is([disabled],[aria-disabled=true]){color:var(--vc-paper)}

/* ---------- icon button */
.vc-icon-btn{--vc-edge:var(--vc-line-2);position:relative;display:inline-grid;place-items:center;width:30px;height:30px;padding:0;border:0;background:${BRACKETS(4)};color:var(--vc-paper-dim);cursor:pointer;--vc-tr:color var(--vc-t-fast) linear}
.vc-icon-btn::before{content:"";position:absolute;inset:5px;box-shadow:inset 0 0 0 1px var(--vc-line-2);transform:rotate(45deg) scale(.7);opacity:0;${T("transform", "opacity")}}
.vc-icon-btn>*{${T("rotate", "scale")}}
.vc-icon-btn:hover{color:var(--vc-paper);--vc-edge:transparent}
.vc-icon-btn:hover::before{transform:rotate(45deg);opacity:1}
.vc-icon-btn:hover>*{rotate:90deg}
.vc-icon-btn:active>*{scale:.85}
.vc-icon-btn:focus-visible::before{opacity:1;transform:rotate(45deg);box-shadow:inset 0 0 0 1px var(--vc-gold)}
.vc-icon-btn.vc-in{${IN("vc-pop", 380)}}

/* ---------- tabs */
.vc-tabs{display:flex;gap:4px;box-shadow:inset 0 -1px 0 var(--vc-line)}
.vc-tab{position:relative;padding:10px 14px 12px;border:0;background:none;cursor:pointer;${CAPS};font-weight:600;letter-spacing:.16em;color:var(--vc-paper-faint);--vc-tr:color var(--vc-t-fast) linear}
.vc-tab::before{content:"";position:absolute;inset:0 6px;background:linear-gradient(0deg,rgba(255,70,85,.2),transparent 75%);transform:scaleY(0);transform-origin:bottom;${T("transform")}}
.vc-tab>small{margin-right:7px;font:900 11px/1 var(--vc-display);letter-spacing:.06em;color:var(--vc-paper-faint)}
.vc-tab:hover::before{transform:scaleY(.4)}
.vc-tab:is([aria-selected=true],.is-on)::before{transform:none}
.vc-tab:is([aria-selected=true],.is-on)>small{color:var(--vc-coral)}
.vc-tab::after{content:"";position:absolute;left:14px;right:14px;bottom:0;height:2px;background:var(--vc-coral);transform:scaleX(0);opacity:0;${T("transform", "opacity")}}
.vc-tab:hover{color:var(--vc-paper)}
.vc-tab:hover::after{transform:scaleX(.3);opacity:.6}
.vc-tab:is([aria-selected=true],.is-on){color:#fff}
.vc-tab:is([aria-selected=true],.is-on)::after{transform:none;opacity:1}
.vc-tab:focus-visible{color:#fff;box-shadow:inset 0 0 0 1px var(--vc-line-2)}
.vc-tab.vc-in{${IN("vc-drop", 360)}}

/* ---------- segmented */
.vc-seg{--vc-edge:var(--vc-line-2);position:relative;display:inline-flex;padding:0;background:var(--vc-ne)}
.vc-seg>button{position:relative;isolation:isolate;min-height:30px;padding:0 14px;border:0;background:none;cursor:pointer;${CAPS};font-size:11px;font-weight:600;color:var(--vc-paper-dim);clip-path:${NOTCH};--vc-tr:color var(--vc-t-fast) linear}
.vc-seg>button::before{content:"";position:absolute;inset:3px;z-index:-1;background:var(--vc-paper);clip-path:${NOTCH};transform:scaleX(0);opacity:0;${T("transform", "opacity")}}
.vc-seg>button+button{box-shadow:inset 1px 0 0 var(--vc-line)}
.vc-seg>button::after{content:"";position:absolute;left:30%;right:30%;bottom:0;height:2px;background:var(--vc-coral);transform:scaleX(0);${T("transform")}}
.vc-seg>button:is([aria-pressed=true],[aria-selected=true],.is-on)::after{transform:none}
.vc-seg>button:hover{color:var(--vc-paper)}
.vc-seg>button:hover::before{transform:scaleX(.9);opacity:.08}
.vc-seg>button:is([aria-pressed=true],[aria-selected=true],.is-on){color:var(--vc-navy)}
.vc-seg>button:is([aria-pressed=true],[aria-selected=true],.is-on)::before{transform:none;opacity:1}
.vc-seg>button:focus-visible{box-shadow:inset 0 -2px 0 var(--vc-gold)}
.vc-seg.vc-in{${IN("vc-notch-in", 460)}}

/* ---------- toggle (role=switch aria-checked) */
.vc-toggle{--vc-n:5px;--vc-edge:var(--vc-line-2);position:relative;flex:none;width:44px;height:22px;padding:0;border:0;cursor:pointer;clip-path:${NOTCH};background:var(--vc-ne),repeating-linear-gradient(90deg,var(--vc-line-2) 0 1px,transparent 1px 4px) right 8px center/9px 8px no-repeat,rgba(10,18,25,.7);--vc-tr:background-color var(--vc-t-fast) linear}
.vc-toggle::before{content:"";position:absolute;inset:0;background:repeating-linear-gradient(-55deg,rgba(255,255,255,.2) 0 2px,transparent 2px 6px) 4px 50%/14px 100% no-repeat,var(--vc-coral);transform:scaleX(0);transform-origin:left center;${T("transform")}}
.vc-toggle::after{content:"";position:absolute;top:5px;left:5px;width:12px;height:12px;background:var(--vc-paper-faint);rotate:45deg;scale:.8;transition:translate var(--vc-t) var(--vc-ease-snap),rotate var(--vc-t) var(--vc-ease),scale var(--vc-t) var(--vc-ease),background-color var(--vc-t-fast) linear}
.vc-toggle:hover::after{background:var(--vc-paper)}
.vc-toggle:is([aria-checked=true],[aria-pressed=true],.is-on)::before{transform:none}
.vc-toggle:is([aria-checked=true],[aria-pressed=true],.is-on)::after{translate:22px 0;rotate:0deg;scale:1;background:#fff}
.vc-toggle:active::after{scale:.7}
.vc-toggle:focus-visible{--vc-edge:var(--vc-gold)}
.vc-toggle.vc-in{${IN("vc-notch-in", 360)}}

/* ---------- slot */
.vc-slot{--vc-chev:34px;--vc-chev-in:calc(var(--vc-chev) - 4px);--vc-edge:rgba(236,232,225,.16);position:relative;display:block;min-height:180px;
 padding:16px 16px calc(var(--vc-chev) + 14px);color:var(--vc-paper);text-align:left;cursor:pointer;border:0;font:inherit;
 background:linear-gradient(var(--vc-slot-dash,var(--vc-coral)) 0 0) 16px 0/22px 3px no-repeat,linear-gradient(180deg,rgba(236,232,225,.05),transparent 40%),linear-gradient(90deg,#121d28,#0d161f);clip-path:${CHEVRON};
 --vc-tr:translate var(--vc-t) var(--vc-ease),scale var(--vc-t) var(--vc-ease)}
.vc-slot::before{content:"";position:absolute;inset:5px 5px 7px;pointer-events:none;background:${SLOT_EDGE};transition:opacity var(--vc-t) var(--vc-ease)}
.vc-slot::after{content:"";position:absolute;left:0;right:0;bottom:0;height:var(--vc-chev);pointer-events:none;opacity:0;
 background:linear-gradient(to top right,transparent calc(50% + 5px),var(--vc-gold) 0 calc(50% + 8px),transparent 0) 0 100%/50.5% 100% no-repeat,
 linear-gradient(to bottom right,transparent calc(50% - 8px),var(--vc-gold) 0 calc(50% - 5px),transparent 0) 100% 100%/50.5% 100% no-repeat;scale:0 1;transition:opacity var(--vc-t) var(--vc-ease),scale 480ms var(--vc-ease-snap)}
.vc-slot>.vc-ix{position:absolute;top:12px;right:14px}
.vc-slot:empty::after{left:calc(50% - 15px);top:calc(50% - var(--vc-chev) / 2 - 15px);bottom:auto;width:30px;height:30px;opacity:.75;scale:none;background:${TARGET};${T("rotate", "opacity")}}
.vc-slot:hover{translate:0 -6px;--vc-edge:rgba(236,232,225,.36)}
.vc-slot:is(:hover,:focus-visible)::after{opacity:.85;scale:1}
.vc-slot:empty:hover::after{opacity:1;rotate:90deg}
.vc-slot:active{scale:.975;translate:0 -2px}
.vc-slot:is([aria-selected=true],[aria-pressed=true],.is-on){--vc-edge:var(--vc-gold);scale:1.04;z-index:1;background:linear-gradient(var(--vc-gold) 0 0) 16px 0/22px 3px no-repeat,linear-gradient(180deg,rgba(200,170,110,.16),transparent 45%),linear-gradient(90deg,#16222e,#101b25)}
.vc-slot:is([aria-selected=true],[aria-pressed=true],.is-on)::after{opacity:1;scale:1}
.vc-slot:focus-visible{--vc-edge:var(--vc-paper)}
.vc-slot:is([disabled],[aria-disabled=true]){background:${HATCH},linear-gradient(90deg,#121d28,#0d161f)}
.vc-slot.vc-in{${IN("vc-slot-drop", 620, 0, "var(--vc-ease-snap)")}}
.vc-slot.vc-in::before{${IN("vc-fade", 360, 420, "linear")}}
.vc-slot.vc-in:empty::after{${IN("vc-pop", 360, 560)}}
.vc-slot.vc-in:is([aria-selected=true],[aria-pressed=true],.is-on){${IN("vc-ready", 640, 260)}}
.vc-slot:is([aria-selected=true],[aria-pressed=true],.is-on).vc-in::after{${IN("vc-rise", 360, 760)}}

/* ---------- card (flat panel) */
.vc-card{position:relative;padding:12px 14px;background:linear-gradient(var(--vc-coral) 0 0) 100% 0/12px 2px no-repeat,linear-gradient(var(--vc-coral) 0 0) 100% 0/2px 12px no-repeat,repeating-linear-gradient(90deg,var(--vc-line-2) 0 1px,transparent 1px 6px) 14px 100%/60px 4px no-repeat,var(--vc-navy-2);clip-path:var(--vc-chamfer);box-shadow:inset 0 0 0 1px var(--vc-line);transition:background-color var(--vc-t) var(--vc-ease),translate var(--vc-t) var(--vc-ease)}
.vc-card:hover{background-color:var(--vc-navy-3)}
.vc-card-accent{box-shadow:inset 3px 0 0 var(--vc-coral),inset 0 0 0 1px var(--vc-line)}
.vc-card.vc-in{${IN("vc-wipe-down", 460, 0, "var(--vc-ease-snap)")}}
.vc-brackets{position:relative}
.vc-brackets::before,.vc-brackets::after{content:"";position:absolute;width:10px;height:10px;pointer-events:none;border-color:var(--vc-gold);border-style:solid;opacity:.9;transition:transform var(--vc-t) var(--vc-ease)}
.vc-brackets::before{top:0;left:0;border-width:1px 0 0 1px}
.vc-brackets::after{right:0;bottom:0;border-width:0 1px 1px 0}
.vc-brackets:hover::before{transform:translate(-2px,-2px)}
.vc-brackets:hover::after{transform:translate(2px,2px)}

/* ---------- chips and badges */
.vc-chip{display:inline-flex;align-items:center;gap:6px;height:20px;padding:0 10px;font:600 10px/1 var(--vc-font-cond);letter-spacing:.16em;text-transform:uppercase;color:var(--vc-paper-dim);background:rgba(236,232,225,.07);clip-path:var(--vc-slant)}
.vc-chip::before{content:"";width:4px;height:4px;flex:none;background:currentColor;opacity:.75}
.vc-ix{font:900 13px/1 var(--vc-display);letter-spacing:.06em;color:var(--vc-coral);font-variant-numeric:tabular-nums}
:is(.vc-btn,.vc-cta)>.vc-ix{order:-1;font-size:.95em;opacity:.85}
.vc-chip-coral{color:#fff;background:var(--vc-coral)}
.vc-chip-teal{color:var(--vc-navy);background:var(--vc-teal)}
.vc-chip-gold{color:var(--vc-navy);background:var(--vc-gold)}
.vc-chip-line{--vc-edge:var(--vc-line-2);clip-path:none;background:${LINE("0 0", "100% 1px")},${LINE("0 100%", "100% 1px")}}
.vc-chip.vc-in{${IN("vc-flash", 420)}}
.vc-badge{display:inline-grid;place-items:center;min-width:22px;height:16px;padding:0 6px;color:#fff;background:var(--vc-coral);font:600 10px/1 var(--vc-font-cond);font-variant-numeric:tabular-nums;clip-path:polygon(5px 0,calc(100% - 5px) 0,100% 50%,calc(100% - 5px) 100%,5px 100%,0 50%)}
.vc-badge[hidden],.vc-chip[hidden]{display:none}
.vc-badge.vc-in{${IN("vc-flash", 380)}}
.vc-dot{display:inline-block;width:8px;height:8px;transform:rotate(45deg);background:var(--vc-paper-faint)}
.vc-dot[data-health=ok]{background:var(--vc-teal)}
.vc-dot[data-health=degraded]{background:var(--vc-amber)}
.vc-dot[data-health=down]{background:var(--vc-coral);animation:vc-pulse 1.6s ease-in-out infinite}
.vc-rule{height:1px;border:0;margin:12px 0;background:linear-gradient(90deg,var(--vc-line-2),var(--vc-line) 60%,transparent)}
.vc-ticks{height:6px;background:repeating-linear-gradient(90deg,var(--vc-line-2) 0 1px,transparent 1px 8px)}
.vc-stripes{background:repeating-linear-gradient(-45deg,var(--vc-gold) 0 3px,transparent 3px 9px);opacity:.85}
.vc-scroll{overflow:auto;scrollbar-width:thin;scrollbar-color:var(--vc-line-2) transparent}
.vc-scroll::-webkit-scrollbar{width:6px;height:6px}
.vc-scroll::-webkit-scrollbar-thumb{background:var(--vc-line-2)}
.vc-kbd{display:inline-block;min-width:18px;padding:2px 5px;font:600 10px/1 var(--vc-font-cond);text-align:center;color:var(--vc-paper);box-shadow:inset 0 0 0 1px var(--vc-line-2)}

/* ---------- host guard */
${HOST}{transition:var(--vc-tr,none)}
${HOST}:focus-visible{outline:none!important}
${HOST}:active{transform:none}

/* ---------- motion levels */
html[data-vc-motion=reduced] :is(.vc-in,.vc-in>*),html[data-vc-motion=reduced] .vc-in::before,html[data-vc-motion=reduced] .vc-in::after{animation-name:vc-fade!important;animation-duration:var(--vc-t-fast)!important;animation-delay:0ms!important}
html[data-vc-motion=off] :is(.vc-in,.vc-in>*),html[data-vc-motion=off] .vc-in::before,html[data-vc-motion=off] .vc-in::after{animation:none!important}
html[data-vc-motion=off] :is(${FAMILY}),html[data-vc-motion=off] :is(${FAMILY})::before,html[data-vc-motion=off] :is(${FAMILY})::after{transition:none!important}
html:is([data-vc-motion=reduced],[data-vc-motion=off]) :is(.vc-cta,.vc-btn-primary)>:first-child::before,html:is([data-vc-motion=reduced],[data-vc-motion=off]) :is(.vc-cta,.vc-btn-primary)>:first-child::after{animation:none!important}
html[data-vc-motion=reduced] :is(${MOVERS})::before,html[data-vc-motion=reduced] :is(${MOVERS})::after{transition-duration:1ms!important}
@media (prefers-reduced-motion:reduce){:is(.vc-in,.vc-in>*),.vc-in::before,.vc-in::after,:is(.vc-cta,.vc-btn-primary)>:first-child::before,:is(.vc-cta,.vc-btn-primary)>:first-child::after{animation:none!important}
 :is(${MOVERS})::before,:is(${MOVERS})::after{transition-duration:1ms!important}}
`;

/** Longest control entry (slot drop + ready + its gold bands), for callers that gate entries on a timer. */
export const ENTRY_MS = 1200;
