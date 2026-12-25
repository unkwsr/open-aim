// The part of the decoration layer the in-page adapter does not draw (grounds, shards, frames, stripes, glints, panel
// and stat blocks, levels, the .vc-p-* choreography parts): the viewer, the showcase and the native fork UI get it
// through THEME_FULL_CSS. Its own module, so the page bundle only carries DECOR_PAGE_CSS. Vocabulary: see decor.ts.
import { DECOR_EXTRA_MOTION_CSS, DECOR_PAGE_MOTION_CSS } from "./motion.js";
import { DECOR_PAGE_CSS, G, SPACED } from "./decor.js";

/** Entry for a part: keyframe, duration, offset var, easing. */
const PART = (k: string, ms: number, off: string, ease = "var(--vc-ease)") =>
  `animation:${k} ${ms}ms ${ease} calc(var(--vc-at,0ms) + var(${off},0ms)) backwards`;
/** Champions corner brackets: a long arm, a short arm and a small hook, in all four corners. A background value. */
const CORNERS = (c: string, a: string, b: string) => [
  G(c, "0 0", `${a} 1px`), G(c, "0 0", `1px ${b}`), G(c, "100% 0", `${a} 1px`), G(c, "100% 0", `1px ${b}`),
  G(c, "0 100%", `${a} 1px`), G(c, "0 100%", `1px ${b}`), G(c, "100% 100%", `${a} 1px`), G(c, "100% 100%", `1px ${b}`),
].join(",");

export const DECOR_EXTRA_CSS = DECOR_EXTRA_MOTION_CSS + `
.vc-root{--vc-o-fill:120ms;--vc-o-stripes:200ms;--vc-o-label:280ms;--vc-o-flash:420ms;--vc-o-glint:520ms}

/* ---------- grounds */
.vc-bg-client{background:radial-gradient(120% 90% at 62% 38%,#26334a 0,#1a2433 38%,#131a26 70%,#0d121b 100%);color:var(--vc-paper)}
.vc-bg-night{background:radial-gradient(100% 80% at 50% 45%,#182034 0,var(--vc-night) 60%,#0a0d16 100%);color:var(--vc-paper)}
.vc-bg-key{background:radial-gradient(circle,rgba(15,25,35,.16) 1px,transparent 1.5px) 0 0/28px 28px,var(--vc-paper);color:var(--vc-navy)}
.vc-bg-champ{background:radial-gradient(90% 80% at 50% 50%,#2e2b28 0,var(--vc-charcoal) 45%,var(--vc-charcoal-d) 100%);color:#f1f1f1}

/* ---------- type */
.vc-display-700{font-weight:700}
.vc-blackletter{margin:0;font:400 var(--vc-fs,64px)/.95 var(--vc-accent);letter-spacing:.01em}
.vc-kicker{${SPACED};font-size:11px;letter-spacing:.34em;color:var(--vc-gold)}
.vc-vword{writing-mode:vertical-rl;margin:0;font:900 var(--vc-fs,120px)/.8 var(--vc-display);text-transform:uppercase;letter-spacing:-.01em}

/* ---------- shards: coral angular shapes of the key art */
.vc-shard{display:block;background:var(--vc-shard-c,var(--vc-coral));clip-path:polygon(0 0,100% 0,78% 100%,22% 100%)}
.vc-shard-crest{clip-path:polygon(0 0,40% 0,50% 14%,60% 0,100% 0,100% 30%,78% 62%,62% 62%,50% 100%,38% 62%,22% 62%,0 30%)}
.vc-shard-bar{clip-path:polygon(18% 0,100% 0,82% 100%,0 100%)}
.vc-shard-tri{clip-path:polygon(0 0,100% 0,50% 100%)}
.vc-shard-up{clip-path:polygon(50% 0,100% 100%,0 100%)}
.vc-shard-step{clip-path:polygon(0 0,70% 0,70% 30%,100% 30%,100% 100%,30% 100%,30% 70%,0 70%)}
.vc-shard-notch{clip-path:polygon(0 0,100% 0,100% 70%,70% 100%,0 100%,0 35%,12% 35%,12% 18%,0 18%)}
.vc-shard.vc-in{${PART("vc-settle", 520, "--vc-o-0")}}

/* ---------- rulers, dashes, dots */
.vc-ruler-v{width:10px;height:auto;background:repeating-linear-gradient(180deg,currentColor 0 1px,transparent 1px 50px) 0 0/10px 100% no-repeat,repeating-linear-gradient(180deg,currentColor 0 1px,transparent 1px 10px) 100% 0/5px 100% no-repeat}
.vc-dash{display:inline-block;width:14px;height:2px;background:var(--vc-coral)}
.vc-dots{background:radial-gradient(circle,currentColor 1.2px,transparent 1.6px) 0 0/14px 14px;color:var(--vc-line-2)}
.vc-ruler.vc-in,.vc-ruler-v.vc-in{${PART("vc-draw", 700, "--vc-o-0", "var(--vc-ease-snap)")}}

/* ---------- frames: gold corner brackets (Champions), hairline double frame, notched side bar */
.vc-corners{position:relative}
.vc-corners::before{content:"";position:absolute;inset:var(--vc-corner-inset,0);pointer-events:none;background:${CORNERS("var(--vc-corner-c,var(--vc-gold))", "var(--vc-corner-a,46px)", "var(--vc-corner-b,18px)")}}
.vc-corners.vc-in::before{${PART("vc-scale", 520, "--vc-o-0")}}
.vc-frame2{position:relative;box-shadow:inset 0 0 0 1px var(--vc-frame-c,var(--vc-line-2))}
.vc-frame2::after{content:"";position:absolute;inset:4px;pointer-events:none;box-shadow:inset 0 0 0 1px var(--vc-frame-c2,var(--vc-line))}
.vc-frame2.vc-in::after{${PART("vc-draw", 520, "--vc-o-fill", "var(--vc-ease-snap)")}}
.vc-sidebar{background:var(--vc-navy);clip-path:polygon(0 0,100% 0,100% 9%,84% 13%,84% 31%,100% 35%,100% 65%,84% 69%,84% 87%,100% 91%,100% 100%,0 100%)}
.vc-sidebar-r{clip-path:polygon(0 0,100% 0,100% 100%,0 100%,0 91%,16% 87%,16% 69%,0 65%,0 35%,16% 31%,16% 13%,0 9%)}

/* ---------- stripes: client corner stripes (two gold diagonal bands) and warning blocks */
.vc-stripe-block{background:linear-gradient(135deg,transparent calc(50% - 7px),var(--vc-stripe-c,var(--vc-gold)) 0 calc(50% - 3px),transparent 0 calc(50% + 3px),var(--vc-stripe-c,var(--vc-gold)) 0 calc(50% + 7px),transparent 0)}
.vc-stripe-block.vc-in{${PART("vc-stripe-in", 640, "--vc-o-stripes")}}
.vc-hatch{background:repeating-linear-gradient(-50deg,var(--vc-hatch-c,var(--vc-coral)) 0 4px,transparent 4px 10px)}

/* ---------- glint: one light sweep (entry and hover), and a static scanline wash */
.vc-glint{position:relative;overflow:hidden}
.vc-glint::after{content:"";position:absolute;top:0;bottom:0;left:0;width:40%;pointer-events:none;opacity:0;background:linear-gradient(90deg,transparent,rgba(255,255,255,.28),transparent);transform:translate3d(-130%,0,0) skewX(-20deg)}
.vc-glint.vc-in::after{opacity:1;animation:vc-glint 900ms var(--vc-ease) calc(var(--vc-at,0ms) + var(--vc-o-glint)) both}
.vc-glint:hover::after{opacity:1;animation:vc-glint 800ms var(--vc-ease) both}
.vc-scan{background-image:repeating-linear-gradient(180deg,rgba(255,255,255,.035) 0 1px,transparent 1px 3px)}

/* ---------- mark: an original coral emblem, two shards locking into an aim caret (apex up, slit down the middle) */
.vc-mark{position:relative;display:inline-block;width:var(--vc-mark,64px);aspect-ratio:1}
.vc-mark::before,.vc-mark::after{content:"";position:absolute;inset:0;background:var(--vc-coral)}
.vc-mark::before{clip-path:polygon(46% 2%,46% 46%,28% 98%,0 98%,0 84%)}
.vc-mark::after{clip-path:polygon(54% 2%,100% 84%,100% 98%,72% 98%,54% 46%)}
.vc-mark.vc-in::before{${PART("vc-shard-l", 420, "--vc-o-0", "var(--vc-ease-drop)")}}
.vc-mark.vc-in::after{${PART("vc-shard-r", 420, "--vc-o-0", "var(--vc-ease-drop)")}}
.vc-mark.vc-in{${PART("vc-lock", 700, "--vc-o-fill")}}

/* ---------- traces (straight), hex entry, panel ground */
.vc-trace-v{background:${G("var(--vc-trace-c)", "50% 0", "var(--vc-tw) 100%")};width:12px}
.vc-trace-v::after{left:calc(50% - 4px);bottom:-6px}
.vc-trace-v.vc-bar::after{left:calc(50% - 6px);bottom:-3px}
.vc-trace-h{background:${G("var(--vc-trace-c)", "0 50%", "100% var(--vc-tw)")};height:12px}
.vc-trace-h::after{top:calc(50% - 4px);right:-6px}
.vc-trace.vc-in{${PART("vc-wipe-down", 620, "--vc-o-0", "var(--vc-ease-snap)")}}
.vc-trace-h.vc-in{${PART("vc-draw", 620, "--vc-o-0", "var(--vc-ease-snap)")}}
.vc-trace.vc-in::after{${PART("vc-pop", 300, "--vc-o-label")}}
.vc-hex.vc-in{${PART("vc-flash", 420, "--vc-o-flash")}}
.vc-panel{--vc-cut:14px;position:relative;display:flex;flex-direction:column;background:linear-gradient(180deg,rgba(22,34,46,.96),rgba(13,20,28,.96));clip-path:var(--vc-chamfer);box-shadow:inset 0 0 0 1px var(--vc-line)}
.vc-panel.vc-in{${PART("vc-wipe-down", 520, "--vc-o-0", "var(--vc-ease-snap)")}}

/* ---------- panel: header with index + title + ruler, notched corners, frame */
.vc-panel-head{position:relative;display:flex;align-items:flex-end;gap:12px;padding:14px 18px 12px;box-shadow:inset 0 -1px 0 var(--vc-line)}
.vc-panel-head>.vc-idx{font:900 13px/1 var(--vc-display);letter-spacing:.08em;color:var(--vc-coral)}
.vc-panel-head>.vc-title{font-size:26px}
.vc-panel-head::after{content:"";position:absolute;left:18px;right:18px;bottom:-1px;height:2px;background:var(--vc-coral);transform-origin:left center;transform:scaleX(.18)}
.vc-panel-body{padding:14px 18px}
.vc-panel.vc-in .vc-panel-head::after{${PART("vc-grow-x", 520, "--vc-o-label")}}

/* ---------- stat block: big display number, unit, label, meter */
.vc-stat{display:grid;gap:6px;min-width:0}
.vc-stat-num{font:900 var(--vc-fs,48px)/.82 var(--vc-display);font-variant-numeric:tabular-nums;color:var(--vc-paper)}
.vc-stat-num>small{margin-left:3px;font:700 .42em/1 var(--vc-display);color:var(--vc-paper-dim)}
.vc-stat-label{font:600 10px/1.2 var(--vc-font-cond);letter-spacing:.24em;text-transform:uppercase;color:var(--vc-paper-dim)}
.vc-stat-delta{font:600 11px/1 var(--vc-font-cond);letter-spacing:.08em}
.vc-stat-delta.is-up{color:var(--vc-teal)}
.vc-stat-delta.is-down{color:var(--vc-coral)}
.vc-meter{position:relative;height:4px;background:rgba(236,232,225,.1);clip-path:polygon(0 0,100% 0,calc(100% - 4px) 100%,0 100%)}
.vc-meter>i{position:absolute;inset:0 auto 0 0;width:var(--vc-v,50%);background:var(--vc-meter-c,var(--vc-coral));transform-origin:left center}
.vc-stat.vc-in .vc-stat-num{${PART("vc-rise", 460, "--vc-o-0")}}
.vc-stat.vc-in .vc-meter>i{${PART("vc-grow-x", 700, "--vc-o-fill", "var(--vc-ease-snap)")}}
.vc-stat.vc-in .vc-stat-label{${PART("vc-fade", 300, "--vc-o-label", "linear")}}

/* ---------- levels (diamonds on a line) and variant swatches (Collection detail) */
.vc-levels{display:flex;align-items:center;gap:22px;background:${G("rgba(236,232,225,.22)", "0 50%", "100% 1px")}}
.vc-levels>button{width:20px;height:20px;padding:0;border:0;cursor:pointer;rotate:45deg;background:#3c495a;box-shadow:inset 0 0 0 2px #3c495a;transition:background-color var(--vc-t-fast) linear,scale var(--vc-t) var(--vc-ease)}
.vc-levels>button:hover{scale:1.15}
.vc-levels>button.is-on{background:rgba(61,213,176,.25);box-shadow:inset 0 0 0 2px var(--vc-teal)}
.vc-levels>button[aria-pressed=true]{background:var(--vc-teal);box-shadow:inset 0 0 0 2px var(--vc-teal),0 0 0 3px rgba(61,213,176,.25)}
.vc-swatches{display:flex;gap:8px}
.vc-swatch{position:relative;width:38px;height:38px;padding:3px;border:0;cursor:pointer;background:transparent;box-shadow:inset 0 0 0 1px var(--vc-line-2);transition:box-shadow var(--vc-t-fast) linear,translate var(--vc-t) var(--vc-ease)}
.vc-swatch>i{display:block;width:100%;height:100%;background:var(--vc-sw,var(--vc-coral))}
.vc-swatch:hover{translate:0 -2px}
.vc-swatch[aria-pressed=true]{box-shadow:inset 0 0 0 2px var(--vc-paper)}
.vc-levels.vc-in>button{${PART("vc-pop", 360, "--vc-o-label")}}
.vc-swatches.vc-in>.vc-swatch{${PART("vc-rise", 360, "--vc-o-label")}}

/* ---------- parts (multi-part choreography inside any .vc-in) */
.vc-in .vc-p-frame{${PART("vc-draw", 460, "--vc-o-0", "var(--vc-ease-snap)")}}
.vc-in .vc-p-fill{${PART("vc-wipe-down", 460, "--vc-o-fill", "var(--vc-ease-snap)")}}
.vc-in .vc-p-stripes{${PART("vc-stripe-in", 560, "--vc-o-stripes")}}
.vc-in .vc-p-label{${PART("vc-rise", 420, "--vc-o-label")}}
.vc-in .vc-p-flash{${PART("vc-blink", 360, "--vc-o-flash", "steps(1,end)")}}
.vc-in .vc-p-lock{${PART("vc-lock", 620, "--vc-o-flash")}}
.vc-in .vc-p-grow{transform-origin:left center;${PART("vc-grow-x", 560, "--vc-o-fill", "var(--vc-ease-snap)")}}
.vc-in .vc-p-glint{position:relative;overflow:hidden}
.vc-in .vc-p-glint::after{content:"";position:absolute;top:0;bottom:0;left:0;width:40%;pointer-events:none;background:linear-gradient(90deg,transparent,rgba(255,255,255,.3),transparent);transform:translate3d(-130%,0,0) skewX(-20deg);animation:vc-glint 900ms var(--vc-ease) calc(var(--vc-at,0ms) + var(--vc-o-glint)) both}

/* ---------- motion levels */
html[data-vc-motion=reduced] :is(.vc-in .vc-p-frame,.vc-in .vc-p-fill,.vc-in .vc-p-stripes,.vc-in .vc-p-label,.vc-in .vc-p-flash,.vc-in .vc-p-lock,.vc-in .vc-p-grow,.vc-stat.vc-in *,.vc-levels.vc-in>*,.vc-swatches.vc-in>*),html[data-vc-motion=reduced] .vc-in::before,html[data-vc-motion=reduced] .vc-in::after{animation-name:vc-fade!important;animation-duration:var(--vc-t-fast)!important;animation-delay:0ms!important}
html[data-vc-motion=off] :is(.vc-in .vc-p-frame,.vc-in .vc-p-fill,.vc-in .vc-p-stripes,.vc-in .vc-p-label,.vc-in .vc-p-flash,.vc-in .vc-p-lock,.vc-in .vc-p-grow,.vc-stat.vc-in *,.vc-levels.vc-in>*,.vc-swatches.vc-in>*),html[data-vc-motion=off] .vc-in::before,html[data-vc-motion=off] .vc-in::after,html[data-vc-motion=off] .vc-in .vc-p-glint::after,html[data-vc-motion=off] .vc-glint::after{animation:none!important}
@media (prefers-reduced-motion:reduce){:is(.vc-in .vc-p-frame,.vc-in .vc-p-fill,.vc-in .vc-p-stripes,.vc-in .vc-p-label,.vc-in .vc-p-flash,.vc-in .vc-p-lock,.vc-in .vc-p-grow,.vc-stat.vc-in *,.vc-levels.vc-in>*,.vc-swatches.vc-in>*),.vc-in::before,.vc-in::after,.vc-in .vc-p-glint::after,.vc-glint::after{animation:none!important}}
`;

/** The whole decoration layer. */
export const DECOR_CSS = DECOR_PAGE_CSS + DECOR_EXTRA_CSS;
/** Every decor keyframe. */
export const DECOR_MOTION_CSS = DECOR_PAGE_MOTION_CSS + DECOR_EXTRA_MOTION_CSS;
