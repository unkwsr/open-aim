// In-round buy menu (openVaim's .al-buy, the BuyMenu component). Owner: buy-menu worker.
//
// openVaim draws the menu as a fixed 1116×677 stage (scaled to the window) of absolutely placed tiles: five columns
// (Sidearms | SMGs + Shotguns | Rifles | Snipers + Machine guns | Armor) and a Details panel on the right, then a rule
// and a key-help footer. Positions are inline styles; this file only restyles, it never moves a tile, hides a control
// or changes what a click does.
//
// Look (VALORANT shop, in the skin's language): dark translucent navy tiles with notched hairline frames, category
// titles as spaced caps with a hairline run-out, names bottom-left, decorative credit costs top-right in condensed
// numbers (openVaim has no economy; costs are the VALORANT shop's, English names only), the equipped / in-use tile as
// the gold "ready" card from the lobby-load clip, and a Details panel with paper stat bars and a head / body / legs
// damage table colour-keyed coral / paper / dim.
//
// Performance (README.md rule 6): this shows in a round's buy phase, under body.al-training-active, while the pointer
// is free. The skin's rule is that nothing animates under body.al-training-active; the buy menu is the one exception:
// a single one-shot entry (≤ 250 ms in all, opacity + translate/scale only, stagger by column so at most 6 steps) and
// 100 ms hover nudges on the weapon picture. No backdrop-filter (openVaim's own blur(7px) is switched off), no blur,
// no animated shadows, nothing infinite. Hover changes colours instantly. "reduced" motion = a 120 ms fade, no
// movement; "off" and prefers-reduced-motion = nothing moves. The HUD and crosshair are never touched: every selector
// starts at .al-buy.
import { NOTCH, NOTCH_EDGE } from "@vaim-coach/ui-theme";
import { S, DISPLAY, EDGE, CORNERS, RULER, BOX } from "./base.js";

const B = `${S} .al-buy`;
/** Entry animations: full motion only (round or not, see header). */
const M = "html[data-vc-skin][data-vc-motion=full]:not(#vc):not(#es) body .al-buy";
const MR = "html[data-vc-skin][data-vc-motion=reduced]:not(#vc):not(#es) body .al-buy";

/** Column x of each tile column on openVaim's stage (BuyMenu `r`), for the entry stagger. Space escaped so minifyCss keeps it. */
const COLUMN_X = [20, 174, 379, 609, 832] as const;
const col = (x: number) => `[style*="left:\\20 ${x}px"]`;

/** VALORANT shop prices (decorative). Names as openVaim labels them (aria-label starts with the name). */
export const BUY_COSTS: Readonly<Record<string, number>> = {
  Classic: 0, Shorty: 150, Frenzy: 450, Ghost: 500, Sheriff: 800,
  Stinger: 1100, Spectre: 1600, Bucky: 850, Judge: 1850,
  Bulldog: 2050, Guardian: 2250, Phantom: 2900, Vandal: 2900,
  Marshal: 950, Outlaw: 2400, Operator: 4700, Ares: 1600, Odin: 3200,
  "Light armor": 400, "Heavy armor": 1000,
};

/** Credit mark (ring + bar), drawn as a tiny inline SVG. */
const CREDIT = `url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 10 10'%3E%3Ccircle cx='5' cy='5' r='3.9' fill='none' stroke='%23ece8e1' stroke-width='1.3'/%3E%3Cpath d='M5 2.6v4.8' stroke='%23ece8e1' stroke-width='1.3'/%3E%3C/svg%3E")`;

const E = "var(--vc-ease)";
const CAPS = (px: number, em: number, w = 600) => `font-size:${px}px!important;font-weight:${w}!important;letter-spacing:${em}em!important;text-transform:uppercase!important`;
/** v2: numbers in the display face (fonts follow --es-head, see base.ts TYPE). */
const NUM = "--es-head:var(--vc-display);font-family:var(--vc-display)!important;font-weight:700!important;font-variant-numeric:tabular-nums";

const costRules = Object.entries(BUY_COSTS)
  .map(([name, c]) => `.al-buy-tile[aria-label^="${name}"]{--vc-buy-cost:"${c === 0 ? "FREE" : c.toLocaleString("en-US")}"}`)
  .join("\n");

export const BUY_CSS = `
${B}{--vc-n:8px;--es-head:var(--vc-font-cond);-webkit-backdrop-filter:none!important;backdrop-filter:none!important;
 background:linear-gradient(180deg,rgba(11,15,20,.9),rgba(15,25,35,.82) 45%,rgba(11,15,20,.92))!important;color:var(--vc-paper);
/* frame: flat navy scrim instead of openVaim's backdrop blur (a blur re-renders the scene every frame) */
/* v2 type: condensed caps everywhere (set on the root above), Barlow for sentences, display face for names and numbers */
:is(.al-buy-head,.al-buy-name,.al-buy-stat,.al-buy-chip,.al-buy-orig,.al-buy-dname,.al-buy-dcat,.al-buy-bar,.al-buy-bar b,.al-buy-kv,.al-buy-kv dd b,
 .al-buy-dmg th,.al-buy-dmg td,.al-buy-note,.al-buy-dfoot,.al-buy-foot,.al-buy-foot kbd,.al-buy-stat b){font-family:var(--es-head)!important}
:is(.al-buy-note,.al-buy-foot){--es-head:var(--vc-font)}
/* stage furniture: indexed edge label, Champions gold corners, tick ruler + coral tab under the grid */
.al-buy-stage::before{content:"";position:absolute;inset:-34px -14px -16px;pointer-events:none;padding:8px 0 0 34px;${EDGE("01 // ARSENAL  \\25AA  BUY PHASE  \\25AA  PICK \\B7  EQUIP \\B7  GO")};background:${CORNERS(46, 14)}}
.al-buy-stage::after{content:"";position:absolute;left:20px;right:6px;top:640px;height:10px;pointer-events:none;background:${BOX("var(--vc-coral)", "left 0 top 0", "44px 3px")},${RULER("right 0 top 0", "300px")}}
/* notched hairline frame, drawn with backgrounds so the cut corners keep their edge; follows each element's --vc-edge */
:is(.al-buy-tile,.al-buy-detail,.al-buy-foot kbd){--vc-buy-frame:${NOTCH_EDGE};clip-path:${NOTCH}!important;box-shadow:none!important;border-radius:0!important}

/* category titles: coral diamond, spaced caps, hairline run-out */
.al-buy-head{justify-content:flex-start!important;gap:10px!important;padding-left:0!important;${CAPS(11, 0.22)};color:var(--vc-paper-dim)!important;white-space:nowrap}
.al-buy-head::before{content:""!important;flex:none;width:4px!important;height:4px!important;background:var(--vc-coral)!important;rotate:45deg}
.al-buy-head::after{content:"";flex:1;height:1px;background:linear-gradient(90deg,var(--vc-line-2),transparent)}

/* tiles */
.al-buy-tile{--vc-edge:rgba(236,232,225,.13);--vc-fill:rgba(15,25,35,.74);
 background:var(--vc-buy-frame),linear-gradient(180deg,rgba(236,232,225,.035),transparent 55%),var(--vc-fill)!important;outline:none!important;transition:none!important}
.al-buy-tile::after{content:var(--vc-buy-cost,none)!important;position:absolute;top:auto!important;bottom:9px;right:11px;width:auto!important;height:auto!important;border:0!important;
 padding-left:13px;background:${CREDIT} 0 50%/9px 9px no-repeat;${NUM};font-size:13.5px;font-weight:600;line-height:15px;letter-spacing:.02em;color:var(--vc-paper)}
.al-buy-tile:is(:hover,:focus-visible){--vc-edge:rgba(236,232,225,.6);--vc-fill:rgba(31,45,58,.88)}
.al-buy-tile:is(:hover,:focus-visible) .al-buy-name{color:#fff!important}
.al-buy-tile:active{--vc-fill:rgba(236,232,225,.14)}
.al-buy-icon{opacity:.86;filter:none!important;transition:scale 100ms ${E},opacity 100ms linear}
.al-buy-tile:is(:hover,:focus-visible) .al-buy-icon{opacity:1;scale:1.05}
.al-buy-tile.is-gear .al-buy-icon{top:20%!important;height:38%!important}
/* armor tiles are narrow: the cost sits above the name */
.al-buy-tile.is-gear::after{right:auto!important;left:11px;bottom:29px}
.al-buy-name{left:11px!important;bottom:9px!important;${CAPS(12, 0.1)};line-height:15px!important;color:rgba(236,232,225,.9)!important}

/* equipped / in use: the gold "ready" card (gold frame, warm wash, chevron mark at the foot) */
.al-buy-tile.is-owned{--vc-edge:var(--vc-gold);
 background:var(--vc-buy-frame),linear-gradient(0deg,rgba(200,170,110,.24),rgba(200,170,110,.04) 70%),rgba(22,34,46,.92)!important}
.al-buy-tile.is-owned::before{content:"";position:absolute;left:50%;bottom:0;width:22px;height:7px;translate:-50% 0;background:var(--vc-gold);
 clip-path:polygon(0 100%,50% 0,100% 100%)}
.al-buy-tile.is-owned .al-buy-icon{opacity:1}
.al-buy-tile.is-owned .al-buy-name{color:var(--vc-gold)!important}
.al-buy-chips{top:9px!important;left:11px!important;gap:4px}
.al-buy-chip{padding:0 6px!important;${CAPS(10, 0.12, 700)};line-height:16px!important;color:var(--vc-navy)!important;background:var(--vc-gold)!important}
.al-buy-orig{padding:0 6px!important;${CAPS(10, 0.12)};line-height:16px!important;color:var(--vc-paper)!important;background:rgba(11,15,20,.6)!important;
 box-shadow:inset 0 0 0 1px var(--vc-line-2)!important}

/* details panel */
.al-buy-detail{--vc-edge:var(--vc-line-2);padding:16px 12px 12px!important;background:var(--vc-buy-frame),linear-gradient(180deg,rgba(31,45,58,.9),rgba(15,25,35,.92) 38%)!important}
.al-buy-detail::before{left:12px!important;right:auto!important;width:28px;height:2px!important;top:0;background:var(--vc-coral)!important}
.al-buy-dname{${DISPLAY};font-size:42px!important;color:#fff!important}
.al-buy-dcat{margin:6px 0 4px!important;${CAPS(10, 0.22)};color:var(--vc-gold)!important}
.al-buy-dicon{height:66px!important;margin:6px 0 12px!important;filter:none!important;opacity:1;padding:8px 0;border-block:1px solid var(--vc-line)}
.al-buy-bars{gap:10px!important;margin:0 0 12px!important}
.al-buy-bar{grid-template-columns:1fr!important;gap:3px!important;${CAPS(9.5, 0.16, 500)};color:var(--vc-paper-dim)!important}
.al-buy-bar b{${NUM};font-size:15px!important;font-weight:600!important;letter-spacing:.01em!important;text-transform:none!important;color:var(--vc-paper)!important;line-height:1!important}
.al-buy-bar>i{height:2px!important;margin-top:2px;background:var(--vc-line)!important}
.al-buy-bar>i>i{background:var(--vc-paper)!important;transform-origin:0 50%}
.al-buy-kv{${CAPS(9.5, 0.16, 500)};color:var(--vc-paper-dim)!important;align-items:baseline;padding:8px 0;border-block:1px solid var(--vc-line);margin-bottom:10px!important}
.al-buy-kv dd{text-transform:none}
.al-buy-kv dd b{${NUM};font-size:15px!important;color:var(--vc-paper)}
/* damage by range: head coral, body paper, legs faint */
.al-buy-dmg{table-layout:fixed}
.al-buy-dmg th{${CAPS(8, 0.02, 600)};color:var(--vc-paper-faint)!important;padding-bottom:6px!important}
.al-buy-dmg th:first-child{width:40%}
.al-buy-dmg :is(th,td)+:is(th,td){padding-left:4px!important}
.al-buy-dmg thead th:nth-child(2){color:var(--vc-coral)!important}
.al-buy-dmg thead th:nth-child(3){color:var(--vc-paper)!important}
.al-buy-dmg td{${NUM};font-size:13px!important;border-top-color:var(--vc-line)!important;padding:5px 0!important}
.al-buy-dmg td:first-child{font-size:10px!important;font-weight:400!important;color:var(--vc-paper-dim)!important;white-space:nowrap}
.al-buy-dmg td.is-head{color:var(--vc-coral)!important;font-weight:700!important}
.al-buy-dmg td.is-leg{color:var(--vc-paper-faint)!important}
.al-buy-note{font-size:11px!important;line-height:1.45!important;color:var(--vc-paper-dim)!important}
.al-buy-dfoot{${CAPS(9.5, 0.16)};color:var(--vc-paper-dim)!important;border-top-color:var(--vc-line)!important}
.al-buy-dfoot.is-now{color:var(--vc-gold)!important}

/* footer */
.al-buy-line{background:linear-gradient(90deg,var(--vc-line-2),var(--vc-line) 60%,transparent)!important}
.al-buy-foot{font-size:12px!important;color:var(--vc-paper-dim)!important;letter-spacing:.02em}
.al-buy-foot.is-split{gap:32px}
.al-buy-foot.is-split>span{flex:1 1 0;min-width:0}
.al-buy-foot.is-split>span+span{text-align:right}
.al-buy-carry{${CAPS(11, 0.14)};color:var(--vc-gold)!important}
.al-buy-foot kbd{--vc-edge:var(--vc-line-2);--vc-n:4px;padding:0 6px!important;${NUM};font-size:11px!important;color:var(--vc-paper)!important;border:0!important;
 background:var(--vc-buy-frame),rgba(236,232,225,.06)}
.al-buy-foot.is-warn{${CAPS(12, 0.12)};color:var(--vc-coral)!important}

/* decorative costs */
${costRules}
}

/* ---- entry (one shot, ≤ 250 ms; allowed under body.al-training-active, see header) ---- */
@keyframes vc-buy-in{from{opacity:0}}
@keyframes vc-buy-rise{from{opacity:0;translate:0 10px}}
@keyframes vc-buy-left{from{opacity:0;translate:-8px 0}}
@keyframes vc-buy-right{from{opacity:0;translate:12px 0}}
@keyframes vc-buy-fill{from{scale:0 1}}
@media (prefers-reduced-motion:no-preference){
${M}{animation:vc-buy-in 120ms linear both;
 .al-buy-head{animation:vc-buy-left 150ms ${E} 30ms both}
 .al-buy-tile{animation:vc-buy-rise 130ms ${E} 30ms both}
 ${COLUMN_X.map((x, i) => `.al-buy-tile${col(x)}{animation-delay:${30 + i * 18}ms}`).join("\n ")}
 .al-buy-detail{animation:vc-buy-right 160ms ${E} 80ms both}
 .al-buy-bar>i>i{animation:vc-buy-fill 170ms ${E} 80ms both}
 :is(.al-buy-line,.al-buy-foot,.al-buy-stage::before,.al-buy-stage::after){animation:vc-buy-in 120ms linear 110ms both}
}
${MR}{animation:vc-buy-in 120ms linear both}
}
html[data-vc-skin]:is([data-vc-motion=off],[data-vc-motion=reduced]) .al-buy .al-buy-tile .al-buy-icon{transition:none!important;scale:none!important}
@media (prefers-reduced-motion:reduce){html[data-vc-skin] .al-buy .al-buy-tile .al-buy-icon{transition:none!important;scale:none!important}}
`;
