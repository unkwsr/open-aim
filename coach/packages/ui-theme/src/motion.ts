// Motion primitives. Every keyframe animates only transform, opacity or clip-path (compositor-only, no layout).
// Use: class "vc-anim" + optional --vc-a (keyframe name), --vc-i (stagger index), --vc-d (extra delay).
// Motion levels: html[data-vc-motion="full"|"reduced"|"off"], and the OS "reduce motion" setting always wins.

export const KEYFRAMES = [
  "vc-fade", "vc-rise", "vc-drop", "vc-from-left", "vc-from-right", "vc-scale", "vc-wipe", "vc-wipe-down", "vc-grow-x", "vc-flash", "vc-sweep",
  "vc-strip", "vc-draw", "vc-notch-in", "vc-slot-drop", "vc-ready", "vc-pop", "vc-busy", "vc-sheen", "vc-stripe-run",
] as const;
/** Keyframes of the decoration / choreography layer. They ship with DECOR_CSS (THEME_FULL_CSS), not THEME_CSS. */
export const DECOR_KEYFRAMES = [
  "vc-draw-up", "vc-draw-y", "vc-diag", "vc-glint", "vc-shard-l", "vc-shard-r", "vc-lock", "vc-settle", "vc-stripe-in", "vc-tip",
  "vc-blink", "vc-unfold", "vc-open", "vc-drain",
] as const;
export type Keyframe = (typeof KEYFRAMES)[number] | (typeof DECOR_KEYFRAMES)[number];

import { NOTCH, CHEVRON } from "./tokens.js";

export const MOTION_CSS = `
@keyframes vc-fade{from{opacity:0}to{opacity:1}}
@keyframes vc-rise{from{opacity:0;transform:translate3d(0,14px,0)}to{opacity:1;transform:none}}
@keyframes vc-drop{from{opacity:0;transform:translate3d(0,-22px,0)}to{opacity:1;transform:none}}
@keyframes vc-from-left{from{opacity:0;transform:translate3d(-28px,0,0)}to{opacity:1;transform:none}}
@keyframes vc-from-right{from{opacity:0;transform:translate3d(28px,0,0)}to{opacity:1;transform:none}}
@keyframes vc-scale{from{opacity:0;transform:scale(.9)}60%{opacity:1}to{opacity:1;transform:none}}
@keyframes vc-wipe{from{clip-path:polygon(0 0,0 0,-30% 100%,0 100%)}to{clip-path:polygon(0 0,130% 0,100% 100%,0 100%)}}
@keyframes vc-wipe-down{from{clip-path:inset(0 0 100% 0)}to{clip-path:inset(0 0 0 0)}}
@keyframes vc-grow-x{from{transform:scaleX(0)}to{transform:none}}
@keyframes vc-flash{0%{opacity:0;transform:scale(1.25)}35%{opacity:1}55%{opacity:.7}to{opacity:1;transform:none}}
@keyframes vc-sweep{from{transform:translate3d(-101%,0,0)}to{transform:translate3d(101%,0,0)}}
@keyframes vc-strip{0%{transform:scale(0,.07)}42%{transform:scale(1,.07)}to{transform:none}}
@keyframes vc-draw{from{clip-path:inset(0 100% 0 0)}to{clip-path:inset(0 0 0 0)}}
@keyframes vc-notch-in{from{clip-path:polygon(0 0,0 0,0 calc(100% - var(--vc-n)),0 100%,0 100%,0 var(--vc-n))}to{clip-path:${NOTCH}}}
@keyframes vc-slot-drop{0%{transform:translate3d(0,-100%,0);clip-path:polygon(50% 100%,50% 100%,50% 100%,50% 100%,50% 100%)}28%{transform:translate3d(0,calc(var(--vc-chev) - 100%),0);clip-path:polygon(0 calc(100% - var(--vc-chev)),100% calc(100% - var(--vc-chev)),100% calc(100% - var(--vc-chev)),50% 100%,0 calc(100% - var(--vc-chev)))}to{transform:none;clip-path:${CHEVRON}}}
@keyframes vc-ready{0%{opacity:0;transform:scale(1.16)}45%{opacity:1;transform:scale(.97)}to{opacity:1;transform:none}}
@keyframes vc-pop{from{opacity:0;transform:scale(.5) rotate(-45deg)}to{opacity:1;transform:none}}
@keyframes vc-busy{0%{transform:scaleX(0);opacity:1}65%{transform:none;opacity:1}to{transform:none;opacity:0}}
@keyframes vc-sheen{0%{transform:translate3d(-100%,0,0);clip-path:inset(0 0 0 100%)}50%{transform:none;clip-path:inset(0 0 0 0)}to{transform:translate3d(100%,0,0);clip-path:inset(0 100% 0 0)}}
@keyframes vc-stripe-run{from{transform:translate3d(-12px,0,0);clip-path:inset(0 0 0 12px)}to{transform:none;clip-path:inset(0 12px 0 0)}}
@keyframes vc-spin{to{transform:rotate(360deg)}}
@keyframes vc-pulse{0%,100%{opacity:1}50%{opacity:.45}}
.vc-anim{animation:var(--vc-a,vc-rise) var(--vc-dur,var(--vc-t-slow)) var(--vc-ease) both;animation-delay:calc(var(--vc-i,0) * var(--vc-stagger) + var(--vc-d,0ms))}
.vc-grow-x{transform-origin:left center}
html[data-vc-motion=reduced] .vc-anim{animation-name:vc-fade!important;animation-duration:var(--vc-t-fast)!important;animation-delay:0ms!important}
html[data-vc-motion=off] .vc-anim,html[data-vc-motion=off] .vc-anim *{animation:none!important;transition:none!important}
@media (prefers-reduced-motion:reduce){.vc-anim,.vc-anim *{animation-duration:1ms!important;animation-delay:0ms!important;animation-iteration-count:1!important;transition-duration:1ms!important}}
`;

/** The decor keyframes the in-page skin plays; the rest ship with DECOR_EXTRA_CSS. */
export const DECOR_PAGE_MOTION_CSS = `
@keyframes vc-lock{0%{opacity:0;transform:scale(1.5)}30%{opacity:1;transform:scale(.94)}55%{opacity:.55}70%{opacity:1;transform:scale(1.02)}to{opacity:1;transform:none}}
@keyframes vc-settle{from{opacity:0;transform:scale(1.08)}to{opacity:1;transform:none}}
@keyframes vc-stripe-in{from{opacity:0;transform:translate3d(-48px,48px,0)}to{opacity:1;transform:none}}
@keyframes vc-tip{0%{clip-path:polygon(0 0,100% 0,100% 0,50% var(--vc-chev),0 0);transform:translate3d(0,-24px,0)}35%{clip-path:polygon(0 0,100% 0,100% 0,50% var(--vc-chev),0 0);transform:none}to{clip-path:polygon(0 0,100% 0,100% calc(100% - var(--vc-chev)),50% 100%,0 calc(100% - var(--vc-chev)))}}
`;
export const DECOR_EXTRA_MOTION_CSS = `
@keyframes vc-draw-up{from{clip-path:inset(100% 0 0 0)}to{clip-path:inset(0 0 0 0)}}
@keyframes vc-draw-y{from{transform:scaleY(0)}to{transform:none}}
@keyframes vc-diag{from{clip-path:polygon(0 0,0 0,0 0)}to{clip-path:polygon(0 0,200% 0,0 200%)}}
@keyframes vc-glint{from{transform:translate3d(-130%,0,0) skewX(-20deg)}to{transform:translate3d(330%,0,0) skewX(-20deg)}}
@keyframes vc-shard-l{0%{opacity:0;transform:translate3d(-60%,40%,0)}60%{opacity:1}to{opacity:1;transform:none}}
@keyframes vc-shard-r{0%{opacity:0;transform:translate3d(60%,-40%,0)}60%{opacity:1}to{opacity:1;transform:none}}
@keyframes vc-blink{0%,40%,80%{opacity:0}20%,60%,to{opacity:1}}
@keyframes vc-open{0%{clip-path:inset(50% 0 50% 0);transform:scaleX(.92)}45%{clip-path:inset(50% 0 calc(50% - 2px) 0);transform:none}to{clip-path:inset(0 0 0 0);transform:none}}
@keyframes vc-drain{from{transform:none}to{transform:scaleX(0)}}
@keyframes vc-unfold{from{opacity:0;transform:perspective(600px) rotateX(-70deg)}to{opacity:1;transform:none}}
`;
