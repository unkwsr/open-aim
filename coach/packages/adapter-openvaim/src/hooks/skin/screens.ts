// Every non-lobby screen: Target / Community Workshop, Training history, Settings, playlists, dialogs, toasts,
// startup + drill loading cover, results, release-updates / VALORANT-import panels, leaderboards. Owner: skin-screens.
//
// Look (VALORANT client, refs 01/03/04): navy surfaces, paper type, coral only for the primary action and the current
// item, gold hairlines + corner brackets, chamfered panels and buttons, spaced-caps small labels, condensed big numbers.
// The in-round HUD (crosshair, kill feed, timers, frame meter) is deliberately not touched.
//
// Motion: one-shot entries, transform / opacity / clip-path only (keyframes use the individual `translate` / `scale`
// properties, which openVaim's `transform:none !important` button rules leave alone). Full only with
// html[data-vc-motion=full] and no OS reduce-motion; "reduced" gets one short fade; "off" gets nothing.
// Nothing animates under body.al-training-active, except two surfaces that only exist while the pointer is free:
// the drill loading cover and the round results (short, compositor-only, one-shot).
//
// Screens drawn with innerHTML on every state change (Target Workshop list and tune page, playlists) would replay
// their stagger on each click. A persistent ancestor runs a 1.8 s "entry window" (vc-sc-gate sets --vc-sc-on:1, then 0)
// and the children only get their keyframes inside @container style(--vc-sc-on:1), so only the first draw animates.
// (The history board marks its first draw itself with .hx.is-entering.)
import { S, cta, secondary, segmented, DISPLAY, NUM as BIGNUM, LABEL, BOX, RULER, EDGE } from "./base.js";

/** Full motion, never during a round. */
const A = "html[data-vc-skin][data-vc-motion=full]:not(#vc):not(#es) body:not(.al-training-active)";
/** Full motion on the two post-round / pre-round covers (pointer is free there; see header). */
const AP = "html[data-vc-skin][data-vc-motion=full]:not(#vc):not(#es) body";
/** Reduced motion: one short fade. */
const AR = "html[data-vc-skin][data-vc-motion=reduced]:not(#vc):not(#es) body";

const E = "var(--vc-ease)";
const an = (name: string, ms: number, delay = 0, ease = E) => `animation:${name} ${ms}ms ${ease} ${delay}ms both`;
/** Staggered by sibling position, capped so long lists don't trail; plain delay where sibling-index() is unknown. */
const seq = (name: string, ms: number, base: number, step: number, cap: number) =>
  `${an(name, ms, base)};animation-delay:calc(${base}ms + min(sibling-index() - 1,${cap}) * ${step}ms)`;
/** Rules that only apply inside an entry window (see header). */
const inWindow = (rules: string) => `@container style(--vc-sc-on:1){${A}{${rules}}}`;
const T = "transition";
const fast = (p: string) => `${p} var(--vc-t-fast) linear`;
const ease = (p: string) => `${p} var(--vc-t) var(--vc-ease)`;
/** Condensed spaced caps (v2 label type; `w` kept for call sites, the face has one weight). */
const CAPS = (px: number, em: number, _w = 600) => LABEL(px, em);
const CAPSI = CAPS;
/** Bottom-right cut corner, one custom property per size (declared once in SHARED). */
const CUTS = [8, 10, 12, 14, 16, 18] as const;
const CUT = (n: (typeof CUTS)[number]) => `var(--vc-sc-cut${n})`;
const CUT_VARS = CUTS.map((n) => `--vc-sc-cut${n}:polygon(0 0,100% 0,100% calc(100% - ${n}px),calc(100% - ${n}px) 100%,0 100%);`).join("");
/** Gold corner brackets (top-left + bottom-right) drawn with four background gradients: no extra elements. */
const BRACKETS = (s = 14) =>
  `var(--vc-sc-brk) 0 0/${s}px 1px no-repeat,var(--vc-sc-brk) 0 0/1px ${s}px no-repeat,`
  + `var(--vc-sc-brk) 100% 100%/${s}px 1px no-repeat,var(--vc-sc-brk) 100% 100%/1px ${s}px no-repeat`;
const NUM = BIGNUM;
const TITLE = `${DISPLAY};color:var(--vc-paper)!important`;

/* ------------------------------------------------------------------ shared pieces */
const SHARED = `
html[data-vc-skin][data-aim-local]:not(#vc){${CUT_VARS}--vc-sc-brk:linear-gradient(var(--vc-gold),var(--vc-gold))}
${S}{
/* primary = the kit's CTA bar, secondary = notched hairline (builders in base.ts write whole rules, so the nest closes) */
}
${cta(`:is(.gw-btn-primary,.gw-btn-live,.tw-btn:not(.is-ghost),.rov-btn.is-primary,.hx .hx-btn.is-go,.es-wl-btn.is-red,.es-tool button.es-tool-primary,.aim-update-panel .aim-update-primary,.aim-update-toast button:first-of-type,.valorant-import-button,.pw-gbtn.is-red,.es-lb-train,.al-result-overlay .al-primary-btn)`)}
${secondary(`:is(.gw-btn-ghost,.tw-btn.is-ghost,.rov-btn:not(.is-primary),.hx .hx-btn:not(.is-go),.pw-gbtn:not(.is-red),.es-wl-btn:not(.is-red),.pw-gh,.hx-more,.tw-sw-auto,.es-tool button:not(.es-tool-x,.es-tool-primary),.aim-update-panel button:not(.aim-update-primary,[data-close]),.aim-update-toast button:not(:first-of-type),.al-result-overlay .al-secondary-btn)`)}
${S}{
/* close buttons */
:is(.es-tool-x,.aim-update-panel [data-close],.tw-x,.pw-dr-x){background:transparent!important;color:var(--vc-paper-dim)!important;border:0!important;border-radius:0!important;
 box-shadow:inset 0 0 0 1px var(--vc-line-2)!important;clip-path:var(--vc-chamfer-sm);${T}:${fast("color")},${fast("background-color")},${ease("rotate")};
 &:hover{color:#fff!important;background:var(--vc-coral)!important;box-shadow:none!important;rotate:90deg}
}
/* empty states: one centered block, gold brackets, upright title */
:is(.rov-empty,.pw-empty,.tw-empty,.es-plx .empty){position:relative;
 :is(h2,b:first-child){${TITLE};font-size:28px!important}
 p{color:var(--vc-paper-dim)!important}
}
.pw-empty > b:first-child::before{content:"";display:block;width:34px;height:3px;margin:0 auto 18px;background:var(--vc-coral);clip-path:var(--vc-slant)}
}
/* page heads (key-art furniture): coral tab + gold hairline + tick ruler along the bottom rule, an indexed edge label
   top-right; each page sets its label text with --vc-sc-label */
${S}{:is(.tw-head,.pw-head,.pw-all-head,.hx-sec,.st-head){position:relative}
:is(.tw-head,.pw-all-head,.hx-sec)::after{content:"";position:absolute;left:0;right:0;bottom:-3px;height:10px;pointer-events:none;
 background:${BOX("var(--vc-coral)", "left 0 bottom 0", "56px 3px")},${BOX("var(--vc-gold)", "left 64px bottom 1px", "160px 1px")},${RULER("right 0 bottom 3px", "min(360px,30%)")}}
:is(.tw-head,.pw-head,.st-head)::before{position:absolute;right:0;top:4px;pointer-events:none;${EDGE("")};content:var(--vc-sc-label)}
.tw-head{--vc-sc-label:"02 // TARGET WORKSHOP  \\25AA  TRACK \\B7  FLICK \\B7  SWITCH"}
.pw-head{--vc-sc-label:"03 // COMMUNITY  \\25AA  MADE BY PLAYERS";&::before{right:var(--pw-pad,32px);top:auto;bottom:16px}}
.st-head{--vc-sc-label:"06 // SETTINGS";&::before{left:18px;right:auto;top:16px}}
.st-title{margin-top:14px}
}
/* segmented controls: notched hairline well, paper block for the selected option */
${segmented(":is(.tw-chips,.tw-seg,.pw .pw-seg,:is(.hall-root,.hall-portal) .hall-choice-options)", "[aria-pressed=true],.is-on,.is-active")}
`;

/* ------------------------------------------------------------------ Target Workshop (tab 2) */
const TARGET = `
${S}{
.tw-root{color:var(--vc-paper);}
.tw-head{padding-bottom:14px;border-bottom:1px solid var(--vc-line)}
.tw-kicker{${CAPS(11, .22)};color:var(--vc-gold)}
.tw-title{${TITLE};font-size:64px!important}
.tw-chips button{padding:9px 18px;${CAPS(12, .14)}}
.tw-chips button i{font-variant-numeric:tabular-nums}
.tw-card{background:var(--vc-navy-2);border:0;box-shadow:inset 0 0 0 1px var(--vc-line);clip-path:${CUT(16)};${T}:${fast("box-shadow")},${ease("translate")};
 &::after{content:"";position:absolute;inset:8px;pointer-events:none;background:${BRACKETS()};opacity:0;scale:1.02;${T}:${ease("opacity")},${ease("scale")}}
 &:hover{box-shadow:inset 0 0 0 1px var(--vc-line-2);translate:0 -2px}
 &:hover::after{opacity:.7;scale:1}
 &.is-on{box-shadow:inset 0 0 0 1px var(--vc-coral),inset 3px 0 0 var(--vc-coral)}
 &.is-on::after{opacity:1;scale:1}
}
.tw-pv{background:var(--vc-sk-deep)}
.tw-tag{${CAPS(10, .16)};color:#fff;background:var(--vc-coral);border:0;padding:4px 10px 3px;clip-path:var(--vc-slant)}
.tw-pv .tw-len{${CAPS(11, .12, 700)};background:rgba(15,25,35,.86);color:var(--vc-paper);box-shadow:inset 0 0 0 1px var(--vc-line-2)}
.tw-pv .tw-custom{background:var(--vc-gold);color:var(--vc-navy);}
.tw-body{padding:22px 24px 20px}
.tw-name h2{${TITLE};font-size:27px!important}
.tw-fav{color:var(--vc-paper-faint);${T}:${fast("color")},${ease("scale")};&:hover{color:var(--vc-paper);scale:1.12}&.is-on{color:var(--vc-coral)}}
.tw-desc{color:var(--vc-paper-dim);font-size:13.5px}
.tw-stats{gap:0;margin-bottom:8px;
 div{padding:0 22px;border-left:1px solid var(--vc-line)}
 div:first-child{padding-left:0;border-left:0}
 span{${CAPS(10, .18)};color:var(--vc-paper-faint)}
 b{${NUM};font-size:30px;font-weight:700;color:var(--vc-paper)}
 b.is-none{color:var(--vc-paper-faint)}
}
.tw-trend p{${CAPS(11, .14, 500)};color:var(--vc-paper-faint)}
.tw-trend svg :is(path,polyline)[stroke]{stroke:var(--vc-coral)}
.tw-btn{padding:11px 26px;font-size:13px}
.tw-btn.is-ghost{padding:11px 18px}
/* tune page */
.tw-tune{background:var(--vc-navy)}
.tw-stage{background:radial-gradient(circle,rgba(236,232,225,.06) 1px,transparent 1.5px) 0 0/28px 28px,var(--vc-sk-deep)}
.tw-back{${CAPS(11, .18)};color:var(--vc-paper-dim);${T}:${fast("color")},${ease("translate")};&:hover{color:#fff;translate:-3px 0}}
.tw-stage h1{${TITLE};font-size:44px!important}
.tw-screen{box-shadow:0 0 0 1px var(--vc-line-2),0 20px 60px rgba(0,0,0,.5)}
.tw-screen-wrap::after{content:"";position:absolute;inset:0;pointer-events:none;background:${BRACKETS(18)};opacity:.8}
.tw-screen-label{background:rgba(15,25,35,.86);color:var(--vc-gold)}
.tw-readout{border-top:1px solid var(--vc-line);padding-top:12px;
 span{${CAPS(10, .18)};color:var(--vc-paper-faint)}
 b{${NUM};font-size:30px;font-weight:700}
 b small{color:var(--vc-paper-faint)}
}
.tw-side{background:var(--vc-navy-2);border-left:0;box-shadow:inset 1px 0 0 var(--vc-line-2);position:relative;
 &::before{content:"";position:absolute;left:0;top:0;width:3px;height:120px;background:var(--vc-coral)}
}
.tw-tabs{border-bottom:1px solid var(--vc-line);
 button{position:relative;${CAPS(13, .14)};color:var(--vc-paper-dim);box-shadow:none;${T}:${fast("color")}}
 button::after{content:"";position:absolute;left:18px;right:18px;bottom:-1px;height:2px;background:var(--vc-coral);scale:0 1;${T}:${ease("scale")}}
 button:hover{color:var(--vc-paper)}
 button[aria-selected=true]{color:#fff;box-shadow:none}
 button[aria-selected=true]::after{scale:1 1}
}
.tw-sec{${CAPS(11, .2)};color:var(--vc-gold)}
.tw-row{background:var(--vc-navy-3);border-left:2px solid var(--vc-line-2);clip-path:${CUT(8)};${T}:${fast("background-color")},${fast("border-color")};
 &:is(:hover,.is-active){background:#25364a;border-left-color:var(--vc-coral)}
 &.is-changed{border-left-color:var(--vc-gold)}
 input[type=range]::-webkit-slider-runnable-track{height:2px;background:linear-gradient(90deg,var(--vc-coral) var(--p,0%),var(--vc-line-2) var(--p,0%))}
 input[type=range]::-webkit-slider-thumb{width:12px;height:12px;margin-top:-5px;border-radius:0;background:var(--vc-paper);border:0;rotate:45deg;box-shadow:0 0 0 2px var(--vc-coral)}
}
.tw-row-top span{color:var(--vc-paper);font-weight:600}
.tw-val input{${NUM};font-size:22px;font-weight:700;color:var(--vc-paper)}
.tw-val small,.tw-row-foot{color:var(--vc-paper-faint)}
.tw-row-foot button{color:var(--vc-gold)}

.tw-sw[aria-pressed=true]{border-color:var(--vc-paper);outline-color:var(--vc-coral)}
.tw-sw-auto[aria-pressed=true]{box-shadow:inset 0 0 0 1px var(--vc-coral)!important;color:#fff!important;background:rgba(255,70,85,.14)!important}
.tw-hex input[type=text]{border-color:var(--vc-line-2);color:var(--vc-paper)}
.tw-help{color:var(--vc-paper-faint)}
.tw-foot{border-top:1px solid var(--vc-line);background:var(--vc-sk-chrome);span{color:var(--vc-paper-dim);${CAPS(11, .14, 500)}}}
.tw-modal{background:rgba(10,18,25,.82);color:var(--vc-paper)}
.tw-modal .tw-tune{border-top:0;box-shadow:0 30px 90px rgba(0,0,0,.7),inset 0 3px 0 var(--vc-coral)}
}`;

/* ------------------------------------------------------------------ Community Workshop (tab 3) */
const COMMUNITY = `
${S}{
.pw{background:radial-gradient(circle,rgba(236,232,225,.05) 1px,transparent 1.5px) 0 0/28px 28px,var(--vc-navy)!important;
 .pw-head{border-bottom:1px solid var(--vc-line)!important;
  h2{${TITLE};font-size:30px!important}
 }
 .pw-sub button{position:relative;${CAPSI(13, .14)};color:var(--vc-paper-dim)!important;background:transparent!important;box-shadow:none!important;border:0!important;${T}:${fast("color")}!important;
  &::after{content:"";position:absolute;left:0;right:0;bottom:-2px;height:2px;background:var(--vc-coral);scale:0 1;${T}:${ease("scale")}}
  &:hover{color:var(--vc-paper)!important}
  &.is-on{color:#fff!important}
  &.is-on::after{scale:1 1}
 }
 .pw-all-head{border-bottom:1px solid var(--vc-line)!important;position:relative;
  h3{${TITLE};font-size:48px!important}
 }
 .pw-all-n{${NUM};font-size:22px!important;font-weight:700;color:var(--vc-gold)!important}
 .pw-filters{background:transparent!important;border:0!important;box-shadow:none!important;padding-inline:0!important}
 .pw-filters::before{display:none!important}
 .pw-seg button{${CAPSI(12, .14)};em{font-style:normal;font-variant-numeric:tabular-nums;opacity:.7}}
 .pw-card{background:var(--vc-navy-2)!important;border:0!important;border-radius:0!important;box-shadow:inset 0 0 0 1px var(--vc-line)!important;clip-path:${CUT(14)};${T}:${fast("box-shadow")},${ease("translate")}!important;
  &:is(:hover,:focus-visible){box-shadow:inset 0 0 0 1px var(--vc-line-2),inset 0 -2px 0 var(--vc-coral)!important;translate:0 -3px}
  h4{${TITLE}}
 }
 .pw-card-badge{background:var(--vc-gold)!important;color:var(--vc-navy)!important;clip-path:var(--vc-slant);border-radius:0!important}
}
.es-wl-make{position:relative;background:linear-gradient(90deg,rgba(255,70,85,.12),var(--vc-navy-2) 40%)!important;border:0!important;border-radius:0!important;
 box-shadow:inset 0 0 0 1px var(--vc-line),inset 3px 0 0 var(--vc-coral)!important;clip-path:${CUT(12)};
 b{${CAPS(13, .14, 700)};color:var(--vc-paper)}
 span{color:var(--vc-paper-dim)}
}
.pw-drawer{background:var(--vc-navy-2)!important;box-shadow:-24px 0 60px rgba(0,0,0,.55),inset 1px 0 0 var(--vc-line-2)!important;border-radius:0!important;
 .pw-dr-title{${TITLE}}
 .pw-dr-tabs button.is-on{box-shadow:inset 0 -2px 0 var(--vc-coral)!important}
}
}`;

/* ------------------------------------------------------------------ Training history (tab 4) */
const HISTORY = `
${S}{
.rov{background:var(--vc-navy)}
.rov-empty{
 h2:not(#vc){font-size:64px!important}
 h2::before{content:"04 // TRAINING HISTORY  \\25AA  EVERY ROUND COUNTS";display:block;margin-bottom:16px;${LABEL(10, .46)};color:var(--vc-coral)}
 &::before,&::after{content:"";position:absolute;width:22px;height:22px;border:solid var(--vc-gold);opacity:.75;pointer-events:none}
 &::before{left:calc(50% - 290px);top:96px;border-width:1px 0 0 1px}
 &::after{right:calc(50% - 290px);bottom:-14px;border-width:0 1px 1px 0}
 svg,img{color:var(--vc-coral)}
}
.rov-btn{min-height:40px;padding-inline:22px!important}
.hx{--hx-gold:var(--vc-gold);--hx-red:var(--vc-coral);--hx-red-2:#ff5f6c;--hx-head:var(--vc-font);--hx-ease:var(--vc-ease);
 --hx-panel:var(--vc-navy-2);--hx-raised:var(--vc-navy-3);--hx-raised-2:#283849;--hx-line:var(--vc-line);--hx-line-2:var(--vc-line-2);
 --hx-text:var(--vc-paper);--hx-muted:var(--vc-paper-dim);--hx-dim:var(--vc-paper-faint);--hx-cut:${CUT(14)};
 :is(h2,h3,.hx-tday b,.hx-cal header b){font-style:normal;font-weight:700;letter-spacing:.02em}
 .hx-sec{padding-bottom:10px;border-bottom:1px solid var(--vc-line)}
 .hx-sec h3{${TITLE};font-size:30px!important}
 .hx-kicker{letter-spacing:.2em;color:var(--vc-paper-faint)}
 .hx-card{background:var(--vc-navy-2)}
 .hx-latest{box-shadow:inset 0 0 0 1px var(--vc-line),inset 3px 0 0 var(--vc-coral)}
 .hx-latest.is-best{box-shadow:inset 0 0 0 1px rgba(200,170,110,.45),inset 3px 0 0 var(--vc-gold)}
 .hx-latest-score b,.hx-wnums dd,.hx-tscore b,.hx-task-best b{${NUM};font-weight:700}
 .hx-latest-score b{font-size:64px;line-height:.9}
 .hx-chip{letter-spacing:.08em;text-transform:uppercase}
 .hx-chip.is-best{color:var(--vc-navy);background:var(--vc-gold)}
 .hx-chip.is-up{background:var(--vc-coral)}
 .hx-vsbest-bar{background:var(--vc-navy-3)}
 .hx-vsbest-bar i{background:linear-gradient(90deg,var(--vc-coral-d),var(--vc-coral));transform-origin:left center}
 .hx-wbar i{background:var(--vc-paper-dim);transform-origin:center bottom}
 .hx-wday.is-today .hx-wbar i{background:var(--vc-coral)}
 .hx-wbar i.is-pb{background:var(--vc-gold)}
 .hx-cal-grid i{border-radius:0}
 .hx-trow{${T}:${ease("translate")}}
 .hx-trow:is(:hover,.is-active){translate:4px 0}
 .hx-trow.is-active .hx-ticket{box-shadow:inset 0 0 0 1px var(--vc-coral)}
 .hx-node{border-radius:0;rotate:45deg}
 .hx-task{clip-path:${CUT(12)};${T}:${ease("translate")},${fast("background-color")}}
 .hx-task:hover{translate:0 -2px}
 .hx-task.is-hot{box-shadow:inset 0 0 0 1px rgba(200,170,110,.5)}
 .hx-spark path{stroke:var(--vc-coral)}
 .hx-spark circle{fill:var(--vc-gold)}
 .hx-task-play{clip-path:var(--vc-chamfer-sm);border-radius:0}
}
}`;

/* ------------------------------------------------------------------ Settings (tab 6) */
const SETTINGS = `
${S}{
.st-view{
 .st-head,.st-tabbar{background:linear-gradient(180deg,var(--vc-navy-2),var(--vc-navy) 85%)!important;box-shadow:inset -1px 0 0 var(--vc-line)!important}
 .st-title h1{${TITLE};font-size:30px!important}
 .st-search{background:rgba(10,18,25,.6)!important;box-shadow:inset 0 0 0 1px var(--vc-line-2)!important;clip-path:var(--vc-chamfer-sm)}
 .st-search:focus-within{box-shadow:inset 0 0 0 1px var(--vc-paper-dim),inset 0 -2px 0 var(--vc-coral)!important}
 .st-tabs::before{color:var(--vc-gold)!important;letter-spacing:.24em!important;padding-left:18px!important}
 .st-tab{position:relative;background:transparent!important;box-shadow:none!important;border-bottom:1px solid rgba(236,232,225,.06)!important;${T}:${fast("background-color")}!important;
  > svg{background:transparent!important;color:var(--vc-paper-faint)!important;box-shadow:inset 0 0 0 1px var(--vc-line)!important;clip-path:var(--vc-chamfer-sm);${T}:${fast("color")},${fast("background-color")},${ease("translate")}!important}
  > span{${CAPS(14, .1)};color:var(--vc-paper-dim);${T}:${fast("color")}}
  &::after{color:var(--vc-paper-faint)!important}
  &::before{color:var(--vc-paper-faint)!important;}
  /* the coral marker: grows from the middle on the active tab */
  > span::before{content:"";position:absolute;left:0;top:0;bottom:0;width:3px;background:var(--vc-coral);scale:1 0;${T}:${ease("scale")}}
  &:hover{background:rgba(236,232,225,.04)!important}
  &:hover > span{color:var(--vc-paper)}
  &:hover > svg{translate:2px 0}
  &.is-active{background:linear-gradient(90deg,rgba(255,70,85,.14),rgba(255,70,85,0) 75%)!important;box-shadow:none!important}
  &.is-active > span{color:#fff}
  &.is-active > span::before{scale:1 1}
  &.is-active > svg{background:var(--vc-coral)!important;color:#fff!important;box-shadow:none!important}
  &.is-active::before{color:var(--vc-coral)!important}
 }
 .st-save{border-top-color:var(--vc-line)!important;color:var(--vc-paper-dim)!important;i{background:var(--vc-teal)!important;border-radius:0!important;rotate:45deg}}
 .st-main > .st-list{background:var(--vc-navy-2)!important;box-shadow:inset 0 0 0 1px var(--vc-line)!important;clip-path:${CUT(18)};position:relative}
 .st-main > .st-list::before{content:"";position:absolute;right:22px;top:20px;width:84px;height:8px;background:var(--vc-sk-stripes);opacity:.7;pointer-events:none}
 .st-bar h2{${TITLE}}
 .st-monitor{box-shadow:0 0 0 1px var(--vc-line-2),0 30px 70px -36px rgba(0,0,0,.9)!important}
 .st-explain-card{background:var(--vc-navy-2)!important;box-shadow:inset 0 0 0 1px var(--vc-line),inset 3px 0 0 var(--vc-gold)!important}
 .st-tele > div{background:var(--vc-navy-2)!important;dd{${NUM}!important}}
}
/* rows, section heads and controls: settings page and settings dialogs (.hall-portal) */
:is(.hall-root,.hall-portal) .st-rows,:is(.st-view,.hall-dialog){
 .hall-dialog-section{${TITLE};font-size:26px!important;letter-spacing:.02em!important;padding:14px 0 10px 0!important;margin-top:26px!important;
  border-bottom:1px solid var(--vc-line);position:relative}
 .hall-dialog-section:first-child{margin-top:0!important}
 .hall-dialog-section::before{left:0!important;top:auto!important;bottom:-1px!important;width:48px!important;height:2px!important;transform:none!important;background:var(--vc-coral)!important}
 .hall-dialog-section-note{${CAPS(10.5, .14, 500)};color:var(--vc-paper-faint)!important}
 :is(.hall-field,.al-number-field){position:relative;border-radius:0!important;background:transparent!important;box-shadow:inset 0 -1px 0 rgba(236,232,225,.07)!important;${T}:${fast("background-color")}!important}
 :is(.hall-field,.al-number-field):is(:hover,:focus-within){background:linear-gradient(90deg,rgba(236,232,225,.05),rgba(236,232,225,.015))!important;box-shadow:inset 0 -1px 0 rgba(236,232,225,.07),inset 2px 0 0 var(--vc-coral)!important}
 .hall-field-text b,.al-number-field label span{font-weight:600!important;color:var(--vc-paper)!important;letter-spacing:.02em}
 .hall-field-text small,.al-number-hint{color:var(--vc-paper-faint)!important}
 /* toggles: chamfered track, square knob */
 .hall-switch-track{width:44px!important;height:22px!important;border:0!important;border-radius:0!important;background:rgba(10,18,25,.7)!important;
  box-shadow:inset 0 0 0 1px var(--vc-line-2);clip-path:var(--vc-chamfer-sm);${T}:${fast("background-color")}!important}
 .hall-switch:hover .hall-switch-track i{background:var(--vc-paper)!important}
 .hall-switch-track i{top:4px!important;left:4px!important;width:14px!important;height:14px!important;border-radius:0!important;background:var(--vc-paper-faint)!important;
  rotate:45deg;scale:.8;${T}:transform var(--vc-t) var(--vc-ease-snap),rotate var(--vc-t) var(--vc-ease),scale var(--vc-t) var(--vc-ease),background-color var(--vc-t-fast) linear!important}
 .hall-switch.is-on .hall-switch-track{background:var(--vc-coral)!important;box-shadow:none}
 .hall-switch.is-on .hall-switch-track i{background:#fff!important;transform:translateX(22px)!important;rotate:0deg;scale:1}
 /* segmented choices: hairline well, selected = paper */
 .hall-choice-options button{height:32px;${CAPS(11.5, .1)}}
 /* sliders: hairline track, coral fill (openVaim sets --fill), paper diamond */
 .al-number-field input[type=range]::-webkit-slider-runnable-track{height:2px!important;border-radius:0!important;background:linear-gradient(90deg,var(--vc-coral) var(--fill,50%),rgba(236,232,225,.18) var(--fill,50%))!important}
 .al-number-field input[type=range]::-webkit-slider-thumb{width:12px!important;height:12px!important;margin-top:-5px!important;border:0!important;border-radius:0!important;
  background:var(--vc-paper)!important;box-shadow:0 0 0 2px var(--vc-coral)!important;transform:rotate(45deg)!important;${T}:${ease("scale")}}
 .al-number-field input[type=range]:hover::-webkit-slider-thumb{scale:1.2}
 .al-number-field input[type=number]{${NUM};font-size:20px!important;font-weight:700!important;color:var(--vc-paper)!important;border-radius:0!important;
  border:0!important;box-shadow:inset 0 -1px 0 transparent;${T}:${fast("box-shadow")}}
 .al-number-field input[type=number]:is(:hover,:focus){box-shadow:inset 0 -1px 0 var(--vc-coral)}
 .al-number-unit{color:var(--vc-paper-faint)!important}
 :is(.st-sens,.hall-sens){border-radius:0!important;box-shadow:inset 0 0 0 1px var(--vc-line-2)!important;clip-path:var(--vc-chamfer-sm);background:transparent!important}
 .st-sens-step{background:transparent!important;color:var(--vc-paper-dim)!important;border:0!important;${T}:${fast("color")},${fast("background-color")}!important;&:hover{color:#fff!important;background:rgba(236,232,225,.06)!important}}
 .st-sens-value{${NUM};font-size:20px!important;font-weight:700!important;color:var(--vc-coral)!important;background:transparent!important;border:0!important;box-shadow:inset 1px 0 0 var(--vc-line),inset -1px 0 0 var(--vc-line)!important}
 select{border-radius:0!important;background-color:rgba(10,18,25,.6)!important;border:0!important;box-shadow:inset 0 0 0 1px var(--vc-line-2)!important;color:var(--vc-paper)!important;}
 select:focus{box-shadow:inset 0 0 0 1px var(--vc-paper-dim),inset 0 -2px 0 var(--vc-coral)!important}
 .hall-dialog-note{background:rgba(200,170,110,.07)!important;border:0!important;border-radius:0!important;box-shadow:inset 2px 0 0 var(--vc-gold)!important;color:var(--vc-paper-dim)!important}
 /* key binds */
 :is(.kb-key,.kb-bind,kbd){border-radius:0!important;letter-spacing:.06em}
}
}`;

/* ------------------------------------------------------------------ dialogs, toasts, tooltips, panels */
const DIALOGS = `
${S}{
:is(.es-tool-shade,.aim-update-shade,.valorant-import-shade,.hall-dialog-mask){background:rgba(8,14,20,.78)!important;-webkit-backdrop-filter:none!important;backdrop-filter:none!important}
:is(.es-tool,.aim-update-panel,.hall-dialog){position:relative;background:var(--vc-navy-2)!important;border:0!important;border-radius:0!important;outline:0!important;
 -webkit-backdrop-filter:none!important;backdrop-filter:none!important;
 box-shadow:inset 0 0 0 1px var(--vc-line),0 28px 80px rgba(0,0,0,.6)!important;clip-path:${CUT(18)};color:var(--vc-paper);}
/* coral top strip and gold corner, both pseudo-elements so the panel keeps its own children */
:is(.es-tool,.aim-update-panel,.hall-dialog:not(.is-settings))::before{content:"";position:absolute;z-index:2;left:0;right:0;top:0;height:3px;background:var(--vc-coral);transform-origin:left center;pointer-events:none}
:is(.es-tool,.aim-update-panel)::after{content:"";position:absolute;z-index:2;right:6px;bottom:6px;width:14px;height:14px;border:solid var(--vc-gold);border-width:0 1px 1px 0;opacity:.8;pointer-events:none}
:is(.es-tool-head,.aim-update-panel header){border-bottom:1px solid var(--vc-line);padding-bottom:14px!important;
 h2{${TITLE};font-size:30px!important}
 p{color:var(--vc-paper-dim)!important}
}
.es-tool-body h3{${CAPSI(11, .22)};font-stretch:normal!important;color:var(--vc-gold)!important;display:flex;align-items:center;gap:10px}
.es-tool-body h3::after{content:"";flex:1;height:1px;background:linear-gradient(90deg,var(--vc-line-2),transparent)}
.es-tool label{${CAPS(10.5, .16)};color:var(--vc-paper-faint)}
.es-tool :is(input:not([type=checkbox],[type=radio],[type=range],[type=color]),select){border-radius:0!important;background:rgba(10,18,25,.7)!important;border:0!important;
 box-shadow:inset 0 0 0 1px var(--vc-line-2)!important;color:var(--vc-paper)!important;font-size:16px!important;font-weight:600;letter-spacing:.02em;text-transform:none}
.es-tool :is(input,select):focus{box-shadow:inset 0 0 0 1px var(--vc-paper-dim),inset 0 -2px 0 var(--vc-coral)!important}
.es-sens-stats > div{background:var(--vc-navy-3)!important;border:0!important;box-shadow:inset 0 2px 0 var(--vc-coral)!important;clip-path:${CUT(10)};
 span{${CAPS(10, .18)};color:var(--vc-paper-faint)!important}
 b{${NUM};font-size:38px!important;font-weight:700!important;color:var(--vc-paper)!important}
}
.es-sens-convert{background:rgba(236,232,225,.03)!important;box-shadow:inset 0 0 0 1px var(--vc-line)!important;span{${CAPS(10.5, .16)};color:var(--vc-paper-faint)!important}b{${NUM};font-weight:700}}
:is(.es-tool-row){background:transparent!important;border-left:0!important;box-shadow:inset 0 -1px 0 var(--vc-line)!important;${T}:${fast("background-color")}!important;
 &:hover{background:linear-gradient(90deg,rgba(236,232,225,.05),transparent)!important;box-shadow:inset 0 -1px 0 var(--vc-line),inset 2px 0 0 var(--vc-coral)!important}
 b{font-weight:600}
 span{color:var(--vc-paper-faint)!important}
}
.es-sens-num{${NUM};font-size:22px!important;color:var(--vc-paper)}
.es-tool-status{color:var(--vc-teal)!important;&.is-bad{color:var(--vc-coral)!important}}
.es-tool-ask{background:rgba(255,70,85,.08)!important;border-left:0!important;box-shadow:inset 3px 0 0 var(--vc-coral),inset 0 0 0 1px rgba(255,70,85,.25)!important;clip-path:${CUT(10)}}
.hall-dialog-head{border-bottom:1px solid var(--vc-line)!important;h2,h1{${TITLE}}}
.hall-dialog-foot{border-top:1px solid var(--vc-line)!important;background:var(--vc-sk-chrome)!important}
/* VALORANT import */
.valorant-import-drop{border:0!important;border-radius:0!important;background:${BRACKETS(16)},rgba(236,232,225,.03)!important;box-shadow:inset 0 0 0 1px var(--vc-line-2)!important;${T}:${fast("background-color")},${fast("box-shadow")}!important;
 &.is-over{background-color:rgba(255,70,85,.08)!important;box-shadow:inset 0 0 0 1px var(--vc-coral)!important}
}
/* release updates */
.aim-update-panel{label{${CAPS(10.5, .16)};color:var(--vc-paper-faint)}
 [data-version]{${NUM};color:var(--vc-gold)!important}
 progress{height:3px!important;background:rgba(236,232,225,.1)!important}
 progress::-webkit-progress-bar{background:rgba(236,232,225,.1)!important}
 progress::-webkit-progress-value{background:var(--vc-coral)!important}
 [role=status]{color:var(--vc-teal)!important}
 .aim-update-notes{color:var(--vc-paper-dim);border-left:1px solid var(--vc-line-2);padding-left:14px}
}
.aim-update-folder output{background:rgba(10,18,25,.7)!important;border:0!important;box-shadow:inset 0 0 0 1px var(--vc-line-2);color:var(--vc-paper-dim)!important}
/* toasts */
:is(.aim-update-toast,.hall-toast,.es-score-toast){background:var(--vc-navy-2)!important;color:var(--vc-paper)!important;border:0!important;border-radius:0!important;
 box-shadow:inset 3px 0 0 var(--vc-coral),inset 0 0 0 1px var(--vc-line),0 16px 40px rgba(0,0,0,.5)!important;clip-path:${CUT(10)};letter-spacing:.04em}
.es-score-toast:not(.is-good){box-shadow:inset 3px 0 0 var(--vc-paper-dim),inset 0 0 0 1px var(--vc-line),0 16px 40px rgba(0,0,0,.5)!important}
/* tooltips */
:is(.es-sup-tip,.aim-stream-tip,.sd-side-tip){background:var(--vc-paper)!important;color:var(--vc-navy)!important;border:0!important;border-radius:0!important;box-shadow:0 8px 24px rgba(0,0,0,.45)!important;
 font-weight:600;clip-path:var(--vc-chamfer-sm)}
}`;

/* ------------------------------------------------------------------ playlists (lobby stage) + leaderboards */
const PLAYLISTS = `
${S}{
.es-ml .es-pl-bg{background:radial-gradient(circle,rgba(236,232,225,.06) 1px,transparent 1.5px) 0 0/28px 28px,var(--vc-sk-deep)!important;
 &::after{opacity:.25}
 b{color:transparent!important;-webkit-text-stroke:1px rgba(236,232,225,.07)!important}
}
.es-ml .es-ml-plnew{${CAPS(12, .16)};color:var(--vc-paper-dim)!important;${T}:${fast("color")},${ease("translate")}!important;&:hover{color:#fff!important;translate:4px 0}}
.es-ml .es-plx{
 .pbar{background:var(--vc-navy-2)!important;border-bottom:1px solid var(--vc-line)!important}
 .crumb button{${CAPS(12, .14)};color:var(--vc-paper-dim)!important;&.on{color:#fff!important}}
 .map{border-radius:0!important;clip-path:${CUT(12)};${T}:${ease("translate")},${fast("filter")}!important;
  .mt b{letter-spacing:.04em!important}
  .mt small{${CAPS(11, .16)};color:var(--vc-gold)!important}
  &:hover{translate:0 -3px}
 }
 .empty h2{font-size:34px!important}
 .row{background:transparent!important;border-radius:0!important;box-shadow:inset 0 -1px 0 var(--vc-line)!important;${T}:${fast("background-color")}!important;
  &:hover{background:linear-gradient(90deg,rgba(236,232,225,.06),transparent)!important}
  &.over{box-shadow:inset 0 2px 0 var(--vc-coral)!important}
  .n{${NUM};font-weight:700;color:var(--vc-gold)}
  b{letter-spacing:.03em}
  small{${CAPS(10.5, .14, 500)};color:var(--vc-paper-faint)}
 }
 .pill{border-radius:0!important;clip-path:var(--vc-slant);background:var(--vc-navy-3)!important;color:var(--vc-paper-dim)!important;letter-spacing:.1em;text-transform:uppercase}
 .step{border-radius:0!important;box-shadow:inset 0 0 0 1px var(--vc-line-2)!important;clip-path:var(--vc-chamfer-sm);span{${NUM};font-weight:700}button:hover{color:var(--vc-coral)!important}}
 .rm:hover{color:var(--vc-coral)!important}
 .addrow{border-radius:0!important;border:0!important;box-shadow:inset 0 0 0 1px var(--vc-line-2)!important;background:transparent!important;color:var(--vc-paper-dim)!important;${CAPS(12, .14)};${T}:${fast("color")},${fast("background-color")}!important;
  &:hover{color:#fff!important;background:rgba(255,70,85,.12)!important;box-shadow:inset 0 0 0 1px var(--vc-coral)!important}
 }
 .pick{background:var(--vc-navy-2)!important;border-radius:0!important;box-shadow:inset 0 0 0 1px var(--vc-line),0 20px 50px rgba(0,0,0,.55)!important;border-top:2px solid var(--vc-coral)!important}
 :is(.pick,.imp) input{border-radius:0!important;background:rgba(10,18,25,.7)!important;border:0!important;box-shadow:inset 0 0 0 1px var(--vc-line-2)!important}
 .pick .res button:hover{background:var(--vc-navy-3)!important}
}
.es-pl-menu{background:var(--vc-navy-2)!important;border-radius:0!important;border-top:2px solid var(--vc-coral)!important;box-shadow:inset 0 0 0 1px var(--vc-line),0 18px 40px rgba(0,0,0,.6)!important;
 h3{${CAPS(11, .2)};color:var(--vc-gold)!important}
 button:hover{background:var(--vc-navy-3)!important}
}
#es-pl-card{background:var(--vc-navy-2)!important;border-radius:0!important;border:0!important;box-shadow:inset 0 3px 0 var(--vc-coral),inset 0 0 0 1px var(--vc-line),0 20px 60px rgba(0,0,0,.6)!important;clip-path:${CUT(14)};
 h2{${TITLE}}
 .sc{${NUM};font-weight:700}
 .seg i.d{background:var(--vc-coral)!important}
 .seg i.c{background:var(--vc-paper)!important}
}
/* leaderboards page (desktop build only; styled from leaderboards.js) */
:is(.es-lb,.es-lbh,.es-lba-row,.es-lb-row,.es-board-row){}
:is(.es-lb-row,.es-lba-row,.es-board-row){border-radius:0!important;background:transparent!important;box-shadow:inset 0 -1px 0 var(--vc-line)!important;${T}:${fast("background-color")}!important;
 &:hover{background:linear-gradient(90deg,rgba(236,232,225,.05),transparent)!important}
 &.es-lb-on{background:linear-gradient(90deg,rgba(255,70,85,.16),transparent 70%)!important;box-shadow:inset 3px 0 0 var(--vc-coral),inset 0 -1px 0 var(--vc-line)!important}
}
:is(.es-lb-score,.es-lba-stats b,.es-lb-pod b){${NUM};font-weight:700}
.es-lb-pod{border-radius:0!important;clip-path:${CUT(12)};background:var(--vc-navy-2)!important;box-shadow:inset 0 2px 0 var(--vc-gold),inset 0 0 0 1px var(--vc-line)!important}
:is(.es-lb-head,.es-lb-boardhead,.es-lba-head) :is(h1,h2,h3){${TITLE}}
:is(.es-lb-search input){border-radius:0!important;box-shadow:inset 0 0 0 1px var(--vc-line-2)!important;background:rgba(10,18,25,.6)!important;border:0!important}
}`;

/* ------------------------------------------------------------------ startup screen + drill loading cover */
const LOADING = `
${S}{
.es-startup{background:var(--vc-navy)!important;
 .su-grid{background-image:linear-gradient(rgba(236,232,225,.035) 1px,transparent 1px),linear-gradient(90deg,rgba(236,232,225,.035) 1px,transparent 1px)}
 .su-vig{background:radial-gradient(ellipse at center,rgba(15,25,35,.3) 0%,rgba(15,25,35,.85) 62%,var(--vc-navy) 100%)}
 .su-corner{letter-spacing:.24em;color:var(--vc-paper)}
 :is(.su-corner,.su-lock-tag) i{background:var(--vc-coral)}
 .su-lock-tag{letter-spacing:.24em;color:var(--vc-paper)}
 .su-lock-step{letter-spacing:.2em;color:var(--vc-gold)}
}
.al-wkload{background:var(--vc-navy)!important;}
.al-wkload-side::before{content:"";position:absolute;left:0;top:-18px;width:120px;height:8px;background:var(--vc-sk-stripes);opacity:.85}
.al-wkload-kicker{color:var(--vc-gold)!important;letter-spacing:.24em!important}
.al-wkload-kicker::after{color:var(--vc-coral)!important}
.al-wkload-head h1{${DISPLAY}}
.al-wkload-scrim::before{background:linear-gradient(180deg,transparent,var(--vc-gold) 30%,var(--vc-gold) 70%,transparent)!important;opacity:.5}
.al-wkload-plan-box{background:var(--vc-sk-deep)!important;outline-color:var(--vc-line)!important;position:relative}
.al-wkload-plan{position:relative;background:rgba(15,25,35,.86)!important;padding:10px!important;box-shadow:inset 0 0 0 1px var(--vc-line)}
.al-wkload-plan::after{content:"";position:absolute;inset:4px;pointer-events:none;background:${BRACKETS(12)}}
.al-wkload-plan-top b{color:var(--vc-gold)!important;letter-spacing:.2em}
.al-wkload-pin.on{background:var(--vc-coral)!important}
.al-wkload-stage{letter-spacing:.02em}
.al-wkload-pct{${NUM};font-size:44px!important;font-weight:700!important;color:var(--vc-paper)!important}
.al-wkload-track{height:3px!important;background:rgba(236,232,225,.1)!important;transform-origin:left center}
.al-wkload-track > i{background:var(--vc-coral)!important}
.al-wkload-ticks span{border-top-color:rgba(236,232,225,.07)!important;${T}:${fast("color")}}
.al-wkload-ticks span::before{color:var(--vc-paper-faint)!important}
.al-wkload-ticks span.done{color:var(--vc-paper-dim)!important}
.al-wkload-ticks span.done > i::after{color:var(--vc-teal)}
.al-wkload-ticks span.active{color:#fff!important;background:linear-gradient(90deg,rgba(255,70,85,.12),transparent 80%)}
.al-wkload-ticks span.active::before{color:var(--vc-coral)!important}
.al-wkload-back{clip-path:var(--vc-chamfer-sm);letter-spacing:.12em!important;text-transform:uppercase}
}`;

/* ------------------------------------------------------------------ round results (after the round; styled from source) */
const RESULTS = `
${S}{
.al-result-modal{border-top:0!important;box-shadow:inset 0 3px 0 var(--vc-coral),0 30px 90px rgba(0,0,0,.6)!important;background-color:var(--vc-navy-2)!important}
.al-result-modal :is(h1,h2),.al-result-head h2{${DISPLAY}}
.al-result-overlay :is(.al-eyebrow,.al-run-chart-top,.al-run-strip span,.al-run-pb-label){color:var(--vc-gold)!important;letter-spacing:.2em!important}
.al-result-overlay :is(.al-big-score,.al-ps-num,.al-run-strip b,.al-ps-parts b){${NUM};font-style:normal!important}
.al-result-overlay .al-big-score{display:inline-block}
.al-result-overlay .al-run-strip > div{border-radius:0!important;clip-path:${CUT(8)}}
.al-result-overlay .al-run-pb-track i{background:linear-gradient(90deg,var(--vc-coral-d),var(--vc-coral))!important}
.al-result-verdict > :first-child,.al-ps-tier{font-style:normal!important;letter-spacing:.14em!important}
}`;

/* ------------------------------------------------------------------ motion */
const RISE = "vc-sc-rise";
const MOTION = `
@keyframes vc-sc-rise{from{opacity:0;translate:0 14px}to{opacity:1;translate:none}}
@keyframes vc-sc-left{from{opacity:0;translate:-22px 0}to{opacity:1;translate:none}}
@keyframes vc-sc-right{from{opacity:0;translate:26px 0}to{opacity:1;translate:none}}
@keyframes vc-sc-fade{from{opacity:0}to{opacity:1}}
@keyframes vc-sc-pop{from{opacity:0;scale:.965;translate:0 10px}to{opacity:1;scale:none;translate:none}}
@keyframes vc-sc-wipe{from{clip-path:inset(-20% 100% -20% -2%)}to{clip-path:inset(-20% -40% -20% -2%)}}
@keyframes vc-sc-reveal{from{clip-path:inset(-10% -10% 100% -10%);translate:0 .35em}to{clip-path:inset(-10% -10% -15% -10%);translate:none}}
@keyframes vc-sc-grow{from{scale:0 1}to{scale:1 1}}
@keyframes vc-sc-growy{from{scale:1 0}to{scale:1 1}}
@keyframes vc-sc-toast{from{opacity:0;translate:32px 0}to{opacity:1;translate:none}}
@keyframes vc-sc-gate{0%,94%{--vc-sc-on:1}100%{--vc-sc-on:0}}
@media (prefers-reduced-motion:no-preference){
${A}{
/* page heads */
:is(.tw-head,.pw-head,.st-head){${an("vc-sc-fade", 300)}}
:is(.tw-head,.pw-all-head,.hx-sec)::after{${an("vc-sc-wipe", 700, 160, "var(--vc-ease-snap)")}}
:is(.tw-head,.pw-head,.st-head)::before{${an("vc-sc-fade", 300, 420, "linear")}}
:is(.tw-title,.pw-head h2,.st-title h1,.pw-all-head h3){${an("vc-sc-wipe", 520, 60, "var(--vc-ease-snap)")}}
.tw-kicker{${an("vc-sc-left", 380, 120)}}
.tw-chips{${an("vc-sc-right", 420, 160)}}
/* Target Workshop: entry windows on the tab root and on the tune page's host (both persist across redraws) */
:is(.tw-root,.tw-root > div:not([class])){animation:vc-sc-gate 1800ms linear both}
.tw-tabs button::after{transform-origin:center}
/* Community Workshop */
.pw .pw-sub button.is-on::after{transform-origin:center;${an("vc-sc-grow", 360, 200)}}
.es-wl-make{${an("vc-sc-left", 460, 140)}}
.pw-all-head{${an(RISE, 420, 200)}}
.pw-filters{${an(RISE, 420, 260)}}
.pw-cards > .pw-card{${seq(RISE, 420, 300, 40, 10)}}
.pw-empty{${an(RISE, 460, 320)}}
.pw-drawer{${an("vc-sc-right", 420, 0)}}
/* Training history: empty state, board first draw (openVaim marks it .is-entering) */
.rov-empty > *{${seq(RISE, 440, 80, 70, 4)}}
.rov-empty::before{${an("vc-sc-left", 500, 300)}}
.rov-empty::after{${an("vc-sc-right", 500, 360)}}
.hx.is-entering{
 .hx-top > .hx-card{${seq(RISE, 460, 60, 70, 3)}}
 .hx-latest-score b{${an("vc-sc-reveal", 520, 320)}}
 .hx-vsbest-bar i{${an("vc-sc-grow", 700, 420)}}
 .hx-wbar i{${an("vc-sc-growy", 520, 300)};animation-delay:calc(300ms + min(sibling-index() - 1,6) * 40ms)}
 .hx-wday{--vc-i:0}
 .hx-runs,.hx-tasks-sec{${an(RISE, 460, 320)}}
 .hx-timeline > *{${seq("vc-sc-left", 380, 380, 30, 10)}}
 .hx-tasks > .hx-task{${seq(RISE, 380, 460, 35, 8)}}
}
/* Settings: rail, then rows of the current category rise in (new nodes on every category switch) */
.st-tabs > .st-tab{${seq("vc-sc-left", 380, 60, 35, 8)}}
.st-tab.is-active > span::before{${an("vc-sc-growy", 320, 0)}}
.st-main > .st-list{${an("vc-sc-fade", 260)}}
.st-main > .st-list > *{${seq(RISE, 360, 40, 22, 14)}}
.hall-choice-options button.is-active{${an("vc-sc-fade", 200)}}
/* playlists stage: entry window opens when the Playlists map is picked (.es-plx itself is rebuilt on every repaint) */
.es-ml.is-pl:not(.is-fan){animation:vc-sc-gate 1800ms linear both}
.es-pl-menu{${an("vc-sc-pop", 260)}}
/* dialogs: panel scales in, coral strip wipes across the top, content follows */
:is(.es-tool-shade,.aim-update-shade,.valorant-import-shade,.hall-dialog-mask){${an("vc-sc-fade", 200, 0, "linear")}}
:is(.es-tool,.aim-update-panel,.hall-dialog){${an("vc-sc-pop", 340, 0)}!important}
:is(.es-tool,.aim-update-panel,.hall-dialog:not(.is-settings))::before{${an("vc-sc-grow", 460, 60, "var(--vc-ease-snap)")}}
.es-tool-head > *{${seq("vc-sc-left", 380, 120, 50, 2)}}
.es-tool-body > *{${seq(RISE, 360, 180, 30, 10)}}
.es-sens-stats b{${an("vc-sc-reveal", 420, 320)}}
.es-tool-ask{${an("vc-sc-pop", 240)}!important}
/* toasts slide in */
:is(.aim-update-toast,.hall-toast){${an("vc-sc-toast", 380)}}
/* leaderboards */
:is(.es-lb-row,.es-lba-row,.es-board-row){${seq(RISE, 340, 60, 25, 12)}}
.es-lb-pod{${seq("vc-sc-pop", 420, 80, 80, 3)}}
}
/* covers that live while the pointer is free (see header) */
${AP}{
.al-wkload{
 .al-wkload-kicker{${an("vc-sc-left", 420, 80)}}
 .al-wkload-head h1{${an("vc-sc-wipe", 620, 140, "var(--vc-ease-snap)")}}
 .al-wkload-meta{${an(RISE, 420, 320)}}
 .al-wkload-side::before{${an("vc-sc-left", 500, 60)}}
 .al-wkload-plan{${an("vc-sc-pop", 460, 380)}}
 .al-wkload-art{${an("vc-sc-fade", 600, 0, "linear")}}
 .al-wkload-agent{${an("vc-sc-right", 700, 200)}}
 .al-wkload-line{${an(RISE, 420, 420)}}
 .al-wkload-track{${an("vc-sc-grow", 620, 480, "var(--vc-ease-snap)")}}
 .al-wkload-ticks > span{${seq("vc-sc-left", 360, 560, 60, 8)}}
 .al-wkload-pct{${an("vc-sc-reveal", 420, 460)}}
}
.al-result-overlay{
 :is(.al-big-score,.al-ps-num){${an("vc-sc-reveal", 420, 0)};animation-delay:calc(var(--rx-d,0s) + 380ms)}
 .al-run-strip > div{${an(RISE, 320, 0)};animation-delay:calc(var(--rx-d,0s) + 420ms + min(sibling-index() - 1,5) * 40ms)}
}
}
${inWindow(`
.tw-grid > .tw-card{${seq(RISE, 460, 120, 55, 7)}}
.tw-tune .tw-stage > *{${seq(RISE, 420, 40, 45, 5)}}
.tw-tune .tw-side{${an("vc-sc-right", 480, 60)}}
.tw-tune .tw-rows > .tw-row{${seq(RISE, 360, 200, 35, 9)}}
.es-plx :is(.list,.empty,.maps) > *{${seq(RISE, 380, 60, 35, 10)}}
`)}
}
/* reduced motion: one short fade on the surfaces that appear, nothing moves */
${AR}:not(.al-training-active) :is(.tw-grid,.pw-cards,.hx.is-entering,.st-main > .st-list,.rov-empty,.es-tool,.aim-update-panel,.hall-dialog,.aim-update-toast,.hall-toast){animation:vc-sc-fade var(--vc-t-fast) linear both!important}
${AR} :is(.al-wkload-side,.al-wkload-foot){animation:vc-sc-fade var(--vc-t-fast) linear both}
html[data-vc-skin][data-vc-motion=off] :is(.es-tool,.aim-update-panel,.hall-dialog,.es-tool-ask){animation:none!important}
@media (prefers-reduced-motion:reduce){html[data-vc-skin] :is(.es-tool,.aim-update-panel,.hall-dialog,.es-tool-ask){animation:none!important}}
`;

export const SCREENS_CSS = SHARED + TARGET + COMMUNITY + HISTORY + SETTINGS + DIALOGS + PLAYLISTS + LOADING + RESULTS + MOTION;
