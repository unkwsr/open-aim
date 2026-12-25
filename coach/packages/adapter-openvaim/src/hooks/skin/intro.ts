// Choreographed lobby intro (like the VALORANT client load, ref 04-lobby-load-frames). Owner: skin-lobby.
//
// One-shot: watchIntro() sets html[data-vc-intro] when the lobby appears (first time on the page, and when the
// player comes back from a round) and removes it when the last animation has ended, so openVaim's Vue re-renders
// never replay it. Never while a round runs (CSS also refuses under body.al-training-active).
//
// openVaim forces `transform:none !important` on every lobby button, which also beats animations. So the keyframes
// move things with the individual `translate` / `scale` properties (which that rule does not touch), plus opacity and
// clip-path: all compositor-only.
//
// Timeline (ms), after the clip's table (/tmp/ds2/spec.md "Lobby-load timing", compressed ~0.8×):
//    0 navy ground, a tiny coral dot in the middle of the art · 60 nav fades in, brand slides, tabs drop one by one ·
//  240 rail (map picker / drill side) slides in · 300 art wipes in diagonally, vignette fades · 330 the dot opens into
//  two shards that slide together and lock into the V mark (flash at ~640, gone by ~1150) · 560 furniture draws in:
//  edge labels + rulers wipe left to right, circuit traces, gold stripes, coral shards slide in from the edge, corner
//  brackets settle · 620 panels: header, banner · 680 map bands / drill rows drop in like the slots, staggered ·
//  1000 stage foot rises, title reveals, controls drop like slots · 1120 the current band / row is the ready card: it
//  scales in last · 1300 START TRAINING = FIND MATCH: a thin coral strip grows into the bar · 1720 its label fades
//  in · 1400–1600 kicker labels fade in, dock slides in · ~2050 done.
import { inRound } from "../page.js";
import { MARK_SPLIT, MARK_LOCK } from "./lobby.js";
import { watchPage, onRoundChange } from "../page-watch.js";

export const INTRO_ATTR = "data-vc-intro";
/** Attribute stays this long; must cover the longest delay + duration below. */
export const INTRO_MS = 2300;
const LOBBY = ".hall-root .es-ml";

/** Full intro only with motion "full", never during a round, never with a reduced-motion preference. */
/** Two ids like the lobby rules (base.ts S) plus more attributes, so intro overrides win over the resting skin. */
const I = `html[data-vc-skin][${INTRO_ATTR}][data-vc-motion=full]:not(#vc):not(#es) body:not(.al-training-active)`;
const IR = `html[data-vc-skin][${INTRO_ATTR}][data-vc-motion=reduced] body:not(.al-training-active)`;
const E = "var(--vc-ease)";
const SNAP = "var(--vc-ease-snap)";
const a = (name: string, ms: number, delay: number, ease = E) => `animation:${name} ${ms}ms ${ease} ${delay}ms both`;
/** One after another by position among siblings (capped); a plain delay where sibling-index() is unknown. */
const seq = (name: string, ms: number, base: number, step: number, cap: number) =>
  `${a(name, ms, base)};animation-delay:calc(${base}ms + min(sibling-index() - 1,${cap}) * ${step}ms)`;
/** The coral V mark over the art (on .es-ml::after, only during the intro): a dot that opens into two locking shards. */
const MARK = `${a("vc-sk-mark", 1100, 60, "linear")};content:"";position:absolute;z-index:9;pointer-events:none;width:120px;height:104px;left:calc(var(--side) + (100% - var(--side)) / 2 - 60px);top:calc(44% - 52px);background:var(--vc-coral);writing-mode:horizontal-tb`;

export const INTRO_CSS = `
@keyframes vc-sk-fade{from{opacity:0}to{opacity:1}}
@keyframes vc-sk-drop{from{opacity:0;translate:0 -16px}to{opacity:1;translate:none}}
@keyframes vc-sk-left{from{opacity:0;translate:-40px 0}to{opacity:1;translate:none}}
@keyframes vc-sk-right{from{opacity:0;translate:40px 0}to{opacity:1;translate:none}}
@keyframes vc-sk-rise{from{opacity:0;translate:0 18px}to{opacity:1;translate:none}}
@keyframes vc-sk-wipe{from{clip-path:polygon(0 0,0 0,-40% 100%,-40% 100%)}to{clip-path:polygon(0 0,140% 0,100% 100%,-40% 100%)}}
@keyframes vc-sk-draw{from{clip-path:inset(0 100% 0 0)}to{clip-path:inset(0 -1% 0 0)}}
@keyframes vc-sk-draw-up{from{clip-path:inset(100% 0 0 0)}to{clip-path:inset(0)}}
@keyframes vc-sk-reveal{from{clip-path:inset(-10% -4% 100% -4%);translate:0 .3em}to{clip-path:inset(-10% -4% -20% -4%);translate:none}}
@keyframes vc-sk-grow{from{scale:0 1}to{scale:1 1}}
@keyframes vc-sk-settle{from{opacity:0;scale:1.12}to{opacity:1;scale:1}}
@keyframes vc-sk-shard{0%{opacity:0;translate:70px -30px}60%{opacity:1}to{opacity:1;translate:none}}
@keyframes vc-sk-mark{0%{opacity:0;scale:.05;clip-path:${MARK_SPLIT}}6%{opacity:1;scale:.05}26%{scale:1;clip-path:${MARK_SPLIT}}48%{clip-path:${MARK_LOCK};scale:1}53%{opacity:.35}58%{opacity:1;scale:1.04}66%{scale:1}84%{opacity:1;clip-path:${MARK_LOCK}}100%{opacity:0;scale:.92;clip-path:${MARK_LOCK}}}
@keyframes vc-sk-strip{0%{opacity:0;scale:0 .07}6%{opacity:1}42%{scale:1 .07}100%{opacity:1;scale:1 1}}
@keyframes vc-sk-slot{from{opacity:0;translate:0 -18px;clip-path:inset(0 0 100% 0)}to{opacity:1;translate:none;clip-path:inset(0 0 -40% 0)}}
@keyframes vc-sk-ready{0%{opacity:0;scale:1.08}40%{opacity:1;scale:.985}55%{opacity:.7}70%{opacity:1;scale:1.005}100%{opacity:1;scale:1}}
@keyframes vc-sk-uncover{from{opacity:1}to{opacity:0}}
@media (prefers-reduced-motion:no-preference){
${I}{
/* nav */
.hall-topnav{${a("vc-sk-fade", 320, 60)};
 .hall-brand{${a("vc-sk-left", 460, 100)}}
 :is(.es-bar,.hall-topnav-right){${a("vc-sk-right", 460, 220)}}
 .hall-tab{${seq("vc-sk-drop", 360, 140, 40, 8)}}
 .hall-tab.is-active::after{transform-origin:left center;${a("vc-sk-grow", 420, 520, SNAP)}}
}
.es-discord-stack{${a("vc-sk-right", 520, 1500)}}
.es-discord-toggle{${a("vc-sk-fade", 300, 1600)}}
.es-ml{
 /* art: diagonal wipe; the mark opens and locks over it */
 :is(.es-ml-plan,.es-ml-scene > i){${a("vc-sk-wipe", 760, 300, SNAP)}}
 &::after{${MARK}}
 .es-ml-scene::after{${a("vc-sk-fade", 500, 300, "linear")}}
 .es-ml-fanedge{${a("vc-sk-fade", 300, 240, "linear")}}
 /* furniture: labels + rulers + traces + stripes draw left to right, shards slide in, brackets settle */
 :is(.es-ml-scene,.es-ml-stage)::before{${a("vc-sk-draw", 900, 560, SNAP)}}
 &::before{${a("vc-sk-shard", 620, 700)}}
 .es-ml-plan::before{${a("vc-sk-settle", 520, 820)}}
 .es-ml-plan::after{${a("vc-sk-draw-up", 700, 1000, SNAP)}}
 .es-ml-banner::before{${a("vc-sk-settle", 460, 900)}}
 .es-ml-banner::after{${a("vc-sk-draw", 600, 1000, SNAP)}}
 .es-ml-foot::before{transform-origin:left center;${a("vc-sk-grow", 600, 1050, SNAP)}}
 .es-ml-fanhead::after{${a("vc-sk-draw", 500, 900, SNAP)}}
 /* rail and panels; bands and rows drop in like the slots, one after another */
 :is(.es-ml-side,.es-ml-fan){${a("vc-sk-left", 560, 240)}}
 .es-ml-banner .who{${a("vc-sk-left", 480, 640)}}
 .es-ml-banner .ch{${a("vc-sk-fade", 300, 1100)}}
 .es-ml-fanhead{${a("vc-sk-left", 480, 600)}}
 .es-ml-fanhead::before{${a("vc-sk-fade", 300, 1250, "linear")}}
 .es-ml-fan > .es-ml-band{${seq("vc-sk-slot", 420, 680, 32, 18)}}
 .es-ml-list > .es-ml-row{${seq("vc-sk-slot", 440, 720, 45, 12)}}
 .es-ml-tabs > button{${seq("vc-sk-drop", 320, 760, 35, 8)}}
 .es-ml-under{${a("vc-sk-fade", 400, 1100)}}
 /* the current band / row is the ready card: it scales in last */
 :is(.es-ml-list > .es-ml-row,.es-ml-fan > .es-ml-band).on{${a("vc-sk-ready", 620, 1120)}}
 /* picked map's title */
 .es-ml-scene > div{${a("vc-sk-fade", 1, 900)}}
 .es-ml-scene h2{${a("vc-sk-reveal", 560, 900, SNAP)}}
 .es-ml-scene > div::before{${a("vc-sk-fade", 300, 1400, "linear")}}
 .es-ml-scene > div::after{transform-origin:left center;${a("vc-sk-grow", 520, 1150, SNAP)}}
 .es-ml-scene p{${a("vc-sk-rise", 420, 1250)}}
 /* stage foot: title, controls drop like slots, then the start button grows from a coral strip and its label fades in */
 .es-ml-foot{${a("vc-sk-rise", 420, 1000)}}
 .es-ml-foot h1{${a("vc-sk-reveal", 520, 1080, SNAP)}}
 .es-ml-facts{${a("vc-sk-fade", 360, 1250)}}
 .es-ml-tools > .es-ml-tool{${seq("vc-sk-settle", 360, 1300, 45, 6)}}
 .es-ml-act > :not(.es-ml-go){${seq("vc-sk-slot", 460, 1120, 70, 6)}}
 .es-ml-go{transform-origin:left top;${a("vc-sk-strip", 620, 1300, SNAP)}}
 .es-ml-go::after{width:auto;right:0;background:var(--vc-coral);translate:none;transform:none;transition:none;${a("vc-sk-uncover", 340, 1720, "linear")}}
}
}
/* reduced motion: one short fade of the board, nothing moves */
${IR} :is(.hall-topnav,.hall-board-body){animation:vc-sk-fade var(--vc-t) linear both}
}
`;

/** Is the lobby really on screen (not behind a results screen or hidden)? Permissive where layout is unavailable. */
function onScreen(doc: Document, lobby: Element): boolean {
  const r = lobby.getBoundingClientRect();
  if (!r.width || !r.height) return !doc.documentElement.getBoundingClientRect().width; // no layout engine (tests): allow
  if (typeof doc.elementFromPoint !== "function") return true;
  const hit = doc.elementFromPoint(r.left + Math.min(40, r.width / 2), r.top + r.height / 2);
  return !hit || lobby.contains(hit);
}

const watching = new WeakMap<Document, () => void>();

/**
 * Starts watching for the lobby to appear and plays the intro once per appearance: the first time on this page and
 * after each round (not on tab switches inside the lobby). Idempotent per document. Returns a stop function.
 */
export function watchIntro(doc: Document = document): () => void {
  const existing = watching.get(doc);
  if (existing) return existing;
  const root = doc.documentElement;
  let last: Element | null = null;
  let played = false;
  let pending = false; // came back from a round: play when the lobby is next on screen
  let timer: ReturnType<typeof setTimeout> | undefined;

  const end = () => {
    if (timer !== undefined) { clearTimeout(timer); timer = undefined; }
    root.removeAttribute(INTRO_ATTR);
  };
  const play = () => {
    if (timer !== undefined) return;
    if (!root.hasAttribute("data-vc-skin") || root.getAttribute("data-vc-motion") === "off") return;
    root.setAttribute(INTRO_ATTR, "");
    timer = setTimeout(end, INTRO_MS);
  };
  const check = () => {
    try {
      if (inRound()) { pending = played; end(); return; }
      const lobby = doc.querySelector(LOBBY);
      if (!lobby) return;
      const fresh = lobby !== last;
      if (!(fresh && !played) && !pending) { last = lobby; return; }
      if (!onScreen(doc, lobby)) return;
      last = lobby; played = true; pending = false;
      play();
    } catch { /* never into the game */ }
  };

  const observer = watchPage(check, { childList: true, subtree: true });
  const stopRound = onRoundChange((playing) => { if (playing) { pending = played; end(); } else check(); });
  check();

  const stop = () => {
    try { observer.disconnect(); } catch { /* already gone */ }
    stopRound();
    end();
    watching.delete(doc);
  };
  watching.set(doc, stop);
  return stop;
}
