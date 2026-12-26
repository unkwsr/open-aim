// Collection screen (weapon tabs, skin grid, skin detail, variants, equip, buddies). Owner: skin-collection worker.
//
// openVaim draws Collection as `section.es-col` (fixed under the top bar) with four blocks: head, stage (hero render),
// info (name, variant label, swatches, equip/download/delete) and strip (weapon tabs + a horizontal tile row). The
// Buddies view reuses the same four blocks (stage = 3D canvas, info = goal box, strip = tabs + gun chips + tile row).
// The leaderboards page reuses `.es-col` too (`.es-col.es-lb`), so every rule here skips it.
//
// Layout (CSS only, like VALORANT's skin detail): head, info and strip become `display:contents`, so their children
// sit straight on one grid: left pane = breadcrumb + a 3-wide scrolling tile grid; right = weapon tabs on top, the
// skin title with a tier diamond, the hero render center stage on a lit navy backdrop, variants bottom-left, the
// chamfered EQUIP bottom-right. Nothing is hidden and nothing changes behaviour: the row still scrolls (vertically
// now; openVaim's sideways drag/wheel code bails out when there is no horizontal overflow, and its arrows only show
// with horizontal overflow).
//
// Motion: openVaim re-renders the whole page (innerHTML) on every click, while the <section> itself lives as long as
// Collection is open. So the section runs a stepped custom-property animation (--vc-col-fresh: 1 for the first
// FRESH_MS, then 0) and the "open" choreography (breadcrumb, tabs, tile cascade, backdrop) sits in
// `@container style(--vc-col-fresh: 1)`: it plays once per open, and later re-renders show those parts at rest
// (an animated custom property can't feed animation-* values, a style query can gate them). The per-skin parts (hero
// slide, title wipe, backdrop ring, swatch pop, equip wipe, selected-tile snap) play on every pick, like VALORANT.
// Only transform-family properties (translate/scale, which compose with hover `transform`), opacity and clip-path
// animate. Full motion only on the lobby page (never inside the in-round pause dialog); reduced = short fades;
// off and prefers-reduced-motion = none.
import { S } from "./base.js";

/** How long Collection counts as "just opened" (covers the longest open delay + duration below). */
export const FRESH_MS = 1400;

/** The page itself, never the leaderboards page that borrows its class. */
const COL = ".es-col:not(.es-lb)";
/** Full motion, lobby Collection only (the pause-dialog copy sits inside <dialog>, not straight under body). */
const M = `html[data-vc-skin][data-vc-motion=full]:not(#vc):not(#es) body:not(.al-training-active) > ${COL}`;
/** Full motion for one kind of pick (set by hooks/collection-overview.ts on the click that re-renders the page). */
const MP = (pick: "skin" | "variant" | "weapon") => M.replace("[data-vc-motion=full]", `[data-vc-motion=full][data-vc-col-pick=${pick}]`);
const MR = `html[data-vc-skin][data-vc-motion=reduced]:not(#vc):not(#es) body:not(.al-training-active) > ${COL}`;

const E = "var(--vc-ease)";
const SNAP = "var(--vc-ease-snap)";
/** Per-pick animation: plays on every render. */
const a = (name: string, ms: number, delay: number | string, ease = E) =>
  `animation:${name} ${ms}ms ${ease} ${typeof delay === "number" ? `${delay}ms` : delay} both`;
/** Tile cascade: diagonal (row + column), rows capped. */
const TILE_DELAY = "calc(240ms + (min(var(--vc-cr,0),8) + var(--vc-cc,0)) * 45ms)";

const CHAMFER = "polygon(10px 0,100% 0,100% calc(100% - 10px),calc(100% - 10px) 100%,0 100%,0 10px)";
const DIAMOND = "polygon(50% 0,100% 50%,50% 100%,0 50%)";
/** openVaim's base site forces `letter-spacing:normal`, button `text-transform:none`/`font-weight:600` (all !important). */
const SPACED = (px: number | string, em: number) => `font-size:${typeof px === "number" ? `${px}px` : px};font-weight:600!important;letter-spacing:${em}em!important;text-transform:uppercase!important`;
/** Four corner brackets from one border, masked to its corners (cheaper than eight gradients). */
const CORNERS = (c: string, w: number, len = 12) => `border:${w}px solid ${c};-webkit-mask:conic-gradient(at ${len}px ${len}px,#0000 75%,#000 0) 0 0/calc(100% - ${len}px) calc(100% - ${len}px);mask:conic-gradient(at ${len}px ${len}px,#0000 75%,#000 0) 0 0/calc(100% - ${len}px) calc(100% - ${len}px)`;
/** Diagonal cascade index for the 3-wide tile grid: row (capped) + column. */
const CASCADE = [
  ":nth-child(3n+2){--vc-cc:1}", ":nth-child(3n+3){--vc-cc:2}",
  ...[1, 2, 3, 4, 5, 6, 7, 8].map((r) => `:nth-child(n+${r * 3 + 1}){--vc-cr:${r}}`),
].map((r) => `&${r}`).join("");
/** Sibling index for short rows (tabs, swatches, chips), capped at 9. */
const IDX = [2, 3, 4, 5, 6, 7, 8, 9].map((n) => `&:nth-child(${n}){--vc-k:${n - 1}}`).join("") + "&:nth-child(n+10){--vc-k:9}";


/** Overview (hooks/collection-overview.ts): VALORANT's Collection screen in front of the page, and the detail chrome. */
const OV = "html[data-vc-skin]:not(#vc):not(#es) body > #vc-cov";
const OVM = `html[data-vc-skin][data-vc-motion=full]:not(#vc):not(#es) body:not(.al-training-active) > #vc-cov`;
const OVR = `html[data-vc-skin][data-vc-motion=reduced]:not(#vc):not(#es) body:not(.al-training-active) > #vc-cov`;
/** openVaim's page while the overview's detail chrome sits on it (back arrow, SKINS / BUDDIES, search). */
const CD = `html[data-vc-skin][data-aim-local][data-vc-cov=detail]:not(#vc):not(#es) body > ${COL}`;
const CDM = CD.replace("[data-vc-cov=detail]", "[data-vc-cov=detail][data-vc-motion=full]").replace("body >", "body:not(.al-training-active) >");
/** Overview delays: column, then row inside it; a return from the detail runs at under half the delay. */
const OD = (base: number, row = 48) => `calc((${base}ms + var(--vc-c,0) * 70ms${row ? ` + var(--vc-r,0) * ${row}ms` : ""}) * var(--vc-s,1))`;
/**
 * Detail geometry shared by the page (grid rows/columns) and the chrome laid over it (search box, bar), so the two
 * line up: --hd header band, --sh search row, --cx left margin, --cs left pane width, --gx stage inset.
 */
const GEOM = "--hd:clamp(64px,11.5vh,128px);--sh:clamp(36px,4.6vh,50px);--cx:clamp(22px,4.6vw,110px);--cs:calc(var(--cx) + clamp(240px,19.6vw,520px) + 16px);--gx:clamp(16px,1.8vw,44px)";
/** VALORANT's tier mark: a hollow down-pointing triangle. */
const TIER = "polygon(evenodd,0 0,100% 0,50% 92%,0 0,22% 13%,50% 66%,78% 13%,22% 13%)";
/** The lobby clip's slot shape: flat top, chevron bottom. */
const CHEV = "polygon(0 0,100% 0,100% calc(100% - var(--ch)),50% 100%,0 calc(100% - var(--ch)))";
const DISPLAY = "var(--vc-display)";
const COND = "var(--vc-font-cond)";
/** Big condensed display type (Big Shoulders Display 900, the showcase's headings). */
const BIG = (size: string, lh = 1) => `font-size:${size};line-height:${lh};font-family:${DISPLAY}!important;font-weight:900!important;letter-spacing:.01em!important;text-transform:uppercase!important`;

/** Navy backdrop with VALORANT's faint diagonal lines (overview and detail share it). */
const BACKDROP = `
  linear-gradient(128deg,transparent 0 38%,rgba(120,170,220,.05) 38% 38.07%,transparent 38.07% 71%,rgba(120,170,220,.04) 71% 71.06%,transparent 71.06%),
  linear-gradient(52deg,transparent 0 56%,rgba(120,170,220,.035) 56% 56.06%,transparent 56.06%),
  radial-gradient(ellipse 60% 60% at 60% 52%,rgba(70,120,170,.2),transparent 72%),
  radial-gradient(ellipse 100% 90% at 55% 35%,#172636,#101b26 58%,#0b131b)`;

const OVERVIEW_CSS = `
html[data-vc-skin][data-vc-cov]:not(#vc):not(#es){${GEOM};--vc-cov-bg:${BACKDROP}}
html[data-vc-skin][data-vc-cov=overview]:not(#vc):not(#es) body > ${COL}{display:none!important}

/* ---------- openVaim's detail under the chrome: VALORANT's skin screen ---------- */
${CD}{--cx:inherit;--cs:inherit;
 grid-template-columns:var(--cs) minmax(0,1fr) var(--ca);
 grid-template-rows:var(--hd) var(--sh) minmax(0,1fr) auto auto clamp(20px,4.4vh,60px);
 background:
linear-gradient(90deg,transparent calc(var(--cs) - 1px),rgba(236,232,225,.07) calc(var(--cs) - 1px) var(--cs),transparent var(--cs)),
radial-gradient(circle at calc(var(--cs) + (100% - var(--cs)) * .5) 47%,transparent 0 calc(min(30vw,40vh) - 1px),rgba(236,232,225,.07) calc(min(30vw,40vh) - 1px) min(30vw,40vh),transparent min(30vw,40vh)),var(--vc-cov-bg);
 /* the overview's chrome replaces openVaim's head and weapon tabs (same navigation: back to the overview, pick a gun) */
 .es-col-head,.es-col-strip > .es-col-tabs:not(.es-buddy-guns){display:none}
 .es-col-stage{grid-row:1 / 7;background:none;padding:calc(var(--hd) + var(--sh)) 5% clamp(110px,16vh,170px) 3%}
 .es-col-rail{grid-row:3 / 7}
 .es-col-rail::after{background:linear-gradient(0deg,#0c1620,rgba(12,22,32,0))}
 .es-col-strip > .es-col-row,.es-col-rail > .es-col-row{grid-row:3 / 7;gap:6px;padding:12px 16px 48px var(--cx);scrollbar-gutter:stable}
 .es-col-tile{aspect-ratio:1;background:linear-gradient(160deg,#1b2a38,#111c27 75%);box-shadow:inset 0 0 0 1px rgba(236,232,225,.09)}
 .es-col-tile img{top:0;height:100%;object-fit:cover;object-position:46% 50%}
 .es-col-tile span{position:absolute;width:1px;height:1px;padding:0;overflow:hidden;clip-path:inset(50%);white-space:nowrap;border:0}
 .es-col-tile i{left:5px;top:5px;padding:2px 4px 1px;font-size:8.5px}
 .es-col-tile.is-on{background:linear-gradient(160deg,#243445,#16222e 75%);box-shadow:inset 0 0 0 2px #fff,inset 0 0 0 3px rgba(15,25,35,.6)}
 .es-col-tile.is-on::before{inset:-1px;border-color:var(--vc-paper);opacity:0}
 .es-buddy-tile img{object-fit:contain;top:12%;height:64%}
 .es-buddy-guns{grid-column:2 / 4;grid-row:1;align-self:end;padding:0 var(--cx) 8px var(--gx)}
 /* title: tier mark + heavy name, level with the search box */
 .es-col-info > b{grid-row:2;align-self:center;margin:0 var(--cx) 0 var(--gx);gap:.24em;${BIG("clamp(30px,2.45vw,68px)", .9)};text-shadow:none!important}
 .es-col-info > b::before{width:.7em;height:.62em;background:linear-gradient(160deg,#5ff0c8,var(--vc-teal) 45%,#1d8e72);clip-path:${TIER}}
 .es-col-info > b::after{display:none}
 /* the gun's emblem behind the render, a faint hairline ring, the shuffle tile as the grid's first cell */
 &:not([data-view=buddies])::before{content:"";position:absolute;z-index:0;left:calc(var(--cs) + (100% - var(--cs)) * .5);top:47%;width:clamp(220px,20vw,560px);aspect-ratio:22 / 26;translate:-50% -50%;pointer-events:none;
  clip-path:polygon(0 0,40% 0,50% 14%,60% 0,100% 0,100% 30%,78% 62%,62% 62%,50% 100%,38% 62%,22% 62%,0 30%);background:linear-gradient(180deg,rgba(61,213,176,.13),rgba(61,213,176,.03))}
 &:not([data-view=buddies]) .es-col-row::before{content:"";aspect-ratio:1;cursor:pointer;box-shadow:inset 0 0 0 1px rgba(236,232,225,.09);
  background:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23ece8e1' stroke-width='2'%3E%3Cpath d='M3 7h4l10 10h4M3 17h4l3-3m4-4 3-3h4M18 4l3 3-3 3M18 14l3 3-3 3'/%3E%3C/svg%3E") 50%/38% no-repeat,linear-gradient(160deg,#1b2a38,#111c27 75%);
  transition:background-color var(--vc-t-fast) linear}
 &:not([data-view=buddies]) .es-col-row:hover::before{box-shadow:inset 0 0 0 1px rgba(200,170,110,.5)}
 /* LEVELS: openVaim skins have one level, shown as VALORANT shows a base level (English only) */
 .es-col-info:has(> .es-col-equip)::before,.es-col-info:has(> .es-col-equip)::after{grid-column:2;grid-row:3;align-self:end;justify-self:start;margin-left:var(--gx);position:relative;z-index:1}
 .es-col-info:has(> .es-col-equip)::after{content:"";width:clamp(110px,7vw,180px);height:clamp(16px,1.15vw,26px);margin-bottom:clamp(14px,2vh,24px);margin-left:calc(var(--gx) + 1px);
  clip-path:polygon(0 50%,7% 0,14% 50%,100% calc(50% - .5px),100% calc(50% + .5px),14% 50%,7% 100%);
  background:linear-gradient(90deg,var(--vc-teal) 14%,rgba(236,232,225,.3) 14%,transparent)}
 .es-col-info > small{grid-row:4;margin:0 var(--cx) 8px var(--gx);gap:8px;color:var(--vc-paper)}
 .es-col-info > small::before{width:10px;background:var(--vc-teal)}
 .es-col-swatches{margin:0 var(--cx) 0 var(--gx);gap:6px}
 .es-col-swatches button{width:clamp(34px,2.3vw,58px);height:clamp(34px,2.3vw,58px);clip-path:none!important}
 .es-col-swatches button.is-on{outline:2px solid var(--vc-teal);outline-offset:2px}
 .es-col-info > :is(.es-col-equip,.es-skin-download){width:clamp(170px,10.5vw,300px);height:clamp(40px,4.2vh,58px);clip-path:none!important;${BIG("clamp(19px,1.2vw,30px)")};letter-spacing:.05em!important;
  box-shadow:inset 0 0 0 3px var(--vc-paper),inset 0 0 0 4px rgba(15,25,35,.5)}
 .es-col-info > .es-col-equip.is-equipped{background:transparent;color:var(--vc-paper-dim);box-shadow:inset 0 0 0 1px var(--vc-line-2)}
 .es-col-info > .es-col-equip.is-equipped::before{content:none}
 &::after{left:var(--cs);bottom:clamp(60px,11vh,170px)}
}
html[data-vc-skin][data-aim-local][data-vc-cov=detail]:not([data-aim-lang]:not([data-aim-lang^=en])):not(#vc):not(#es) body > ${COL} .es-col-info:has(> .es-col-equip)::before{
 content:"Levels";margin-bottom:calc(clamp(14px,2vh,24px) + clamp(16px,1.15vw,26px) + 10px);${SPACED("clamp(11px,.62vw,15px)", .14)};color:var(--vc-paper)}

/* inspect: the chrome steps aside, the render takes the stage */
${CD}{.es-col-rail{transition:opacity 240ms linear}.es-col-hero{transition:transform 520ms ${E}}}
${CD.replace("[data-vc-cov=detail]", "[data-vc-cov=detail][data-vc-cov-inspect]")}{:is(.es-col-rail,.es-col-info > *),.es-col-info::before,.es-col-info::after,&::after{visibility:hidden!important}.es-col-hero{transform:translate(-4%,2%) scale(1.14)}}
html[data-vc-skin][data-vc-cov-inspect]:not(#vc) body > #vc-cov{:is(.vc-cov-search,.vc-cov-tabs,.vc-cov-kick,.vc-cov-chips,.vc-cov-deco,.vc-cov-star){visibility:hidden}}

/* ---------- the overview's own nodes ---------- */
${OV}{position:fixed;left:0;right:0;z-index:41;pointer-events:none;font-family:var(--vc-font);color:var(--vc-paper);
 --px:clamp(22px,5vw,120px);--gx2:clamp(14px,2.1vw,52px);--gg:clamp(6px,1.3vh,18px);--tg:clamp(6px,1.15vh,14px);--hh:clamp(30px,5.6vh,64px);
 /* detail chrome */
 .vc-cov-bar,.vc-cov-search{display:none}
 &[data-mode=detail] .vc-cov-bar{display:flex}
 &[data-mode=detail] .vc-cov-search{display:flex}
 &[data-mode=detail] .vc-cov-view{pointer-events:none}
 .vc-cov-bar{position:absolute;z-index:2;left:calc(var(--cx) - 8px);top:clamp(4px,1vh,12px);height:clamp(36px,5vh,52px);align-items:center;gap:10px;pointer-events:auto}
 .vc-cov-back{position:relative;display:grid;place-items:center;width:34px;height:34px;margin:0;padding:0;border:0;background:transparent;color:var(--vc-paper);cursor:pointer;transition:color var(--vc-t-fast) linear,translate var(--vc-t) ${E}}
 .vc-cov-back:hover,.vc-cov-back:focus-visible{color:var(--vc-coral);translate:-3px 0;outline:0}
 .vc-cov-arrow{position:relative;width:16px;height:2px;background:currentColor}
 .vc-cov-arrow::before{content:"";position:absolute;left:0;top:-4px;width:8px;height:8px;border:solid currentColor;border-width:0 0 2px 2px;transform:rotate(45deg);transform-origin:0 100%;translate:0 -1px}
 .vc-cov-where{display:inline-flex;align-items:center;gap:10px;${SPACED("clamp(11px,.66vw,16px)", .12)};color:var(--vc-paper-dim);white-space:nowrap}
 .vc-cov-where::before{content:"";width:1px;height:14px;background:var(--vc-line-2)}
 .vc-cov-tabs{display:flex;gap:4px;margin-left:clamp(28px,5.4vw,140px)}
 .vc-cov-tabs[data-buddies="0"] .vc-cov-tab[data-tab=buddies]{display:none}
 .vc-cov-tab{position:relative;margin:0;padding:9px clamp(12px,1.2vw,26px) 10px;border:0;background:transparent;cursor:pointer;color:var(--vc-paper-dim);${SPACED("clamp(11px,.66vw,16px)", .12)};font-family:inherit;
  transition:color var(--vc-t-fast) linear}
 .vc-cov-tab::after{content:"";position:absolute;left:8px;right:8px;bottom:0;height:3px;background:var(--vc-paper);clip-path:polygon(4px 0,100% 0,calc(100% - 4px) 100%,0 100%);scale:0 1;transition:scale var(--vc-t) ${E}}
 .vc-cov-tab:hover,.vc-cov-tab:focus-visible{color:var(--vc-paper);outline:0}
 .vc-cov-tab.is-on{color:var(--vc-paper)}
 .vc-cov-tab.is-on::after{scale:none}
 .vc-cov-search{position:absolute;z-index:2;left:var(--cx);top:var(--hd);width:calc(var(--cs) - var(--cx) - 16px);height:var(--sh);box-sizing:border-box;align-items:center;gap:10px;padding:0 12px;pointer-events:auto;cursor:text;
  background:rgba(11,19,27,.72);box-shadow:inset 0 0 0 1px var(--vc-line-2);transition:box-shadow var(--vc-t-fast) linear}
 .vc-cov-search:focus-within{box-shadow:inset 0 0 0 1px var(--vc-paper-dim),inset 0 -2px 0 var(--vc-coral)}
 .vc-cov-q-ico{position:relative;flex:none;width:11px;height:11px;margin:-3px 3px 0 0;border:2px solid var(--vc-paper-dim);border-radius:50%}
 .vc-cov-q-ico::after{content:"";position:absolute;right:-5px;bottom:-4px;width:6px;height:2px;background:var(--vc-paper-dim);rotate:45deg}
 .vc-cov-q{flex:1;min-width:0;height:100%;margin:0;padding:0;border:0;outline:0;background:transparent;color:var(--vc-paper);font:500 clamp(13px,.72vw,17px) var(--vc-font);letter-spacing:.02em}
 .vc-cov-q::placeholder{color:var(--vc-paper-faint)}
 .vc-cov-q::-webkit-search-cancel-button{display:none}
 &[data-empty] .vc-cov-search::after{content:"No skins match";position:absolute;left:0;top:calc(100% + 16px);${SPACED(11, .16)};color:var(--vc-paper-faint);pointer-events:none}
 /* ESC hint (both modes), detail furniture (detail only) */
 .vc-cov-esc{position:absolute;z-index:2;right:var(--px);top:clamp(10px,1.7vh,24px);display:flex;align-items:center;gap:9px;font-family:${COND}!important;${SPACED("clamp(9px,.5vw,13px)", .2)};color:var(--vc-paper-faint)}
 .vc-kbd{font-size:clamp(9px,.48vw,12px);letter-spacing:.08em}
 .vc-cov-deco,.vc-cov-kick,.vc-cov-chips,.vc-cov-act{display:none}
 &[data-mode=detail]{
  .vc-cov-kick,.vc-cov-chips,.vc-cov-act{display:flex}
  .vc-cov-deco{display:block}
  .vc-cov-act[hidden]{display:none}
 }
 .vc-cov-deco{position:absolute;inset:0 0 0 var(--cs);z-index:0;
  .vc-trace{--vc-trace-c:rgba(110,96,255,.6);--vc-tw:1.5px}
  .vc-trace::after{width:6px;height:6px}
  .vc-cov-tr1{left:12%;top:30%;width:14%;height:15%}
  .vc-cov-tr2{right:11%;bottom:19%;width:13%;height:14%;scale:-1 1}
 }
 .vc-cov-ruler{position:absolute;left:var(--gx);right:var(--cx);bottom:clamp(8px,1.4vh,20px);color:rgba(236,232,225,.13)}
 .vc-cov-kick{position:absolute;z-index:2;left:calc(var(--cs) + var(--gx));top:calc(var(--hd) - clamp(14px,2.2vh,26px));
  .vc-edge-label{color:var(--vc-paper-dim);font-size:clamp(9px,.5vw,13px);font-family:${COND}!important;letter-spacing:.42em!important;b{font-family:${DISPLAY}!important}}
  .vc-edge-label > b{color:var(--vc-teal)}
 }
 .vc-cov-chips{position:absolute;z-index:2;left:calc(var(--cs) + var(--gx) + clamp(28px,2.4vw,64px));top:calc(var(--hd) + var(--sh) + 2px);gap:6px;
  .vc-chip{height:clamp(18px,2vh,24px);font-size:clamp(9px,.48vw,12px);font-family:${COND}!important;letter-spacing:.16em!important}
 }
 .vc-cov-act{position:absolute;z-index:2;gap:8px;pointer-events:auto}
 .vc-cov-inspect{display:flex;align-items:center;gap:9px;margin:0;padding:0 14px;border:0;cursor:pointer;color:var(--vc-paper-dim);background:rgba(15,25,35,.7);box-shadow:inset 0 0 0 1px var(--vc-line-2);
  font-family:${COND}!important;${SPACED("clamp(10px,.56vw,14px)", .2)};transition:color var(--vc-t-fast) linear,box-shadow var(--vc-t-fast) linear}
 .vc-cov-inspect:hover,.vc-cov-inspect:focus-visible,.vc-cov-inspect[aria-pressed=true]{color:var(--vc-paper);box-shadow:inset 0 0 0 1px var(--vc-paper-dim);outline:0}
 .vc-cov-eye{width:14px;height:8px;border:1.5px solid currentColor;border-radius:50%/60%;background:radial-gradient(circle,currentColor 2px,transparent 2.5px)}
 .vc-cov-star{display:grid;place-items:center;aspect-ratio:1;height:100%;color:var(--vc-paper-faint);background:rgba(15,25,35,.7);box-shadow:inset 0 0 0 1px var(--vc-line-2);font-size:clamp(16px,1vw,24px)}
 .vc-cov-star::before{content:"\\2605"}
 .vc-cov-star.is-on{color:var(--vc-gold)}
}
${OV}{
& .vc-cov-view{position:absolute;inset:0;pointer-events:auto;display:flex;flex-direction:column;overflow:hidden;
 background:var(--vc-cov-bg);
 &.is-leaving{pointer-events:none}
}
& .vc-cov-head{display:flex;align-items:center;justify-content:space-between;gap:20px;height:clamp(30px,4.6vh,52px);padding:0 var(--px)}
& .vc-cov-crumb{display:inline-flex;align-items:center;gap:11px;font-family:${COND}!important;${SPACED("clamp(12px,.72vw,18px)", .18)};color:var(--vc-paper-dim)}
& .vc-cov-crumb::before{content:"";width:6px;height:8px;background:currentColor;clip-path:polygon(0 0,100% 50%,0 100%)}
& .vc-cov-foot{flex:none;display:flex;align-items:center;gap:clamp(14px,1.4vw,32px);height:clamp(28px,4vh,52px);padding:0 var(--px) clamp(4px,1vh,14px);color:var(--vc-paper-faint)}
& .vc-cov-foot .vc-ruler{flex:1;color:rgba(236,232,225,.16)}
& .vc-cov-foot .vc-edge-label{color:var(--vc-paper-faint);font-size:clamp(9px,.5vw,13px);font-family:${COND}!important;letter-spacing:.42em!important;b{font-family:${DISPLAY}!important}}
& .vc-cov-meta{color:var(--vc-paper-dim)!important;b{color:var(--vc-coral)}}
& .vc-cov-grid{flex:1;min-height:0;box-sizing:border-box;width:min(100% - 2 * var(--px),2400px);margin:0 auto;padding:0 0 clamp(16px,3.6vh,52px);counter-reset:vc-h;
 display:grid;grid-template-columns:repeat(5,minmax(0,1fr));column-gap:var(--gx2)}
& .vc-cov-col{display:flex;flex-direction:column;gap:var(--gg);min-width:0;min-height:0}
& .vc-cov-group{display:flex;flex-direction:column;gap:var(--tg);min-width:0;min-height:0;flex:var(--vc-n,1) 1 calc(var(--hh) + var(--vc-n,1) * var(--tg))}
& .vc-cov-h{position:relative;flex:none;display:flex;align-items:center;justify-content:center;height:var(--hh);margin:0;padding:0 0 2px;box-sizing:border-box;
 ${BIG("clamp(20px,1.62vw,46px)")};color:var(--vc-paper);white-space:nowrap}

/* tiles */
& .vc-cov-tile{--tc:#7d8794;position:relative;display:block;flex:1 1 0;min-height:clamp(44px,6.4vh,64px);width:100%;margin:0;padding:0;border:0;overflow:hidden;cursor:pointer;text-align:left;color:var(--vc-paper-faint);font-family:inherit;
 background:linear-gradient(155deg,rgba(255,255,255,.06),transparent 45%),linear-gradient(180deg,#2c303d,#232733);
 box-shadow:inset 0 0 0 1px rgba(236,232,225,.1);
 transition:translate var(--vc-t) ${E},color var(--vc-t-fast) linear,box-shadow var(--vc-t-fast) linear}
& .vc-cov-tile::before{content:"";position:absolute;inset:3px;z-index:3;pointer-events:none;${CORNERS("var(--vc-gold)", 1.5)};opacity:0;scale:1.05;transition:opacity var(--vc-t-fast) linear,scale var(--vc-t) ${E}}
& .vc-cov-tile::after{content:"";position:absolute;inset:0;z-index:0;pointer-events:none;background:linear-gradient(100deg,rgba(61,213,176,.5),rgba(61,213,176,.16) 70%,rgba(61,213,176,.08));clip-path:inset(0 100% 0 0)}
& .vc-cov-img{position:absolute;z-index:1;left:7%;top:9%;width:86%;height:66%;object-fit:contain;pointer-events:none;transition:scale var(--vc-t-slow) ${E},translate var(--vc-t-slow) ${E}}
& .vc-cov-img.is-hold{opacity:0!important}
& .vc-cov-name{position:absolute;z-index:2;left:clamp(8px,.5vw,14px);bottom:clamp(7px,1vh,13px);max-width:calc(100% - 56px);overflow:hidden;text-overflow:ellipsis;white-space:nowrap;
 font-family:${COND}!important;${SPACED("clamp(9px,.52vw,13px)", .2)};color:inherit;transition:color var(--vc-t-fast) linear}
/* collection depth: corner flag + diamond in the tier colour, index number on hover */
& .vc-cov-tile[data-tier="1"]{--tc:var(--vc-teal)}& .vc-cov-tile[data-tier="2"]{--tc:#5b6cff}& .vc-cov-tile[data-tier="3"]{--tc:#a35cff}& .vc-cov-tile[data-tier="4"]{--tc:#f2a33a}
& .vc-cov-flag{position:absolute;z-index:2;left:0;top:0;width:clamp(10px,.72vw,18px);aspect-ratio:1;background:var(--tc);clip-path:polygon(0 0,100% 0,0 100%)}
& .vc-cov-idx{position:absolute;z-index:2;right:clamp(8px,.6vw,14px);top:clamp(6px,.9vh,12px);${BIG("clamp(10px,.62vw,15px)")};letter-spacing:.06em!important;opacity:0;transition:opacity var(--vc-t-fast) linear}
& .vc-cov-skin{position:absolute;z-index:2;left:clamp(14px,1vw,24px);top:7px;font-family:${COND}!important;max-width:calc(100% - 20px);overflow:hidden;text-overflow:ellipsis;white-space:nowrap;
 ${SPACED("clamp(8px,.46vw,12px)", .14)};color:var(--vc-gold);opacity:0;translate:0 -4px;transition:opacity var(--vc-t-fast) linear,translate var(--vc-t) ${E}}
& .vc-cov-count{position:absolute;z-index:2;right:clamp(8px,.6vw,14px);bottom:clamp(6px,.9vh,12px);display:flex;align-items:center;gap:7px;font:700 clamp(9px,.52vw,13px)/1 ${COND};font-family:${COND}!important;letter-spacing:.06em!important;color:var(--vc-paper-faint);font-variant-numeric:tabular-nums}
& .vc-cov-count::after{content:"";width:clamp(9px,.6vw,15px);aspect-ratio:1;background:var(--tc);clip-path:${DIAMOND}}
/* VALORANT's tile foot: a brighter segment on the bottom edge */
& .vc-cov-rule{position:absolute;z-index:2;left:26%;right:26%;bottom:0;height:2px;background:rgba(236,232,225,.24);transform-origin:center}
& .vc-cov-edge{position:absolute;z-index:2;left:0;right:0;bottom:0;height:2px;background:var(--vc-coral);scale:0 1;transform-origin:left;transition:scale var(--vc-t) ${E}}
& .vc-cov-sweep{position:absolute;z-index:2;inset:0;pointer-events:none;background:linear-gradient(105deg,transparent 30%,rgba(255,255,255,.13) 48%,rgba(255,255,255,.04) 56%,transparent 70%);translate:-100% 0}
& button.vc-cov-tile:hover,& button.vc-cov-tile:focus-visible{translate:0 -3px;color:var(--vc-paper);box-shadow:inset 0 0 0 1px rgba(200,170,110,.45);outline:0;
 &::before{opacity:1;scale:none}
 .vc-cov-img{scale:1.07;translate:-1.5% 0}
 .vc-cov-edge{scale:none}
 .vc-cov-skin{opacity:.9;translate:none}
 .vc-cov-count,.vc-cov-idx{color:var(--vc-paper);opacity:1}
 .vc-cov-sweep{translate:100% 0;transition:translate 760ms ${E}}
}
& button.vc-cov-tile:active{translate:0 -1px;scale:.985}
& .vc-cov-tile.is-launch{color:#fff;&::after{clip-path:inset(0)}&::before{opacity:1;scale:none;border:2px solid #fff}}
& .vc-cov-tile.is-locked{cursor:default;color:var(--vc-paper-faint);
 background:repeating-linear-gradient(135deg,rgba(236,232,225,.02) 0 1px,transparent 1px 9px),rgba(11,19,27,.42);box-shadow:inset 0 0 0 1px rgba(236,232,225,.05)}
& .vc-cov-tile.is-locked .vc-cov-name{left:0;right:0;bottom:auto;top:50%;max-width:none;translate:0 -50%;text-align:center;${BIG("clamp(28px,2.6vw,72px)")};letter-spacing:.04em!important;color:transparent;-webkit-text-stroke:1px rgba(236,232,225,.16)!important}
& .vc-cov-tile.is-locked .vc-cov-rule{background:rgba(236,232,225,.08)}
& .vc-cov-lock{position:absolute;left:clamp(10px,.7vw,16px);bottom:clamp(10px,1.3vh,16px);width:10px;height:8px;border:1.5px solid rgba(236,232,225,.22);border-radius:1px;box-shadow:0 -3.5px 0 -1.5px rgba(236,232,225,.22)}

/* right column: the buddies card (the lobby clip's chevron slot) and the loadout wheel (VALORANT's expressions wheel) */
& .vc-cov-card{--ch:clamp(22px,4vh,52px);--vc-chev:var(--ch);position:relative;flex:1 1 0;min-height:150px;width:min(100%,clamp(150px,10.2vw,280px));align-self:center;margin:clamp(8px,1.2vh,16px) 0 0;padding:0;border:0;background:none;cursor:pointer;color:#fff;font-family:inherit;
 transition:translate var(--vc-t) ${E}}
& .vc-cov-card-body{position:absolute;inset:0;clip-path:${CHEV};background:var(--vc-paper)}
& .vc-cov-card-art{--ch:calc(var(--vc-chev) - 3px);position:absolute;inset:3px;overflow:hidden;clip-path:${CHEV};
 background:radial-gradient(ellipse 70% 40% at 50% 36%,rgba(61,213,176,.4),transparent 70%),linear-gradient(170deg,#2c2156,#4a2780 52%,#2a1a4f)}
& .vc-cov-charm{position:absolute;left:50%;top:22%;width:clamp(44px,3.6vw,100px);aspect-ratio:1;translate:-50% 0;clip-path:${DIAMOND};background:linear-gradient(135deg,var(--vc-coral) 10%,var(--vc-violet) 60%,var(--vc-indigo));transition:scale var(--vc-t-slow) ${E}}
& .vc-cov-charm::after{content:"";position:absolute;inset:28%;clip-path:${DIAMOND};background:rgba(20,14,40,.8)}
& .vc-cov-card-name{position:absolute;left:8%;right:4%;top:7%;${BIG("clamp(22px,1.9vw,54px)", .84)};text-align:left;rotate:-5deg;transform-origin:0 0;text-shadow:0 2px 0 rgba(20,10,40,.6)!important}
& .vc-cov-card-sub{position:absolute;left:8%;top:47%;padding:3px 8px;font-family:${COND}!important;${SPACED("clamp(8px,.46vw,11px)", .16)};color:var(--vc-navy);background:var(--vc-teal);clip-path:var(--vc-slant);rotate:-5deg;transform-origin:0 0}
& .vc-cov-card-band{position:absolute;left:0;right:0;top:60%;height:15%;display:grid;place-items:center;background:#0f1923;box-shadow:inset 0 2px 0 var(--vc-teal);${BIG("clamp(14px,1.05vw,28px)")}}
& .vc-cov-card-chev{position:absolute;left:50%;bottom:calc(var(--vc-chev) * .45);width:44%;height:clamp(12px,2vh,24px);translate:-50% 0;background:var(--vc-gold);clip-path:polygon(0 0,16% 0,50% 62%,84% 0,100% 0,50% 100%)}
& .vc-cov-hex{position:absolute;z-index:2;left:50%;top:-10px;translate:-50% 0;min-width:44px;height:20px;font-size:11px}
& .vc-cov-card:hover,& .vc-cov-card:focus-visible{translate:0 -4px;outline:0;.vc-cov-charm{scale:1.1}.vc-cov-sweep{translate:100% 0;transition:translate 760ms ${E}}}
& .vc-cov-card.is-launch{translate:0 -4px}
& .vc-cov-stats{align-items:center;container-type:size}
& .vc-cov-wheel{--wd:max(60px,min(92cqw,100cqh - var(--hh) - var(--tg) * 2 - 34px));position:relative;flex:none;width:var(--wd);height:var(--wd);border-radius:50%;box-shadow:inset 0 0 0 1px rgba(236,232,225,.3),inset 0 0 0 calc(var(--wd) * .17) rgba(255,255,255,.02);
 background:linear-gradient(45deg,transparent calc(50% - .5px),rgba(236,232,225,.22) 0 calc(50% + .5px),transparent 0),linear-gradient(-45deg,transparent calc(50% - .5px),rgba(236,232,225,.22) 0 calc(50% + .5px),transparent 0)}
& .vc-cov-wheel::before{content:"";position:absolute;inset:5px;border-radius:50%;background:var(--vc-wheel);
 -webkit-mask:radial-gradient(farthest-side,transparent calc(100% - 9px),#000 calc(100% - 8px));mask:radial-gradient(farthest-side,transparent calc(100% - 9px),#000 calc(100% - 8px))}
& .vc-cov-wheel::after{content:"";position:absolute;inset:33%;border-radius:50%;background:#1a1f2b;box-shadow:inset 0 0 0 1px rgba(236,232,225,.3)}
& .vc-cov-wheel-mid{position:absolute;z-index:1;inset:33%;display:flex;flex-direction:column;align-items:center;justify-content:center;line-height:1;
 b{${BIG("clamp(22px,2vw,52px)")};color:var(--vc-paper)}
 span{margin-top:2px;${SPACED("clamp(8px,.44vw,11px)", .14)};color:var(--vc-paper-faint)}
}
& .vc-cov-note{flex:none;max-width:100%;margin:0;text-align:center;font-size:clamp(10px,.52vw,13px);letter-spacing:.02em!important;line-height:1.35;color:var(--vc-paper-faint)}
}
html[data-vc-skin]:not(#vc):not(#es) body > .vc-cov-ghost{position:fixed;z-index:42;margin:0;pointer-events:none;transform-origin:0 0;will-change:transform;contain:layout style;
 img{position:absolute;inset:0;width:100%;height:100%;object-fit:contain;margin:0}
 .vc-cov-ghost-sh{filter:drop-shadow(0 26px 30px rgba(0,0,0,.55))}
}
html[data-vc-skin]:not(#vc):not(#es) body > .vc-cov-streak{position:fixed;z-index:43;height:2px;margin-top:-1px;pointer-events:none;transform-origin:left center;
 background:linear-gradient(90deg,transparent,rgba(255,255,255,.9) 40%,var(--vc-coral) 60%,transparent)}

/* overview motion, in layers like the lobby clip: headings wipe in and their ticks grow; each tile's frame wipes open,
   its render slides into the slot behind a light sweep, then the label fades and the foot segment grows; the buddies
   card (the slot shape) rises last, then the wheel */
${OVM}{
 .vc-cov-view.is-return{--vc-s:.4}
 .vc-cov-crumb{${a("vc-col-left", 460, 60)}}
 .vc-cov-meta{${a("vc-fade", 500, 360, "linear")}}
 .vc-cov-h{${a("vc-col-wipe", 480, OD(80, 0), SNAP)}}
 .vc-cov-h::before{${a("vc-fade", 400, OD(360, 0), "linear")}}
 .vc-cov-h::after{${a("vc-col-grow", 520, OD(300, 0), SNAP)}}
 .vc-cov-tile{${a("vc-cov-frame", 520, OD(150), SNAP)}}
 /* openVaim forces clip-path:none on buttons: the gun tiles unfold from the top instead */
 button.vc-cov-tile{transform-origin:50% 0;${a("vc-cov-unfold", 520, OD(150), SNAP)}}
 .vc-cov-flag{${a("vc-flash", 420, OD(480), SNAP)}}
 .vc-cov-count::after{${a("vc-pop", 380, OD(520), SNAP)}}
 .vc-cov-foot{${a("vc-fade", 400, "calc(var(--vc-s,1) * 500ms)", "linear")}}
 .vc-cov-foot .vc-ruler{${a("vc-draw", 1000, "calc(var(--vc-s,1) * 560ms)", SNAP)}}
 .vc-cov-esc{${a("vc-fade", 400, 300, "linear")}}
 .vc-cov-card{${a("vc-fade", 120, "calc(var(--vc-s,1) * 600ms)", "linear")}}
 .vc-cov-card-body{${a("vc-tip", 640, "calc(var(--vc-s,1) * 620ms)", "var(--vc-ease-drop,cubic-bezier(.2,.9,.3,1.2))")}}
 .vc-cov-hex{${a("vc-flash", 420, "calc(var(--vc-s,1) * 1180ms)", SNAP)}}
 .vc-cov-img{animation:vc-cov-slot 700ms ${E} ${OD(260)} both}
 .vc-cov-sweep{animation:vc-cov-sweep 900ms ${E} ${OD(330)} backwards}
 :is(.vc-cov-name,.vc-cov-count,.vc-cov-lock){${a("vc-fade", 360, OD(400), "linear")}}
 .vc-cov-rule{${a("vc-col-grow", 460, OD(420), SNAP)}}
 .vc-cov-charm{${a("vc-col-pop", 480, "calc(var(--vc-s,1) * 900ms)", SNAP)}}
 :is(.vc-cov-card-name,.vc-cov-card-sub){${a("vc-col-rise", 420, "calc(var(--vc-s,1) * 980ms)")}}
 .vc-cov-card-chev{${a("vc-col-grow", 420, "calc(var(--vc-s,1) * 1080ms)", SNAP)}}
 .vc-cov-wheel{${a("vc-cov-wheel", 640, "calc(var(--vc-s,1) * 760ms)")}}
 .vc-cov-wheel-mid{${a("vc-fade", 400, "calc(var(--vc-s,1) * 1100ms)", "linear")}}
 .vc-cov-note{${a("vc-fade", 400, "calc(var(--vc-s,1) * 1200ms)", "linear")}}
 /* the tile the render flies home to is already there: it doesn't play its entrance */
 button.vc-cov-tile.is-dock,.is-dock :is(.vc-cov-img,.vc-cov-sweep,.vc-cov-name,.vc-cov-count,.vc-cov-flag,.vc-cov-rule),.is-dock .vc-cov-count::after{animation:none}
 .is-leaving .vc-cov-tile:not(.is-launch){scale:.97;transition:scale 300ms ${E}}
 .vc-cov-tile.is-launch::after{animation:vc-cov-wash 240ms ${SNAP} both}
 /* detail chrome: arrow slides in, crumb fades, tabs drop, the search box wipes open */
 &[data-mode=detail]{
  .vc-cov-back{${a("vc-col-left", 420, 120)}}
  .vc-cov-where{${a("vc-fade", 360, 220, "linear")}}
  .vc-cov-tab{${a("vc-col-drop", 380, "calc(200ms + var(--vc-k,0) * 60ms)")}}
  .vc-cov-tab + .vc-cov-tab{--vc-k:1}
  .vc-cov-tab.is-on::after{${a("vc-col-grow", 420, 420, SNAP)}}
  .vc-cov-search{${a("vc-cov-frame", 480, 160, SNAP)}}
  /* the stage furniture follows the flight: kicker, chips flash in one by one, traces draw, INSPECT / star slide in */
  .vc-cov-kick{${a("vc-col-left", 420, 380)}}
  .vc-chip{${a("vc-flash", 380, "calc(480ms + var(--vc-k,0) * 80ms)", SNAP)}}
  .vc-trace{${a("vc-wipe-down", 620, 520, SNAP)}}
  .vc-trace::after{${a("vc-pop", 300, 1000, SNAP)}}
  .vc-cov-ruler{${a("vc-draw", 900, 360, SNAP)}}
  .vc-cov-act > *{${a("vc-from-right", 420, "calc(560ms + var(--vc-k,0) * 70ms)")}}
  .vc-cov-star{--vc-k:1}
 }
}
${OVR} :is(.vc-cov-head,.vc-cov-grid,.vc-cov-bar,.vc-cov-search){animation:vc-fade 180ms linear both}
/* the detail's tiles, title and controls when opened from the overview: the page's own open choreography, re-timed
   so it follows the render's flight onto the stage */
${CDM}{
 .es-col-info > b{animation-delay:300ms}
 .es-col-info:has(> .es-col-equip)::before{${a("vc-fade", 360, 420, "linear")}}
 .es-col-info:has(> .es-col-equip)::after{transform-origin:0 50%;${a("vc-grow-x", 520, 480, SNAP)}}
 .es-col-info > :is(.es-col-equip,.es-skin-download){${a("vc-strip", 620, 420, SNAP)}}
 .es-col-info > b::before{${a("vc-lock", 600, 260)}}
}
@container style(--vc-col-fresh: 1){${CDM}::before{${a("vc-settle", 900, 200)}}}
html[data-vc-skin][data-vc-motion=off] body > #vc-cov *{transition:none!important}
@media (prefers-reduced-motion:reduce){
 html[data-vc-skin] body > #vc-cov,html[data-vc-skin] body > #vc-cov *,html[data-vc-skin] body > #vc-cov ::before,html[data-vc-skin] body > #vc-cov ::after{animation:none!important;transition:none!important}
}
@keyframes vc-cov-frame{from{clip-path:inset(0 100% 0 0)}to{clip-path:inset(0)}}
@keyframes vc-cov-slot{from{opacity:0;translate:-18% 0}40%{opacity:1}to{opacity:1;translate:none}}
@keyframes vc-cov-sweep{from{translate:0 0}to{translate:200% 0}}
@keyframes vc-cov-unfold{from{opacity:0;transform:scaleY(.08)}35%{opacity:1}to{opacity:1;transform:none}}
@keyframes vc-cov-wheel{from{opacity:0;scale:.82}to{opacity:1;scale:none}}
@keyframes vc-cov-wash{from{clip-path:inset(0 100% 0 0)}to{clip-path:inset(0)}}
`;

export const COLLECTION_CSS = `
@property --vc-col-fresh{syntax:"<number>";inherits:true;initial-value:0}

${S} ${COL}{
--cs:clamp(300px,27vw,640px);--cx:clamp(20px,2.2vw,48px);--ca:clamp(220px,16vw,340px);
display:grid;grid-template-columns:var(--cs) minmax(0,1fr) var(--ca);
grid-template-rows:auto auto minmax(0,1fr) auto auto clamp(18px,3.2vh,44px);
background:linear-gradient(90deg,#0b141c 0,#0d1721 calc(var(--cs) - 1px),rgba(236,232,225,.1) calc(var(--cs) - 1px),rgba(236,232,225,.1) var(--cs),transparent var(--cs)),var(--vc-navy);
color:var(--vc-paper);font-family:var(--vc-font);
> *,.es-col-info > *,.es-col-strip > *{position:relative;z-index:1}

/* ---------- left pane: breadcrumb ---------- */
.es-col-head{grid-column:1;grid-row:1;align-self:end;display:flex;flex-wrap:wrap;align-items:baseline;gap:4px 10px;padding:20px var(--cx) 14px;min-width:0}
.es-col-kicker{${SPACED("clamp(12px,.62vw,16px)", .2)};color:var(--vc-paper-dim);gap:10px}
.es-col-kicker::before{width:3px;height:13px;background:var(--vc-coral);transform:skewX(-16deg)}
.es-col-head h1{margin:0;${SPACED("clamp(13px,.68vw,17px)", .16)};color:var(--vc-paper);display:flex;align-items:baseline;gap:10px;line-height:1}
.es-col-head h1::before{content:"";align-self:center;width:1px;height:13px;background:var(--vc-line-2)}
.es-col-head p{flex-basis:100%;margin:2px 0 0;font-size:clamp(12px,.55vw,14px);letter-spacing:.03em!important;color:var(--vc-paper-faint);overflow:hidden;text-overflow:ellipsis;white-space:nowrap}

/* ---------- top: weapon tabs as category tabs ---------- */
.es-col-strip,.es-col-info{display:contents}
.es-col-strip > .es-col-tabs:not(.es-buddy-guns){grid-column:2 / 4;grid-row:1;align-self:end;display:flex;flex-wrap:nowrap;gap:2px;margin:0;padding:26px var(--cx) 0;overflow-x:auto;overflow-y:hidden;scrollbar-width:none;
 box-shadow:inset 0 -1px 0 var(--vc-line);
 button{position:relative;flex:none;padding:12px 14px 13px;background:transparent;color:var(--vc-paper-dim);${SPACED("clamp(13px,.7vw,18px)", .1)};
  transition:color var(--vc-t-fast) linear,background-color var(--vc-t) ${E}}
 button::after{content:"";position:absolute;left:10px;right:10px;bottom:0;height:2px;background:var(--vc-coral);transform:scaleX(0);opacity:0;transition:transform var(--vc-t) ${E},opacity var(--vc-t) ${E}}
 button:hover{color:var(--vc-paper);background:linear-gradient(0deg,rgba(236,232,225,.06),transparent 80%)}
 button:hover::after{transform:scaleX(.3);opacity:.55}
 button.is-on{background:linear-gradient(0deg,rgba(255,70,85,.12),transparent 85%);color:#fff}
 button.is-on::after{transform:none;opacity:1}
 button:is([data-weapon=vandal],[data-weapon=operator],[data-weapon=melee]){margin-left:14px}
 .es-col-buddies-tab{margin-left:22px}
 .es-col-buddies-tab::before{content:"";position:absolute;left:-12px;top:10px;bottom:10px;width:1px;background:var(--vc-line-2)}
}

/* ---------- left pane: skin grid ---------- */
.es-col-rail{grid-column:1;grid-row:2 / 7;min-height:0;display:flex;flex-direction:column}
.es-col-rail::before{display:none}
.es-col-rail::after{top:auto;left:0;right:0;bottom:0;width:auto;height:56px;opacity:1;background:linear-gradient(0deg,#0c151e,rgba(12,21,30,0))}
.es-col-arrow{display:none}
.es-col-strip > .es-col-row,.es-col-rail > .es-col-row{grid-column:1;grid-row:3 / 7;min-height:0;
 display:grid;grid-template-columns:repeat(3,minmax(0,1fr));grid-auto-rows:max-content;align-content:start;gap:8px;
 overflow-x:hidden;overflow-y:auto;scrollbar-width:thin;scrollbar-color:rgba(236,232,225,.22) transparent;
 padding:6px calc(var(--cx) - 6px) 48px var(--cx);cursor:default;user-select:none}
.es-col-rail > .es-col-row{flex:1}

.es-col-tile{width:auto;height:auto;aspect-ratio:1 / .9;overflow:hidden;padding:0;
 background:linear-gradient(155deg,#1d2c3a,#121d28 70%);box-shadow:inset 0 0 0 1px rgba(236,232,225,.1);color:var(--vc-paper-dim);
 transition:transform var(--vc-t) ${E},background-color var(--vc-t-fast) linear,box-shadow var(--vc-t-fast) linear,color var(--vc-t-fast) linear;
 ${CASCADE}
 img{left:0;right:0;top:7%;width:100%;height:68%;object-fit:cover;object-position:44% 52%;transition:transform var(--vc-t-slow) ${E};transform-origin:50% 55%}
 span{left:0;right:0;bottom:0;padding:16px 8px 0;border-bottom:7px solid rgba(12,20,28,.92);font-size:clamp(11px,.52vw,14px);font-weight:600;letter-spacing:.03em!important;line-height:1.15;color:inherit;white-space:normal;display:-webkit-box;-webkit-line-clamp:2;-webkit-box-orient:vertical;background:linear-gradient(0deg,rgba(12,20,28,.92) 40%,rgba(12,20,28,0))}
 i{left:7px;top:7px;padding:3px 5px 2px;font-size:9px;letter-spacing:.14em!important;color:var(--vc-paper);background:rgba(10,18,25,.78);box-shadow:inset 0 0 0 1px var(--vc-line)}
 &::before{content:"";position:absolute;inset:4px;z-index:2;pointer-events:none;${CORNERS("var(--vc-gold)", 1.5, 11)};opacity:0;transform:scale(1.08);
  transition:opacity var(--vc-t-fast) linear,transform var(--vc-t) ${E}}
 &:hover{transform:translateY(-3px)!important;color:var(--vc-paper);background:linear-gradient(155deg,#25384a,#16232f 70%);box-shadow:inset 0 0 0 1px rgba(200,170,110,.4),0 10px 18px -10px rgba(0,0,0,.8)}
 &:hover img{transform:scale(1.07)}
 &:hover::before{opacity:1;transform:none}
 &:active{transform:translateY(-1px) scale(.98)!important}
 &.is-on{color:#fff;background:linear-gradient(155deg,rgba(61,213,176,.24),rgba(61,213,176,.05) 60%,#121d28);box-shadow:inset 0 0 0 2px var(--vc-teal),inset 0 0 22px rgba(61,213,176,.16)}
 &.is-on::before{border:2px solid #fff;inset:-1px;opacity:1;transform:none}
 &.is-eq::after{content:"\\2605";right:7px;top:5px;font-size:13px;line-height:1;letter-spacing:0!important;color:var(--vc-gold);text-shadow:0 1px 2px rgba(0,0,0,.8)!important}
 &.es-buddy-tile img{object-fit:contain;left:18%;right:auto;top:10%;width:64%;height:62%}
 &.es-buddy-tile .es-buddy-lock{top:6px;right:6px;left:auto;${SPACED(9, .12)};font-style:normal;background:rgba(10,18,25,.85);border:0;box-shadow:inset 0 0 0 1px var(--vc-line-2);color:var(--vc-paper-dim)}
 &.is-locked:hover{transform:none!important}
 &.is-locked::before{display:none}
 i.es-skin-badge{color:var(--vc-teal);background:rgba(10,18,25,.86)}
}
.es-buddy-guns{grid-column:1;grid-row:2;display:flex;flex-wrap:wrap;gap:4px;margin:0;padding:4px var(--cx) 10px;
 button{padding:6px 10px;background:rgba(236,232,225,.04);box-shadow:inset 0 0 0 1px var(--vc-line);color:var(--vc-paper-dim);${SPACED(11, .1)};clip-path:var(--vc-chamfer-sm)!important;
  transition:background-color var(--vc-t-fast) linear,color var(--vc-t-fast) linear}
 button:hover{color:var(--vc-paper);background:rgba(236,232,225,.09)}
 button.is-on{background:var(--vc-paper);color:var(--vc-navy);box-shadow:none}
}

/* ---------- stage: lit navy backdrop, hero render ---------- */
.es-col-stage{grid-column:2 / 4;grid-row:1 / 7;z-index:auto;overflow:hidden;padding:clamp(120px,17vh,190px) 5% clamp(120px,17vh,180px) 4%;
 background:
  linear-gradient(118deg,transparent 0 31%,rgba(236,232,225,.035) 31% 31.15%,transparent 31.15% 64%,rgba(236,232,225,.03) 64% 64.1%,transparent 64.1%),
  radial-gradient(ellipse 52% 46% at 55% 50%,rgba(70,110,150,.28),transparent 70%),
  radial-gradient(ellipse 90% 70% at 60% 40%,#1a2b3c,#121f2b 55%,#0c151d);
 /* light streak: sweeps across the stage once per pick (no ring, nothing rotates) */
 &::before{content:"";position:absolute;z-index:2;left:0;top:12%;width:60%;height:76%;pointer-events:none;opacity:0;
  mask-image:linear-gradient(180deg,transparent,#000 35%,#000 65%,transparent);
  background:linear-gradient(100deg,transparent 20%,rgba(236,232,225,.05) 42%,rgba(255,255,255,.16) 50%,rgba(236,232,225,.05) 58%,transparent 80%);transform:skewX(-14deg)}
 &::after{content:"";position:absolute;left:18%;right:12%;bottom:15%;height:14%;background:radial-gradient(ellipse at 50% 50%,rgba(0,0,0,.45),transparent 70%);pointer-events:none}
}
/* the weapon's name, huge and outlined, behind the render (set by hooks/collection-overview.ts) */
&::after{content:var(--vc-col-weapon,"");position:absolute;z-index:0;left:var(--cs);right:0;bottom:clamp(70px,13vh,190px);overflow:hidden;pointer-events:none;
 text-align:center;white-space:nowrap;font:900 clamp(120px,13vw,360px)/.8 ${DISPLAY};letter-spacing:.02em!important;text-transform:uppercase;
 color:transparent;-webkit-text-stroke:1px rgba(236,232,225,.09)!important;background:linear-gradient(180deg,rgba(236,232,225,.035),transparent 70%);-webkit-background-clip:text;background-clip:text}
.es-col-hero{position:relative;z-index:1;width:min(100%,58vw,1100px);height:auto;filter:drop-shadow(0 26px 30px rgba(0,0,0,.55))}
.es-buddy-canvas{position:relative;z-index:1}
/* sidearms and knives sit smaller on stage, like the game's own detail view */
&:has(.es-col-row:is([data-weapon=ghost],[data-weapon=sheriff],[data-weapon=melee])) .es-col-hero{width:min(100%,38vw,760px)}

/* ---------- title (skin name) with a tier diamond ---------- */
.es-col-info > b{grid-column:2;grid-row:2;align-self:start;display:flex;align-items:center;gap:.36em;margin:clamp(14px,2.6vh,30px) var(--cx) 0;min-width:0;
 font-size:clamp(26px,2.4vw,64px);font-weight:700!important;line-height:1;letter-spacing:.015em!important;font-stretch:condensed;text-transform:uppercase;color:var(--vc-paper);text-shadow:0 2px 14px rgba(0,0,0,.45)!important}
.es-col-info > b::before{content:"";flex:none;width:.6em;height:.6em;background:linear-gradient(135deg,var(--vc-coral) 20%,var(--vc-violet));clip-path:${DIAMOND};box-shadow:none}
.es-col-info > b::after{content:"";position:absolute;left:0;bottom:-12px;width:min(160px,40%);height:1px;background:linear-gradient(90deg,var(--vc-gold),transparent)}

/* ---------- variants (bottom left) ---------- */
.es-col-info > small{grid-column:2;grid-row:4;align-self:end;display:flex;align-items:center;gap:10px;margin:0 var(--cx) 10px;${SPACED("clamp(12px,.6vw,16px)", .18)};color:var(--vc-paper-dim)}
.es-col-info > small::before{content:"";width:18px;height:1px;background:var(--vc-gold)}
.es-col-swatches{grid-column:2;grid-row:5;align-self:center;justify-self:start;justify-content:flex-start;gap:8px;margin:0 var(--cx);
 button{position:relative;width:clamp(36px,2.1vw,54px);height:clamp(36px,2.1vw,54px);box-shadow:inset 0 0 0 1px rgba(255,255,255,.2),inset 0 -10px 14px rgba(0,0,0,.28);outline:0;
  transition:transform var(--vc-t) ${E},box-shadow var(--vc-t-fast) linear;${IDX}}
 button:hover{transform:translateY(-3px)!important}
 button.is-on{outline:2px solid var(--vc-teal);outline-offset:3px;box-shadow:inset 0 0 0 1px rgba(255,255,255,.35)}
 button.is-on::after{content:"";position:absolute;right:-6px;bottom:-6px;width:10px;height:10px;background:var(--vc-teal);clip-path:${DIAMOND}}
 .es-col-variant-text{min-width:64px;width:auto;height:clamp(36px,2.1vw,54px);padding:0 14px;background:rgba(236,232,225,.05);color:var(--vc-paper-dim);${SPACED(12, .12)};clip-path:var(--vc-chamfer-sm)!important;box-shadow:inset 0 0 0 1px var(--vc-line-2)}
 .es-col-variant-text:hover{color:var(--vc-paper)}
 .es-col-variant-text.is-on{outline:0;color:var(--vc-navy);background:var(--vc-teal);box-shadow:none}
 .es-col-variant-text.is-on::after{display:none}
}

/* ---------- actions (bottom right) ---------- */
.es-col-info > :is(.es-col-equip,.es-skin-download){grid-column:3;grid-row:5;align-self:center;justify-self:end;position:relative;overflow:hidden;width:calc(var(--ca) - var(--cx));height:clamp(46px,3.6vh,62px);margin:0 var(--cx) 0 0;
 display:flex;align-items:center;justify-content:center;gap:10px;clip-path:${CHAMFER}!important;background:var(--vc-paper);color:var(--vc-navy);${SPACED("clamp(15px,.8vw,20px)", .18)};font-weight:700!important;
 box-shadow:inset 0 0 0 1px #fff,inset 0 0 0 3px var(--vc-paper),inset 0 0 0 4px rgba(15,25,35,.35);
 transition:background-color var(--vc-t-fast) linear,color var(--vc-t-fast) linear,transform var(--vc-t-fast) ${E}}
.es-col-info > :is(.es-col-equip,.es-skin-download)::after{content:"";position:absolute;top:0;bottom:0;left:0;width:40%;background:linear-gradient(100deg,transparent,rgba(255,255,255,.55),transparent);transform:translateX(-130%) skewX(-18deg);transition:transform 0s;pointer-events:none}
.es-col-info > :is(.es-col-equip,.es-skin-download):hover:not(:disabled){background:#fff;color:var(--vc-navy)}
.es-col-info > :is(.es-col-equip,.es-skin-download):hover:not(:disabled)::after{transform:translateX(330%) skewX(-18deg);transition:transform .65s ${E}}
.es-col-info > :is(.es-col-equip,.es-skin-download):active:not(:disabled){transform:scale(.97)!important}
.es-col-info > .es-col-equip.is-equipped{background:rgba(61,213,176,.1);color:var(--vc-teal);box-shadow:inset 0 0 0 1px rgba(61,213,176,.55)}
.es-col-info > .es-col-equip.is-equipped::before{content:"\\2605";font-size:16px;letter-spacing:0!important;color:var(--vc-gold)}
.es-col-info > .es-skin-download{background:var(--vc-coral);color:#fff;box-shadow:inset 0 -3px 0 rgba(0,0,0,.16)}
.es-col-info > .es-skin-download:hover:not(:disabled){background:#ff5f6c;color:#fff}
.es-col-info > .es-buddy-all{width:auto;min-width:calc(var(--ca) - var(--cx));padding:0 22px;${SPACED(13, .12)};font-weight:700!important}
.es-col-info > .es-skin-delete{grid-column:3;grid-row:4;align-self:end;justify-self:end;width:calc(var(--ca) - var(--cx));min-height:34px;margin:0 var(--cx) 8px 0;
 background:transparent;border:0;box-shadow:inset 0 0 0 1px var(--vc-line-2);color:var(--vc-paper-dim);${SPACED(11, .14)};clip-path:var(--vc-chamfer-sm)!important;
 transition:background-color var(--vc-t-fast) linear,color var(--vc-t-fast) linear,box-shadow var(--vc-t-fast) linear}
.es-col-info > .es-skin-delete:hover:not(:disabled){color:var(--vc-coral);box-shadow:inset 0 0 0 1px var(--vc-coral)}
.es-col-info > .es-skin-delete.is-armed{background:var(--vc-coral);color:#fff;box-shadow:none}
.es-buddy-goal{grid-column:3;grid-row:3;align-self:end;justify-self:end;width:calc(var(--ca) - var(--cx));box-sizing:border-box;margin:0 var(--cx) 14px 0;padding:14px 16px;
 background:rgba(15,25,35,.9);border:0;box-shadow:inset 0 0 0 1px var(--vc-line),inset 0 2px 0 var(--vc-coral);
 b{${SPACED(12, .18)};color:var(--vc-paper)}
 span{font-size:12.5px;color:var(--vc-paper-dim)}
 em{color:var(--vc-gold);font-size:12px}
}
.es-skin-status{grid-column:3;grid-row:2;align-self:start;justify-self:end;max-width:calc(var(--ca) - var(--cx));margin:clamp(14px,2.6vh,30px) var(--cx) 0 0;padding:0;
 ${SPACED(11, .12)};line-height:1.5;color:var(--vc-paper-dim)}
.es-skin-transfer progress{accent-color:var(--vc-teal)}
.es-skin-status button{background:transparent;border:0;box-shadow:inset 0 0 0 1px var(--vc-line-2);color:var(--vc-paper);clip-path:var(--vc-chamfer-sm)!important;${SPACED(11, .12)}}
.es-skin-status button:hover{color:var(--vc-coral);box-shadow:inset 0 0 0 1px var(--vc-coral)}
.es-round-back{position:absolute;z-index:3;background:var(--vc-navy-2);border:0;box-shadow:inset 0 0 0 1px var(--vc-line-2);clip-path:var(--vc-chamfer-sm)!important;${SPACED(13, .12)}}
.es-round-back:hover{background:var(--vc-navy-3);box-shadow:inset 0 0 0 1px var(--vc-coral)}

@media (max-height:760px){
 .es-col-head{padding-top:12px;padding-bottom:10px}
 .es-col-strip > .es-col-tabs:not(.es-buddy-guns){padding-top:22px}
 .es-col-strip > .es-col-tabs:not(.es-buddy-guns) button{padding-block:10px 11px}
 .es-col-info > b{font-size:clamp(24px,2.2vw,40px)}
 .es-col-info > :is(.es-col-equip,.es-skin-download){height:42px}
 .es-col-swatches button{width:32px;height:32px}
 .es-col-swatches .es-col-variant-text{height:32px}
}
}

/* ---------- motion: full ---------- */
${M}{
${a("vc-col-fresh", FRESH_MS, 0, "steps(1,end)")},vc-fade 260ms linear both;
/* every pick */
.es-col-tile.is-on{${a("vc-col-snap", 300, 0, SNAP)}}
.es-col-tile.is-on::before{${a("vc-col-bracket", 320, 40, SNAP)}}
.es-col-stage::before{${a("vc-col-streak", 760, 120, "cubic-bezier(.45,0,.2,1)")}}
.es-col-stage::after{${a("vc-fade", 700, 200, "linear")}}
.es-col-hero,.es-buddy-canvas{${a("vc-col-hero", 720, 80)}}
.es-col-info > b{${a("vc-col-wipe", 560, 140, SNAP)}}
.es-col-info > b::after{transform-origin:left;${a("vc-col-grow", 600, 420)}}
.es-col-info > small{${a("vc-col-rise", 420, 260)}}
.es-col-swatches button{${a("vc-col-pop", 380, "calc(320ms + var(--vc-k,0) * 55ms)", SNAP)}}
.es-col-info > :is(.es-col-equip,.es-skin-download){${a("vc-strip", 600, 300, SNAP)}}
.es-col-info > .es-skin-delete,.es-buddy-goal,.es-skin-status{${a("vc-col-rise", 420, 380)}}
/* only while just opened: a style query on the stepped property (an animated custom property can't feed animation-* values directly) */
@container style(--vc-col-fresh: 1){
 .es-col-head{${a("vc-col-left", 520, 120)}}
 .es-col-strip > .es-col-tabs:not(.es-buddy-guns) button{${a("vc-col-drop", 420, "calc(160ms + var(--vc-k,0) * 40ms)")};${IDX}}
 .es-col-strip > .es-col-tabs:not(.es-buddy-guns) button::before{${a("vc-fade", 400, "calc(420ms + var(--vc-k,0) * 40ms)", "linear")}}
 .es-buddy-guns button{${a("vc-col-drop", 360, "calc(200ms + var(--vc-k,0) * 30ms)")};${IDX}}
 .es-col-tile{${a("vc-col-tile", 460, TILE_DELAY)}}
 .es-col-tile.is-on{animation:vc-col-tile 460ms ${E} ${TILE_DELAY} both,vc-col-snap 300ms ${SNAP} calc(${TILE_DELAY} + 380ms) both}
 .es-col-rail::after{${a("vc-fade", 600, 500, "linear")}}
 .es-col-stage{${a("vc-fade", 420, 0, "linear")}}
 &::after{${a("vc-col-name", 900, 120)}}
}
}
/* opened from the overview: the overview is the backdrop, so the page doesn't fade in over the lobby */
html[data-vc-skin][data-vc-motion=full][data-vc-cov]:not(#vc):not(#es) body:not(.al-training-active) > ${COL}{${a("vc-col-fresh", FRESH_MS, 0, "steps(1,end)")}}
/* variant pick: the name stays, the render is wiped in left to right with a band of the variant's colour */
${MP("variant")}{
.es-col-hero{${a("vc-col-colorwipe", 560, 0, SNAP)}}
.es-col-stage::before{background:linear-gradient(100deg,transparent 22%,color-mix(in srgb,var(--vc-col-pick,#ece8e1) 30%,transparent) 44%,color-mix(in srgb,var(--vc-col-pick,#ece8e1) 70%,#fff) 50%,color-mix(in srgb,var(--vc-col-pick,#ece8e1) 30%,transparent) 56%,transparent 78%);${a("vc-col-band", 560, 0, SNAP)}}
:is(.es-col-info > b,.es-col-info > b::after,.es-col-info > small,.es-col-swatches button:not(.is-on),.es-col-info > :is(.es-col-equip,.es-skin-download),.es-col-info > .es-skin-delete,.es-skin-status,.es-col-stage::after){animation:none}
.es-col-swatches button.is-on{${a("vc-col-snap", 300, 0, SNAP)}}
}
/* weapon tab: the new gun rises onto the stage */
${MP("weapon")}{
.es-col-hero{${a("vc-col-hero-up", 640, 60)}}
}
/* reduced: one short fade per pick, nothing moves */
${MR}{animation:vc-fade 180ms linear both;
 :is(.es-col-hero,.es-buddy-canvas,.es-col-info > b){animation:vc-fade 180ms linear both}
}
html[data-vc-skin][data-vc-motion=off] ${COL} *{transition:none!important}
@media (prefers-reduced-motion:reduce){
 html[data-vc-skin] ${COL},html[data-vc-skin] ${COL} *,html[data-vc-skin] ${COL} ::before,html[data-vc-skin] ${COL} ::after{animation:none!important;transition:none!important}
}

${OVERVIEW_CSS}
@keyframes vc-col-fresh{from{--vc-col-fresh:1}to{--vc-col-fresh:0}}
@keyframes vc-col-left{from{opacity:0;translate:-28px 0}to{opacity:1;translate:none}}
@keyframes vc-col-drop{from{opacity:0;translate:0 -12px}to{opacity:1;translate:none}}
@keyframes vc-col-rise{from{opacity:0;translate:0 12px}to{opacity:1;translate:none}}
@keyframes vc-col-tile{from{opacity:0;translate:-14px 18px;scale:.92}60%{opacity:1}to{opacity:1;translate:none;scale:none}}
@keyframes vc-col-snap{0%{scale:.92}55%{scale:1.035}100%{scale:none}}
@keyframes vc-col-bracket{from{opacity:0;scale:1.25}to{opacity:1;scale:none}}
@keyframes vc-col-name{from{opacity:0;translate:0 18%;scale:1.04}to{opacity:1;translate:none;scale:none}}
@keyframes vc-col-streak{from{opacity:0;translate:-60% 0}30%{opacity:1}to{opacity:0;translate:190% 0}}
@keyframes vc-col-hero{from{opacity:0;translate:6% 0;scale:.96}30%{opacity:1}to{opacity:1;translate:none;scale:none}}
@keyframes vc-col-hero-up{from{opacity:0;translate:0 5%;scale:.97}to{opacity:1;translate:none;scale:none}}
@keyframes vc-col-colorwipe{from{clip-path:polygon(0 0,0 0,-12% 100%,-12% 100%)}to{clip-path:polygon(0 0,112% 0,100% 100%,-12% 100%)}}
@keyframes vc-col-band{from{opacity:0;translate:-40% 0}25%{opacity:.9}to{opacity:0;translate:170% 0}}
@keyframes vc-col-wipe{from{clip-path:polygon(0 0,0 0,-20% 100%,-20% 100%)}to{clip-path:polygon(0 0,120% 0,100% 100%,-20% 100%)}}
@keyframes vc-col-grow{from{scale:0 1}to{scale:none}}
@keyframes vc-col-pop{from{opacity:0;scale:.4;rotate:-45deg}to{opacity:1;scale:none;rotate:none}}
`;
