// Coach screen and Coach-button styles on top of the shared theme v2 (tokens, kit, decor). Static and small:
// only transform/opacity/clip-path animate, the intro is one-shot (gated on [data-intro]), nothing runs while hidden.
// Two variants of the host-page guard: the stock game needs id-weight !important rules; a native v2 page (which ships
// the theme itself) only needs Coach's font families set through the page's own font variable (hooks/native.ts).
import { minifyCss, NOTCH, WIPE } from "@vaim-coach/ui-theme";
import { ensureTheme } from "../theme.js";
import { nativeUi, nativeFontRule, nativeCapsRule } from "../hooks/native.js";
import { NATIVE_BUTTON_CSS } from "../hooks/lobby-button.js";

export const STYLE_ID = "vc-style";

type Family = "display" | "cond" | "body";
const FAMILY: Record<Family, string> = { display: "--vc-display", cond: "--vc-font-cond", body: "--vc-font" };
/** Coach's own surfaces (the native guard is scoped to them, so the page's own v2 screens are never touched). */
const SURFACES = ".vc-cp,.vc-rp,.vc-coach-btn";
/**
 * Host-page guard. A page may force font-family / weight / letter-spacing / text-transform and button clip-path /
 * radius on every element with !important at id weight. Coach surfaces take their look back with three id-weight
 * :is() and !important. `root` = the surface's root class (the Coach button is not inside a .vc-root).
 */
export function guard(sel: string, decls: string, root = ".vc-root"): string {
  const r = `:is(#vc-g,${root})`;
  const body = decls.split(";").filter(Boolean).map((d) => `${d}!important`).join(";");
  return `${r}${r}${r} :is(${sel}){${body}}`;
}
export function typeRule(sel: string, family: Family, weight: number, spacing: string, root = ".vc-root"): string {
  return guard(sel, `font-family:var(${FAMILY[family]});font-weight:${weight};letter-spacing:${spacing}`, root);
}
/** One type role: selector, family, weight, letter-spacing, surface root (stock guard only). */
export type TypeSpec = readonly [sel: string, family: Family, weight: number, spacing: string, root?: string];
/** The type guard for a list of roles: id-weight rules for the stock game, one font variable per role on a native page. */
export function typeRules(specs: readonly TypeSpec[], native: boolean): string {
  return specs.map(([sel, family, weight, spacing, root]) =>
    native ? nativeFontRule(sel, FAMILY[family], SURFACES, spacing) : typeRule(sel, family, weight, spacing, root)).join("");
}

const CB = ":is(#vc-g,.vc-coach-btn):is(#vc-g,.vc-coach-btn):is(#vc-g,.vc-coach-btn)";
const R3 = ":is(#vc-g,.vc-root):is(#vc-g,.vc-root):is(#vc-g,.vc-root)";
/** The kit and decor classes the panel and the Replays screen draw, as ui-theme defines them. */
const KIT_TYPES: readonly TypeSpec[] = [
  [".vc-title", "display", 900, ".005em"],
  [".vc-label", "cond", 600, ".22em"],
  [".vc-chip,.vc-badge,.vc-kbd", "cond", 600, ".16em"],
  [".vc-btn,.vc-btn *,.vc-btn-primary,.vc-btn-primary *", "cond", 600, ".1em"],
  [".vc-btn-text,.vc-btn-text *", "cond", 600, ".08em"],
];
/** The panel's own type. */
const PANEL_TYPES: readonly TypeSpec[] = [
  [".vc-cp-map,.vc-cp-score,.vc-cp-say,.vc-cp-say b", "display", 900, ".005em"],
  [".vc-cp-tag,.vc-cp-close b,.vc-cp-steps li,.vc-cp-bars b", "cond", 600, ".04em"],
];
/** Buttons whose labels are spaced caps. */
const CAPS = ".vc-btn,.vc-btn-primary,.vc-btn-text";
/** The secondary buttons' notch also clips their hover wipe (a host page may drop clip-path on every button). */
const BTN_CLIP = guard(".vc-btn:not(.vc-btn-primary)", `clip-path:${NOTCH}`);
/** Base family for everything in a surface, the kit and decor classes as ui-theme defines them, and button shapes. */
export const GUARD_CSS = [
  `${R3},${R3} *{font-family:var(--vc-font)!important}`,
  guard("button", "border-radius:0"),
  guard(CAPS, "text-transform:uppercase"),
  BTN_CLIP,
  typeRules(KIT_TYPES, false),
].join("");
/** The stock game also styles the top bar's buttons (the Coach button sits in that bar). */
const STOCK_ONLY = [
  typeRules(PANEL_TYPES, false),
  `${CB}{font-family:var(--vc-display)!important;font-weight:900!important;font-size:19px!important;letter-spacing:.03em!important;text-transform:uppercase!important;border-radius:0!important;clip-path:none!important}`,
  `${CB}{color:var(--vc-paper)!important;background:none!important;box-shadow:none!important}`,
  `${CB}:is(:hover,.is-on){color:var(--vc-navy)!important}`,
  typeRule(".vc-badge", "cond", 600, ".04em", ".vc-coach-btn"),
  guard(".vc-coach-label", "display:inline;font-family:var(--vc-display);font-weight:900;letter-spacing:.03em;font-size:19px;text-transform:uppercase;color:inherit", ".vc-coach-btn"),
].join("");
/** A native v2 page: the font variable, letter-spacing and button caps on Coach's surfaces, nothing else. */
export const NATIVE_GUARD_CSS = nativeFontRule("", "--vc-font", SURFACES) + typeRules(KIT_TYPES, true) + typeRules(PANEL_TYPES, true)
  + nativeFontRule("", "--vc-font-cond", ".vc-coach-btn", ".12em") + nativeCapsRule(`${CAPS},.vc-coach-label`, SURFACES) + NATIVE_BUTTON_CSS
  + `:is(#vc-g,${SURFACES}) :is(.vc-btn:not(.vc-btn-primary)){clip-path:${NOTCH}!important}`;
/** Any page: the Coach button draws its own focus ring; the screen itself (focused on open) needs none. */
const FOCUS = `${CB}:focus-visible,:is(#vc-g,.vc-cp):is(#vc-g,.vc-cp):is(#vc-g,.vc-cp){outline:none!important}`;
const PART = (k: string, ms: number, at: number, ease = "var(--vc-ease)") => `animation:${k} ${ms}ms ${ease} calc(var(--vc-at,0ms) + ${at}ms) backwards`;

// Short names inside the sheets (the in-page bundle carries the templates as written).
const B = ".vc-coach-btn", CO = "var(--vc-coral)", PD = "var(--vc-paper-dim)", FC = "var(--vc-font-cond)", DI = "var(--vc-display)", BF = "var(--vc-font)",
  PA = "var(--vc-paper)", TE = "var(--vc-teal)", AM = "var(--vc-amber)", SN = "var(--vc-ease-snap)", LN = "var(--vc-line)",
  OFF = "html[data-vc-motion=off] ", RED = "html[data-vc-motion=reduced] ", UP = "text-transform:uppercase", NW = "white-space:nowrap";
/** The Coach button on any page: status dot (what Coach is doing) and the count of clips to review. */
const BUTTON_CSS = `
${B} .vc-coach-ico{flex:none;color:${CO}}
${B} .vc-coach-st{display:none;width:7px;height:7px;flex:none;transform:rotate(45deg);background:${TE}}
${B}[data-state] .vc-coach-st{display:block}
${B}:is([data-state=analyzing],[data-state=connecting]) .vc-coach-st{background:${AM};animation:vc-pulse 1.2s ease-in-out infinite}
${B}[data-state=offline] .vc-coach-st{background:${CO}}
body.al-training-active .vc-coach-st{animation:none!important}
${B} .vc-badge[hidden]{display:none}
${OFF}${B},${OFF}${B} *,${OFF}${B}::before,${OFF}${B}::after,${OFF}.vc-coach-bg::before,${OFF}.vc-coach-bg::after{animation:none!important;transition:none!important}
`;
/**
 * In the stock top bar: a slanted dark tab with the coral caret. Hover, layered like the kit's .vc-btn: paper wipe
 * behind a slanted coral edge, the foot line draws out, gold ticks close in, the caret tilts. Press = squeeze; open = paper.
 */
const STOCK_BUTTON = minifyCss(`${BUTTON_CSS}
@keyframes vc-badge-pop{0%{transform:scale(.4)}55%{transform:scale(1.35)}to{transform:none}}
${B}{position:relative;isolation:isolate;display:inline-flex!important;align-items:center;gap:8px;height:34px;margin:0 10px 0 4px;padding:0 18px 0 14px!important;border:0!important;cursor:pointer;transition:scale 90ms var(--vc-ease)}
${B} .vc-coach-bg{position:absolute;inset:0;z-index:-1;background:#1b222d;clip-path:polygon(10px 0,100% 0,calc(100% - 10px) 100%,0 100%);box-shadow:inset 0 0 0 1px rgba(236,232,225,.14)}
${B} .vc-coach-bg::before{content:"";position:absolute;top:0;bottom:0;left:0;width:calc(100% + 56px);background:${WIPE};transform:translate3d(-100%,0,0);transition:transform 420ms var(--vc-ease)}
${B} .vc-coach-bg::after{content:"";position:absolute;left:10px;right:10px;bottom:0;height:2px;background:${CO};transform-origin:left center;transform:scaleX(.4);transition:transform 520ms ${SN}}
${B}::before,${B}::after{content:"";position:absolute;width:7px;height:7px;pointer-events:none;opacity:0;transition:opacity var(--vc-t) var(--vc-ease),translate var(--vc-t) var(--vc-ease)}
${B}::before{top:-4px;right:-3px;box-shadow:inset -1px 1px 0 var(--vc-gold);translate:-4px 4px}
${B}::after{bottom:-4px;left:-3px;box-shadow:inset 1px -1px 0 var(--vc-gold);translate:4px -4px}
${B}:is(:hover,:focus-visible)::before,${B}:is(:hover,:focus-visible)::after{opacity:1;translate:none}
${B}:is(:hover,.is-on) .vc-coach-bg::before,${B}:is(:hover,.is-on) .vc-coach-bg::after{transform:none}
${B}:active{scale:.96}
${B}:active .vc-coach-bg::before{--vc-wipe:#fff;transition-duration:0s}
${B}:focus-visible .vc-coach-bg{box-shadow:inset 0 0 0 1px var(--vc-gold)}
${B} .vc-coach-ico{width:16px;height:16px;transition:rotate var(--vc-t) var(--vc-ease),scale var(--vc-t) var(--vc-ease)}
${B}:hover .vc-coach-ico{rotate:-8deg;scale:1.12}
${B} .vc-coach-label{position:relative;top:1px}
${B} .vc-badge{min-width:24px;height:18px;margin-left:2px;font:600 11px/1 ${FC};color:#fff;background:${CO}}
${B} .vc-badge.is-pop{animation:vc-badge-pop var(--vc-t-slow) var(--vc-ease) both}
${RED}.vc-coach-bg::before,${RED}.vc-coach-bg::after{transition-duration:1ms!important}
@media (prefers-reduced-motion:reduce){${B} .vc-badge{animation:none!important}.vc-coach-bg::before,.vc-coach-bg::after{transition-duration:1ms!important}}`);
/** In a native bar it is opt-in and quiet: the size, fill and type of the bar's other small items, no wipe, no pop. */
const NATIVE_BUTTON = minifyCss(`${BUTTON_CSS}
${B}{position:relative;align-items:center;gap:8px;height:42px;margin:0;padding:0 14px!important;border:0;cursor:pointer;font:600 13px/1 ${FC};color:rgba(236,232,225,.78);background:#141e29;box-shadow:inset 2px 0 0 ${CO};transition:color var(--vc-t-fast) linear,background-color var(--vc-t-fast) linear}
${B}:is(:hover,.is-on){color:#fff;background:#1c2937}
${B}:focus-visible{box-shadow:inset 0 0 0 1px var(--vc-gold)}
${B} .vc-coach-ico{width:14px;height:14px}
${B} .vc-coach-st{width:6px;height:6px}
${B} .vc-badge{min-width:0;height:auto;padding:0;clip-path:none;font:600 13px/1 ${FC};color:${PA};background:none}
@media (max-width:1440px){${B}{padding:0 10px!important}${B} .vc-coach-label{display:none}}`);

/** Every intro animation of the panel's own parts (for the motion gates below). */
const OWN = ".vc-cp-say,.vc-cp-lead>*,.vc-cp-art,.vc-pic-miss,.vc-pic-cross,.vc-cp-pic .is-bad,.vc-cp-bars i";
// The Coach screen: top line, stage (words left, the drawing right over the map's picture), the band of columns under
// one hairline. No boxes: size and space carry the order.
const PANEL_CSS = minifyCss(`
.vc-panel.vc-cp{position:fixed;inset:var(--vc-cp-top,64px) 0 0 0;z-index:2147483000;overflow:hidden;box-shadow:none;clip-path:none;--g:clamp(22px,2.5vw,64px);--fs:clamp(14px,.84vw,20px);
  display:flex;flex-direction:column;font-size:var(--fs);background:#0b1017;contain:layout paint}
.vc-cp[hidden]{display:none}
.vc-cp-head{position:relative;z-index:1;flex:none;display:flex;align-items:center;gap:clamp(12px,1.2vw,24px);min-height:clamp(56px,7.4vh,96px);padding:0 var(--g);background:#0e151e;box-shadow:inset 0 -1px 0 ${LN}}
.vc-cp-map,.vc-cp-score{margin:0;font:900 clamp(28px,2.1vw,52px)/1 ${DI};${UP};${NW};color:${PA}}
.vc-cp-score[data-tone=good]{color:${TE}}.vc-cp-score[data-tone=bad]{color:${CO}}
.vc-cp-meta{min-width:0;color:${PD};${NW};overflow:hidden;text-overflow:ellipsis}
.vc-cp-update{margin-left:auto;min-width:0;display:flex;align-items:center;gap:14px;color:${PA}}
.vc-cp-update>div{min-width:0;${NW};overflow:hidden;text-overflow:ellipsis}
.vc-cp-head .vc-btn{flex:none;min-height:32px}
.vc-cp-update~.vc-cp-health{margin-left:0}
.vc-cp-health{margin-left:auto;display:flex;align-items:center;gap:10px;${NW};color:${PD}}
.vc-cp:is([data-mode=analyzing],[data-mode=connecting]) .vc-dot{background:${AM};animation:vc-pulse 1.2s ease-in-out infinite}
.vc-cp-close{display:flex;align-items:center;gap:10px;height:36px;padding:0 0 0 14px;border:0;cursor:pointer;background:none;color:${PD}}
.vc-cp-close b{padding:4px 8px;font:600 13px/1 ${FC};box-shadow:inset 0 0 0 1px var(--vc-line-2)}
.vc-cp-close i{font:400 28px/1 ${BF}}
.vc-cp-close:is(:hover,:focus-visible){color:#fff;outline:none}
.vc-cp-close:focus-visible b{box-shadow:inset 0 0 0 1px var(--vc-gold)}

.vc-cp-body{flex:1;min-height:0;display:flex;flex-direction:column;overflow-x:hidden;overscroll-behavior:contain}
.vc-cp-hero{position:relative;flex:1 0 auto;display:grid;grid-template-columns:minmax(0,1fr) minmax(0,46%);align-items:center;gap:clamp(20px,3vw,72px);padding:clamp(12px,2.6vh,48px) var(--g)}
.vc-cp-art{position:absolute;inset:0 0 0 38%;background:center/cover;opacity:.75;filter:saturate(.8);-webkit-mask:linear-gradient(90deg,transparent,#000 60%);mask:linear-gradient(90deg,transparent,#000 60%)}
.vc-cp-art:has(~.vc-cp-pic){opacity:.32;filter:saturate(.5)}
.vc-cp-art::after{content:"";position:absolute;inset:0;background:linear-gradient(0deg,#0b1017,transparent 45%)}
.vc-cp-lead{position:relative;max-width:46em}
.vc-cp-tag{font:600 clamp(14px,.84vw,20px)/1 ${FC};color:${CO}}
.vc-cp-say{margin:0;font:900 clamp(25px,1.72vw,42px)/.98 ${DI};${UP};text-wrap:balance;color:${PA}}
.vc-cp-say b{font:inherit;color:${CO};${NW}}
.vc-cp-lead .vc-cp-say{margin:12px 0 14px;font-size:clamp(46px,min(4.7vw,8.6vh),116px);line-height:.9}
.vc-cp-lead .vc-cp-usual{font-size:clamp(18px,1.25vw,30px);color:${PA}}
.vc-cp-usual{line-height:1.35;color:${PA}}
.vc-cp-means,.vc-cp-where{line-height:1.45;color:${PD}}
.vc-cp-means b{color:${PA};font-weight:inherit}
.vc-cp-lead :is(.vc-cp-means,.vc-cp-where){margin-top:10px}
.vc-cp-acts{display:flex;flex-wrap:wrap;align-items:center;gap:10px}
.vc-cp-lead .vc-cp-acts{margin-top:clamp(14px,2.4vh,30px)}
.vc-cp :is(.vc-btn,.vc-btn-primary){min-height:38px;padding:0 18px;font-size:14px}
.vc-cp .vc-btn-primary{padding-left:32px}
.vc-cp-lead :is(.vc-btn,.vc-btn-primary){min-height:48px;padding-right:26px;font-size:16px}
.vc-cp .vc-btn-text{font-size:14px}
.vc-cp-pic{position:relative;margin:0;display:grid;justify-items:center;gap:6px;align-self:stretch;align-content:center}
.vc-cp-pic svg{display:block;width:100%;max-height:min(43vh,620px);overflow:visible}
.vc-cp-pic figcaption{color:${PD};text-align:center}
.vc-cp-pic text{text-anchor:middle;fill:${PA}}:is(#vc-g,.vc-cp) .vc-cp-pic text{font:600 17px ${FC}!important}
:is(#vc-g,.vc-cp) :is(.vc-cp-map,.vc-cp-score,.vc-cp-say,.vc-cp-say b){font-weight:900!important}
.vc-cp-pic .is-bad{fill:#ff7580}.vc-cp-pic .is-good{fill:${TE}}
.vc-cp-pic g path{vector-effect:non-scaling-stroke;stroke-linejoin:round}
.vc-pic-enemy path{fill:#3d1820;stroke:${CO};stroke-width:1.5}.vc-pic-enemy path:nth-child(4){fill:#17090d}
.vc-pic-ghost path{fill:rgba(150,160,172,.16);stroke:rgba(236,232,225,.34)}
.vc-pic-ghost path:last-child,.vc-pic-enemy path:last-child{fill:none}
.vc-pic-usual{fill:rgba(61,213,176,.08);stroke:${TE};stroke-width:1.5;stroke-dasharray:5 5}
.vc-pic-miss{stroke:${CO};stroke-width:3;fill:none}
.vc-pic-cross{stroke:#fff;stroke-width:4}
.vc-pic-bad{fill:${CO}}.vc-pic-rest{fill:rgba(236,232,225,.16)}
.vc-cp-steps{display:flex;gap:8px;max-width:640px;margin:26px 0 0;padding:0;list-style:none}
.vc-cp-steps li{flex:1;display:grid;gap:10px;font:600 var(--fs)/1 ${FC};color:${PD}}
.vc-cp-steps li::before{content:"";height:4px;background:var(--vc-line-2)}
.vc-cp-steps [data-step=done]::before{background:${TE}}
.vc-cp-steps [data-step=now]{color:${AM}}.vc-cp-steps [data-step=now]::before{background:${AM};animation:vc-pulse 1.2s ease-in-out infinite}

.vc-cp-next{position:relative;flex:none;display:grid;grid-auto-flow:column;grid-auto-columns:minmax(0,1fr);padding:0 var(--g);background:#0e151e;box-shadow:inset 0 1px 0 ${LN}}
.vc-cp-col{position:relative;display:flex;flex-direction:column;align-items:flex-start;gap:clamp(6px,.85vh,12px);padding:clamp(12px,2.2vh,30px) clamp(16px,1.8vw,48px)}
.vc-cp-col:first-child{padding-left:0}.vc-cp-col:last-child{padding-right:0}
.vc-cp-col+.vc-cp-col{box-shadow:inset 1px 0 0 ${LN}}
.vc-cp-col>.vc-cp-acts,.vc-cp-col>.vc-cp-warm{margin-top:auto}
.vc-cp-scale{position:relative;align-self:stretch;height:3.1em;margin:2px 0;background:linear-gradient(90deg,rgba(61,213,176,.5) 33.3%,rgba(255,70,85,.75) 33.3% var(--v),rgba(236,232,225,.14) 0) 0 50%/100% 4px no-repeat}
.vc-cp-scale>i{position:absolute;left:calc(33.3% - 1px);top:calc(50% - 9px);width:2px;height:18px;background:${TE}}
.vc-cp-scale>div{position:absolute;left:33.3%;top:-3px;translate:-50% 0;color:${TE};line-height:1}
.vc-cp-scale>b{position:absolute;left:var(--v);bottom:-3px;translate:-50% 0;font-weight:inherit;line-height:1;color:#ff7580;${NW}}
.vc-cp-scale>b::before{content:"";position:absolute;left:calc(50% - 6px);bottom:calc(100% + 3px);width:12px;height:12px;rotate:45deg;background:${CO}}

.vc-cp-trend{align-self:stretch;max-width:800px;display:grid;gap:9px;--t:${PA}}
.vc-cp-trend[data-trend=better]{--t:${TE}}.vc-cp-trend[data-trend=worse]{--t:${CO}}
.vc-cp-trend .vc-cp-say{color:var(--t)}
.vc-cp-bars{display:flex;gap:6px}
.vc-cp-bars>div{flex:1;min-width:0;display:grid;grid-template-rows:auto clamp(38px,6.4vh,90px) auto;gap:5px;text-align:center;color:${PD};line-height:1;${NW}}
.vc-cp-bars b{font:600 var(--fs)/1 ${FC};color:${PA}}
.vc-cp-bars i{align-self:end;height:calc(100%*var(--h));min-height:2px;background:rgba(236,232,225,.24);transform-origin:bottom}
.vc-cp-bars .is-new i{background:var(--t)}
.vc-cp-bars div div{font-size:clamp(12px,.68vw,16px)}
.vc-cp-trend~.vc-cp-trend .vc-cp-means{display:none}

@keyframes vc-cp-in{from{clip-path:inset(0 0 100% 0)}to{clip-path:inset(0)}}
@keyframes vc-cp-bar{from{transform:scaleY(0)}to{transform:none}}
.vc-cp[data-intro].vc-in{${PART("vc-cp-in", 420, 0, SN)}}
.vc-cp-head.vc-in{${PART("vc-fade", 300, 0, "linear")}}
.vc-cp-lead.vc-in>*{${PART("vc-from-left", 420, 0)}}
.vc-cp-lead.vc-in .vc-cp-say{${PART("vc-wipe", 560, 60, SN)}}
.vc-cp-lead.vc-in>:nth-child(n+3){animation-delay:calc(var(--vc-at,0ms) + 260ms)}
.vc-cp-pic.vc-in{${PART("vc-fade", 360, 0, "linear")}}
.vc-cp-pic.vc-in .vc-pic-miss{${PART("vc-draw", 420, 260, SN)}}
.vc-cp-pic.vc-in :is(.vc-pic-cross,.is-bad){${PART("vc-fade", 160, 600, "linear")}}
.vc-cp-col.vc-in{${PART("vc-rise", 420, 0)}}
.vc-cp-col.vc-in .vc-cp-bars i{${PART("vc-cp-bar", 520, 160, SN)}}

.vc-cp:not([data-intro]),.vc-cp:not([data-intro]) :is(.vc-in,${OWN}),.vc-cp:not([data-intro]) .vc-in::before,.vc-cp:not([data-intro]) .vc-in::after{animation:none!important}
${RED}.vc-cp,${RED}.vc-cp :is(${OWN},.vc-in){animation-name:vc-fade!important;animation-duration:var(--vc-t-fast)!important;animation-delay:0ms!important}
${OFF}:is(.vc-cp,.vc-cp *){animation:none!important}
@media (prefers-reduced-motion:reduce){:is(.vc-cp,.vc-cp *){animation:none!important}}
@media (max-width:1440px){:is(#vc-g,.vc-cp) .vc-cp-pic text{font-size:21px!important}}
@media (max-height:820px){.vc-cp-lead :is(.vc-btn,.vc-btn-primary){min-height:42px}.vc-cp-lead :is(.vc-cp-means,.vc-cp-where){margin-top:5px}.vc-cp-lead .vc-cp-say{margin:8px 0;font-size:clamp(44px,min(4.6vw,7.8vh),62px)}.vc-cp-pic{gap:2px}.vc-cp-pic svg{max-height:38vh}.vc-cp :is(.vc-btn,.vc-btn-primary){min-height:34px}.vc-cp-scale{height:2.9em;margin:0}}
`);

/** The stock game's stylesheet (id-weight guard) and a native v2 page's (font variables only). */
export const CSS = GUARD_CSS + STOCK_ONLY + STOCK_BUTTON + FOCUS + PANEL_CSS;
export const NATIVE_CSS = NATIVE_GUARD_CSS + NATIVE_BUTTON + FOCUS + PANEL_CSS;

/** Adds the theme (stock pages only) and Coach's styles once; switches the variant if the page turned native since. */
export function ensureStyles(doc: Document = document): void {
  ensureTheme(doc);
  const css = nativeUi(doc) ? NATIVE_CSS : CSS;
  const have = doc.getElementById(STYLE_ID);
  if (have) { if (have.textContent !== css) have.textContent = css; return; }
  const style = doc.createElement("style");
  style.id = STYLE_ID;
  style.textContent = css;
  (doc.head ?? doc.documentElement).appendChild(style);
}
