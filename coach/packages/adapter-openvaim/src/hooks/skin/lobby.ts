// Lobby (hall) screen: top nav, map picker, drill list, stage, start button, dock. Owner: skin-lobby.
// Design system v2 (the showcase home): display-face map names and titles, condensed spaced caps for labels and
// buttons, and the key-art furniture drawn on openVaim's own pseudo-elements (no extra nodes): edge labels with index
// numbers, tick rulers, indigo circuit traces with dot terminals, coral shards, gold corner brackets and stripes.
// Drill rows, controls and START TRAINING speak the CTA language (slot cards, a ready card, the FIND MATCH bar).
// Hover/press feedback is transform/opacity/colour only. Written with CSS nesting (Chromium 14x).
// Inside S everything has two ids, so it beats openVaim's one-id rules; !important only where theirs is !important.
import { S, cta, secondary, DISPLAY, DISPLAY7, LABEL, NUM, BOX, TRACE, RULER, RULER_V, STRIPES, CORNERS, SHARDS, EDGE } from "./base.js";

const T = "transition";
const fast = (p: string) => `${p} var(--vc-t-fast) linear`;
const ease = (p: string) => `${p} var(--vc-t) var(--vc-ease)`;
/** Absolutely placed decoration layer that never takes a click. */
const LAYER = "content:\"\";position:absolute;pointer-events:none";
/** Inner hairline frame + outer edge used by slot cards (controls, rows). */
const SLOT_BG = "linear-gradient(180deg,#121c26,#0b1219)";
const SLOT_SH = "inset 0 0 0 1px rgba(236,232,225,.1)";

/* Key-art shard clusters (percent of the pseudo's box). */
const SHARD_RIGHT = SHARDS(
  ["40% 0", "100% 0", "100% 62%", "40% 72%"], // slanted bar
  ["52% 78%", "100% 78%", "100% 100%"], // corner tri
  ["0 82%", "22% 82%", "22% 87%", "0 87%"], // square
);
const SHARD_BANNER = SHARDS(["0 0", "100% 0", "50% 78%"], ["58% 84%", "100% 84%", "92% 100%", "50% 100%"]);
/** Coral V mark (two parallelograms locking): same point count when split, for the intro's clip-path lock. */
const MARK = (o: number) => SHARDS([`${-o}% 0`, `${24 - o}% 0`, `${50 - o}% 64%`, `${38 - o}% 100%`], [`${76 + o}% 0`, `${100 + o}% 0`, `${62 + o}% 100%`, `${50 + o}% 64%`]);
export const MARK_SPLIT = MARK(30);
export const MARK_LOCK = MARK(0);

export const LOBBY_CSS = `
${S}{
.hall-root{background:var(--vc-navy)}

/* ---------- top nav ---------- */
.hall-topnav{background:linear-gradient(180deg,#090d14,#0c141c)!important;border-bottom:1px solid rgba(236,232,225,.09)!important;box-shadow:0 1px 0 rgba(0,0,0,.55);
 .hall-brand{position:relative;margin-right:6px}
 .hall-brand::after{content:"";position:absolute;right:0;top:16px;bottom:16px;width:1px;background:var(--vc-line-2)}
 .hall-tab{position:relative;clip-path:none!important;background:transparent!important;color:var(--vc-paper-dim)!important;
  ${LABEL(13, 0.12)};padding-inline:14px!important;${T}:${fast("color")},${ease("background-color")}!important}
 .hall-tab::after{content:"";display:block!important;position:absolute;left:14px;right:14px;bottom:2px;width:auto;height:3px;box-shadow:none;background:var(--vc-coral);
  clip-path:polygon(0 0,100% 0,calc(100% - 3px) 100%,3px 100%);transform:none!important;scale:0 1;opacity:0;${T}:${ease("scale")},${ease("opacity")}}
 .hall-tab:hover{color:var(--vc-paper)!important;background:linear-gradient(0deg,rgba(236,232,225,.06),transparent 80%)!important}
 .hall-tab:hover::after{scale:.35 1;opacity:.6}
 .hall-tab.is-active{color:#fff!important;background:linear-gradient(0deg,rgba(255,70,85,.12),transparent 85%)!important}
 .hall-tab.is-active::after{scale:1 1;opacity:1}
 .hall-tab:active{translate:0 1px}
 @media (max-width:1700px){.hall-tab{padding-inline:11px!important;letter-spacing:.08em!important}.hall-tab::after{left:11px;right:11px}}
 @media (max-width:1366px){.hall-tab{padding-inline:8px!important;font-size:12px!important;letter-spacing:.05em!important}.hall-tab::after{left:8px;right:8px}}
 .hall-sens{background:rgba(236,232,225,.04)!important;border:0!important;border-radius:0!important;box-shadow:inset 0 0 0 1px var(--vc-line-2)!important;clip-path:var(--vc-chamfer-sm)}
 .hall-sens::before{${LABEL(10, 0.3)};color:var(--vc-paper-dim)!important}
 .hall-sens:focus-within{box-shadow:inset 0 0 0 1px var(--vc-paper-dim),inset 0 -2px 0 var(--vc-coral)!important}
 .hall-sens-value{${NUM};font-size:20px!important;color:var(--vc-coral)!important}
 .hall-sens-stepper button{color:var(--vc-paper-dim)!important;${T}:${fast("color")}}
 .hall-sens-stepper button:hover{color:var(--vc-paper)!important}
}
.es-bar-btn{color:var(--vc-paper-dim)!important;${LABEL(11, 0.14)};${T}:${fast("color")},${fast("background-color")}!important;
 &:hover{background:rgba(236,232,225,.06)!important;color:var(--vc-paper)!important}
 &.is-on{border-bottom-color:var(--vc-coral)!important}
 svg{${T}:${ease("translate")}}
 &:hover svg{translate:0 -1px}
}
.es-tools-menu{background:var(--vc-navy-2);border-top:2px solid var(--vc-coral);box-shadow:inset 0 0 0 1px var(--vc-line),0 18px 40px rgba(0,0,0,.6);transform-origin:top right;
 &:not([hidden]){animation:vc-sk-pop var(--vc-t) var(--vc-ease) both}
}

/* ---------- match lobby: grounds and key-art furniture ---------- */
.es-ml{background:var(--vc-navy);counter-reset:vcr;
 /* coral shards hanging off the right edge (::after is the intro's mark) */
 &::before{${LAYER};z-index:5;right:0;top:calc(50% - 150px);width:min(84px,6vw);height:280px;background:var(--vc-coral);clip-path:${SHARD_RIGHT}}
 .es-ml-side{background:linear-gradient(180deg,#14202b,var(--vc-navy) 55%)!important;border-right:1px solid var(--vc-line)!important}
 .es-ml-stage{background:radial-gradient(circle,rgba(236,232,225,.07) 1px,transparent 1.5px) 0 0/28px 28px,radial-gradient(90% 80% at 60% 40%,#1a2738,#0c131b 75%)!important}
 /* stage furniture: top edge label + ruler, gold corner stripes, two circuit traces */
 .es-ml-stage::before{${LAYER};z-index:3;inset:0 0 auto 0;height:calc(100% - 132px);padding:24px 0 0 46px;${EDGE("01 // TRAIN EVERY DAY  \\25AA  PRECISION FIRST  \\25AA  TRACK \\B7  FLICK \\B7  SWITCH")};
  background:${RULER("left 46px top 44px", "calc(100% - 300px)")},${STRIPES("right 0 top 0", 190)},
   ${TRACE("tr", [[250, 0], [250, 120], [420, 120]])},${TRACE("tr", [[0, 330], [60, 330], [60, 420]])}}
 .es-ml-plan::before{${LAYER};z-index:2;inset:62px 34px 18px 34px;background:${CORNERS(54, 18)};opacity:.85}
 .es-ml-plan::after{${LAYER};z-index:2;left:14px;top:150px;height:min(46%,420px);padding-left:16px;writing-mode:vertical-rl;rotate:180deg;${EDGE("02 // REVIEW  \\25AA  REPEAT", "var(--vc-paper-dim)")};
  background:${RULER_V("left 0 top 0", "100%")}}

 /* ---------- banner (current map): display name, gold count, coral shard + gold bar + circuit like the showcase card */
 .es-ml-banner{
  .w::after{background:linear-gradient(90deg,rgba(13,20,28,.96),rgba(13,20,28,.45))}
  &::before{${LAYER};z-index:1;right:44px;top:50px;width:62px;height:54px;background:var(--vc-coral);clip-path:${SHARD_BANNER};opacity:.92}
  &::after{${LAYER};z-index:1;inset:0;background:${TRACE("tr", [[22, 126], [22, 77], [40, 77]])}}
  .who{z-index:2;${T}:${ease("translate")}}
  &:hover .who{translate:4px 0}
  b{${DISPLAY};font-size:clamp(36px,2.6vw,52px)!important;color:#fff}
  small{${LABEL(11, 0.3)};color:var(--vc-gold)}
 }

 /* type filter tabs */
 .es-ml-tabs button{${LABEL(12, 0.18)};color:var(--vc-paper-faint)!important;${T}:${fast("color")};
  &:is(:hover,.on){color:var(--vc-paper)!important}
  &.on::after{background:var(--vc-coral);height:3px;clip-path:polygon(0 0,100% 0,calc(100% - 3px) 100%,3px 100%);transform-origin:center;animation:vc-grow-x var(--vc-t) var(--vc-ease) both}
 }

 /* ---------- drill rows: slot cards in the CTA language; the current one is the paper-framed ready card */
 .es-ml-list{padding:4px calc(var(--pad) - 14px) 12px}
 .es-ml-row{position:relative;margin-bottom:5px;padding-inline:16px 44px!important;counter-increment:vcr;background:${SLOT_BG}!important;
  box-shadow:inset 3px 0 0 rgba(236,232,225,.22),${SLOT_SH}!important;clip-path:polygon(0 0,100% 0,100% calc(100% - 10px),calc(100% - 10px) 100%,0 100%);
  ${T}:${fast("background-color")},${fast("box-shadow")},${ease("translate")};
  &::after{${LAYER};right:12px;bottom:8px;content:counter(vcr,decimal-leading-zero);${NUM};font-size:15px;line-height:1;color:rgba(236,232,225,.22)}
  &:hover{translate:4px 0;box-shadow:inset 3px 0 0 var(--vc-coral),inset 0 0 0 1px rgba(236,232,225,.18)!important}
  &:active{translate:2px 0}
  h3{${DISPLAY7};font-size:21px!important;line-height:1.05!important;color:rgba(236,232,225,.86)!important}
  p{gap:12px;${LABEL(10.5, 0.2)};color:var(--vc-paper-faint)}
  > b{${NUM};font-size:22px;color:var(--vc-paper)}
  &.on{background:linear-gradient(90deg,rgba(255,70,85,.26),rgba(255,70,85,.06) 70%),#121c26!important;
   box-shadow:inset 0 0 0 2px var(--vc-paper),inset 0 0 0 5px #121c26,inset 0 0 0 6px rgba(236,232,225,.25)!important}
  &.on::before{left:6px;top:6px;bottom:6px;width:4px;background:var(--vc-coral)}
  &.on::after{color:var(--vc-coral)}
  &.on h3{color:#fff!important}
  &.on p{color:var(--vc-paper-dim)}
 }
 .es-ml-new{padding:4px 8px 3px;${LABEL(10, 0.18)};color:var(--vc-navy);background:var(--vc-gold);clip-path:var(--vc-slant)}

 /* search, sort, menus */
 .es-ml-under{border-top:1px solid var(--vc-line);background:linear-gradient(0deg,#0a1118,rgba(10,17,24,.6))}
 .es-ml-under:focus-within{box-shadow:inset 0 2px 0 var(--vc-coral)}
 .es-ml-search input{font-size:14px!important;letter-spacing:.04em!important}
 .es-ml-drop{${LABEL(11, 0.18)}}
 :is(.es-ml-menu,.es-ml-guns){background:var(--vc-navy-2);border:1px solid var(--vc-line);border-top:2px solid var(--vc-coral);box-shadow:0 18px 40px rgba(0,0,0,.6)}
 .es-ml-menu{animation:vc-sk-pop var(--vc-t) var(--vc-ease) both;transform-origin:bottom right;
  button{${LABEL(12, 0.1)};${T}:${fast("background-color")},${fast("color")}}
  button:hover{background:var(--vc-navy-3)!important}
  button.on{box-shadow:inset 3px 0 0 var(--vc-coral)!important}
 }
 &.is-gun .es-ml-guns{animation:vc-rise var(--vc-t) var(--vc-ease) both}
 .es-ml-guns{
  > div > button[aria-pressed]{background:${SLOT_BG}!important;border-color:var(--vc-line)!important;clip-path:var(--vc-chamfer-sm);${T}:${fast("background-color")}}
  > div > button[aria-pressed]:hover{background:#283849!important}
  > div > button.on{background:rgba(255,70,85,.16)!important;border-color:var(--vc-coral)!important}
  h4{${LABEL(11, 0.24)};color:var(--vc-gold)!important}
 }

 /* ---------- stage foot: display title, facts, slot-card controls, the FIND MATCH bar */
 .es-ml-foot{background:linear-gradient(0deg,#0a1118,rgba(12,19,27,.96))!important;border-top:1px solid var(--vc-line)!important;
  &::before{${LAYER};left:0;right:0;top:-1px;height:3px;background:${BOX("var(--vc-coral)", "left 0 top 0", "64px 3px")},${BOX("var(--vc-gold)", "left 64px top 1px", "min(240px,24%) 1px")}}
  h1{${DISPLAY};font-size:clamp(38px,2.9vw,56px)!important;color:#fff!important}
 }
 .es-ml-facts{${LABEL(11, 0.2)};color:var(--vc-paper-faint);.best b{${NUM};color:var(--vc-paper)}}
 .es-ml-tool{position:relative;color:var(--vc-paper-dim)!important;${T}:${fast("color")},${ease("scale")}!important;
  &::before{content:"";position:absolute;left:calc(50% - 11px);top:calc(50% - 11px);width:22px;height:22px;box-shadow:inset 0 0 0 1px var(--vc-line-2);pointer-events:none;
   rotate:45deg;scale:.6;opacity:0;${T}:${ease("scale")},${ease("opacity")}}
  &:hover{color:#fff!important}
  &:hover::before{scale:1;opacity:1}
  &:active{scale:.9}
  .tip{background:var(--vc-paper);color:var(--vc-navy);${LABEL(10, 0.16)};clip-path:var(--vc-slant);padding:5px 12px}
 }
 /* gun, round length, enemy rank: slot cards (hairline frame, notched corner, label caps) */
 :is(.es-ml-gunbtn,.es-ml-step){position:relative;background:${SLOT_BG}!important;box-shadow:${SLOT_SH}!important;clip-path:polygon(0 0,100% 0,100% calc(100% - 9px),calc(100% - 9px) 100%,0 100%)!important;
  ${T}:${ease("translate")},${fast("box-shadow")}!important}
 :is(.es-ml-gunbtn,.es-ml-step):hover{box-shadow:inset 0 0 0 1px rgba(236,232,225,.3),inset 0 -2px 0 var(--vc-coral)!important}
 .es-ml-gunbtn{padding:0 12px!important;
  &:hover{translate:0 -2px}
  &:active{translate:0 1px}
 }
 :is(.es-ml-step,.es-ml-flag,.es-ml-gunbtn){small{${LABEL(9.5, 0.2)};color:var(--vc-paper-faint)}b{${DISPLAY7};font-size:19px!important;line-height:1}}
 .es-ml-step > button{color:var(--vc-paper-faint)!important;${T}:${fast("color")},${ease("translate")}!important;
  &:hover{color:var(--vc-coral)!important}
  &:first-child:active{translate:-3px 0}
  &:last-child:active{translate:3px 0}
 }
 .es-ml-step span{${NUM};font-size:22px}
 .es-ml-vers button{${LABEL(12, 0.12)}}

 /* ---------- map picker: display names, index numbers, count chips, coral rail edge */
 .es-ml-fan{background:linear-gradient(180deg,#121d28,var(--vc-navy) 60%)!important}
 .es-ml-fanhead{background:#0b131b!important;${DISPLAY};font-size:clamp(34px,2.6vw,46px)!important;position:relative;gap:12px;
  &::before{content:"01 //";${LABEL(11, 0.2)};color:var(--vc-coral);align-self:center}
  &::after{content:"";position:absolute;right:30px;top:calc(50% - 9px);width:70px;height:18px;background:var(--vc-sk-stripes);opacity:.85}
 }
 .es-ml-band{
  &::before{background:linear-gradient(90deg,rgba(11,18,26,.96) 0,rgba(11,18,26,.72) 38%,rgba(11,18,26,.12) 100%)}
  .nm{${DISPLAY};font-size:clamp(22px,3.1vh,34px)!important;${T}:${ease("translate")}}
  .ic{${T}:${ease("scale")}}
  .n{padding:3px 7px 2px;${LABEL(10, 0.12)};color:var(--vc-gold);box-shadow:inset 0 0 0 1px rgba(200,170,110,.45);clip-path:var(--vc-slant)}
  &:is(:hover,:focus-visible) .nm{translate:6px 0}
  &:is(:hover,:focus-visible) .ic{scale:1.08}
  &:is(.on,:focus-visible)::after{width:5px;background:var(--vc-coral)}
  &.on .ic:not(.is-face,.is-drawn){background-color:var(--vc-coral)}
  &.is-create::before{background:linear-gradient(90deg,rgba(255,70,85,.22),rgba(255,70,85,.02))}
 }
 /* the picked map's art: furniture over it (edge labels, rulers, traces, stripes, a charcoal wedge) */
 .es-ml-scene{background:var(--vc-sk-deep);
  &::before{${LAYER};z-index:3;inset:0;padding:26px 0 0 calc(var(--side) + 40px);${EDGE("01 // PICK YOUR GROUND  \\25AA  PRECISION FIRST  \\25AA  DEFY THE LIMITS")};
   background:${RULER("left calc(var(--side) + 40px) top 46px", "calc(100% - var(--side) - 300px)")},${STRIPES("right 0 top 0", 230)},
    ${TRACE("tr", [[300, 0], [300, 150], [470, 150]])},
    ${BOX("var(--vc-coral)", "left calc(var(--side) + 40px) top 64px", "14px 2px")}}
  &::after{padding:100px 16px 0 0;writing-mode:vertical-rl;${EDGE("VALORANT TRAINING  \\25AA  OPENVAIM  \\25AA  V26")};background:linear-gradient(135deg,transparent 50%,#121212 0) right 0 bottom 0/340px 340px no-repeat,${STRIPES("right 0 bottom 0", 380)},
   linear-gradient(0deg,rgba(11,18,26,.94),rgba(11,18,26,0) 46%),linear-gradient(90deg,rgba(11,18,26,.55),transparent 42%)}
  > div::before{content:"MAP SELECT  \\25AA  V26";display:block;margin-bottom:10px;${LABEL(10, 0.4)};color:var(--vc-coral)}
  > div::after{content:"";display:block;width:180px;height:6px;margin-top:14px;background:${BOX("var(--vc-coral)", "left 0 top 0", "120px 6px")},${BOX("var(--vc-gold)", "left 128px top 2px", "52px 2px")};clip-path:polygon(0 0,100% 0,calc(100% - 6px) 100%,6px 100%)}
  h2{${DISPLAY};font-size:clamp(72px,7vw,140px)!important;line-height:.84!important;color:#fff!important}
  p{${LABEL(13, 0.32)};color:var(--vc-gold)}
 }
 .es-ml-fanedge{background:var(--vc-coral)}
 .es-ml-stats .pan{background:var(--vc-navy-2);border-left:2px solid var(--vc-coral)}
 .es-ml-stats .x{clip-path:var(--vc-chamfer-sm)}
}
}
${secondary(":is(.es-ml .es-ml-banner .ch,.es-bar-btn.es-bar-support)")}
${S} .es-ml .es-ml-banner .ch{z-index:3;${LABEL(10.5, 0.2)};padding:7px 12px!important;color:var(--vc-paper-dim)!important}
${S} .es-ml .es-ml-banner:hover .ch{--vc-edge:var(--vc-coral);color:#fff!important;background-color:var(--vc-coral)!important}
${S}{.hall-topnav .es-bar-btn.es-bar-support{--vc-edge:rgba(200,170,110,.5);color:var(--vc-gold)!important;
 &:hover{--vc-edge:var(--vc-gold);color:var(--vc-navy)!important;background-color:var(--vc-gold)!important}}}
/* START TRAINING = FIND MATCH: coral bar in an outer hairline frame, display label (see intro.ts for its entry) */
${cta(".hall-root .es-ml .es-ml-go")}
${S}{.hall-root .es-ml .es-ml-go{position:relative;overflow:hidden;height:58px;padding:0 44px!important;margin:0 6px;${DISPLAY};font-size:30px!important;letter-spacing:.03em!important;
 outline:1px solid rgba(236,232,225,.3)!important;outline-offset:5px!important;
 &:hover{outline-color:rgba(236,232,225,.6)!important}
 &::before{${T}:${ease("translate")}}
 &:hover::before{translate:4px 0}
 /* light sweep (the intro turns this layer into the coral cover the label fades out of) */
 &::after{content:"";position:absolute;top:0;bottom:0;left:0;width:45%;pointer-events:none;background:linear-gradient(100deg,transparent,rgba(255,255,255,.28),transparent);
  translate:-120% 0;transform:skewX(-18deg);${T}:translate 0s}
 &:hover::after{translate:320% 0;${T}:translate .7s var(--vc-ease)}
}}
${S}{
/* ---------- Discord dock ---------- */
.es-discord-panel{background:linear-gradient(180deg,#14202b,#0d151d);border-top:2px solid var(--vc-coral);box-shadow:0 16px 38px rgba(0,0,0,.45),inset 0 0 0 1px var(--vc-line);
 &::after{content:"";position:absolute;right:6px;bottom:6px;width:10px;height:10px;border:solid var(--vc-gold);border-width:0 1px 1px 0;opacity:.8;${T}:${ease("translate")}}
 &:is(:hover,:focus-visible){background:var(--vc-navy-3);outline:1px solid var(--vc-line-2);outline-offset:2px}
 &:hover::after{translate:2px 2px}
 > strong{${DISPLAY};font-size:24px;line-height:.95}
}
.es-discord-panel-head{${LABEL(10, 0.3)};color:var(--vc-coral)}
.es-discord-panel-action{${LABEL(10, 0.22)};color:var(--vc-paper-dim)}
.es-discord-toggle{background:var(--vc-navy-2)}
/* openVaim's dock sits over START TRAINING at 1080p: lift it above the stage foot */
.es-discord-dock{translate:0 -72px}
}

@keyframes vc-sk-pop{from{opacity:0;translate:0 -6px;scale:.98}to{opacity:1;translate:none;scale:none}}
html[data-vc-skin][data-vc-motion=off] :is(.es-tools-menu,.es-ml-menu,.es-ml-guns),html[data-vc-skin][data-vc-motion=off] .es-ml-tabs button.on::after{animation:none!important}
@media (prefers-reduced-motion:reduce){html[data-vc-skin] :is(.es-tools-menu,.es-ml-menu,.es-ml-guns){animation:none!important}}
`;
