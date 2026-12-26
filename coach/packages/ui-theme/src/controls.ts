// Surfaces and form controls of design system v2, on top of the kit (ships in THEME_FULL_CSS with the decor layer):
// fields, range sliders, checks, list rows, stat tiles, modal, toast, progress, loader, empty state, tooltip,
// section header. Same shape language as the buttons (notches, chevrons, coral index ticks, gold corners), every state
// layered (frame + fill + marker) and every entry one-shot, compositor-only (transform / opacity / clip-path).
//
// Markup
//   <label class="vc-field"><span class="vc-field-k"><b>01</b>Riot ID</span><input class="vc-input"></label>
//   <input type="range" class="vc-range" style="--vc-v:40%">         (set --vc-v from the value on input)
//   <button class="vc-check" role="checkbox" aria-checked="true">Show hints</button>
//   <div class="vc-list"><button class="vc-row"><span class="vc-ix">01</span><span>…</span><span class="vc-row-meta">…</span></button></div>
//   <div class="vc-tile"><span class="vc-ix">01</span><div class="vc-stat">…</div></div>
//   <div class="vc-scrim"><div class="vc-modal" role="dialog"><header class="vc-modal-head">…</header>…<footer class="vc-modal-foot">…</footer></div></div>
//   <div class="vc-toast" data-tone="ok|warn|bad"><b>Title</b><span>Text</span><i class="vc-toast-t"></i></div>
//   <div class="vc-progress" style="--vc-v:64%"><i></i></div>   <div class="vc-loader"><i></i><i></i><i></i></div>
//   <div class="vc-empty"><span class="vc-slot"></span><b>…</b><p>…</p></div>   <span class="vc-tip">…</span>
//   <header class="vc-head"><span class="vc-ix">04</span><div><span class="vc-kicker">…</span><h2 class="vc-display">…</h2></div></header>

import { NOTCH } from "./tokens.js";

const G = (c: string, pos: string, size: string) => `linear-gradient(${c} 0 0) ${pos}/${size} no-repeat`;
const IN = (k: string, ms: number, at = 0, ease = "var(--vc-ease)") => `animation:${k} ${ms}ms ${ease} calc(var(--vc-at,0ms) + ${at}ms) backwards`;
const T = (...p: string[]) => `transition:${p.map((x) => `${x} var(--vc-t) var(--vc-ease)`).join(",")}`;
const CAPS = "font:600 10px/1 var(--vc-font-cond);letter-spacing:.26em;text-transform:uppercase";
/** Gold corner hooks (four L corners). */
const HOOKS = (c: string, s: number) => ["0 0", "100% 0", "0 100%", "100% 100%"].map((p) => `${G(c, p, `${s}px 1px`)},${G(c, p, `1px ${s}px`)}`).join(",");

export const CONTROLS_CSS = `
/* ---------- field */
.vc-field{position:relative;display:grid;gap:8px;min-width:0}
.vc-field-k{display:flex;align-items:center;gap:8px;${CAPS};color:var(--vc-paper-dim);${T("color")}}
.vc-field-k>b{font:900 12px/1 var(--vc-display);letter-spacing:.06em;color:var(--vc-coral)}
.vc-input{--vc-n:8px;--vc-edge:var(--vc-line-2);width:100%;height:40px;padding:0 14px 0 16px;border:0;outline:0;color:var(--vc-paper);font:500 14px/1 var(--vc-font);letter-spacing:.02em;
 background:var(--vc-ne),${G("var(--vc-coral)", "0 50%", "2px 40%")},linear-gradient(180deg,rgba(4,8,12,.6),rgba(18,28,38,.7));clip-path:${NOTCH};${T("background-color")}}
.vc-input::placeholder{color:var(--vc-paper-faint)}
.vc-field::after{content:"";position:absolute;left:0;right:0;bottom:0;height:2px;background:linear-gradient(90deg,var(--vc-coral) 70%,var(--vc-gold));transform:scaleX(0);transform-origin:left center;${T("transform")}}
.vc-field::before{content:"";position:absolute;inset:-4px;top:14px;pointer-events:none;background:${HOOKS("var(--vc-gold)", 6)};opacity:0;scale:1.04 1.2;${T("opacity", "scale")}}
.vc-field:hover .vc-input{--vc-edge:rgba(236,232,225,.4)}
.vc-field:focus-within::after{transform:none}
.vc-field:focus-within::before{opacity:1;scale:1}
.vc-field:focus-within .vc-field-k{color:var(--vc-paper)}
.vc-field.is-bad{--vc-hatch:rgba(255,70,85,.16)}
.vc-field.is-bad .vc-input{--vc-edge:var(--vc-coral);background:var(--vc-ne),repeating-linear-gradient(-55deg,var(--vc-hatch) 0 2px,transparent 2px 7px) 100% 0/22% 100% no-repeat,rgba(40,10,16,.6)}
.vc-field.vc-in .vc-input{${IN("vc-notch-in", 460, 60)}}

/* ---------- range: hairline track with a ruler, coral fill to --vc-v, diamond thumb */
.vc-range{-webkit-appearance:none;appearance:none;width:100%;height:24px;margin:0;background:${G("var(--vc-coral)", "0 50%", "var(--vc-v,50%) 3px")},
 repeating-linear-gradient(90deg,var(--vc-line-2) 0 1px,transparent 1px 10%) 0 100%/calc(100% + 1px) 5px no-repeat,${G("var(--vc-line-2)", "0 50%", "100% 1px")};cursor:pointer;outline:0}
.vc-range::-webkit-slider-thumb{-webkit-appearance:none;width:16px;height:16px;background:var(--vc-paper);clip-path:polygon(50% 0,100% 50%,50% 100%,0 50%);transition:transform var(--vc-t) var(--vc-ease),background-color var(--vc-t-fast) linear}
.vc-range::-moz-range-thumb{width:16px;height:16px;border:0;border-radius:0;background:var(--vc-paper);clip-path:polygon(50% 0,100% 50%,50% 100%,0 50%)}
.vc-range:hover::-webkit-slider-thumb{transform:scale(1.25)}
.vc-range:active::-webkit-slider-thumb{background:var(--vc-coral);transform:scale(1.1)}
.vc-range:focus-visible::-webkit-slider-thumb{background:var(--vc-gold)}
.vc-range.vc-in{${IN("vc-draw", 620, 0, "var(--vc-ease-snap)")}}

/* ---------- check (role=checkbox aria-checked): diamond box, tick locks in */
.vc-check{position:relative;display:inline-flex;align-items:center;gap:12px;padding:4px 0;border:0;background:none;cursor:pointer;color:var(--vc-paper-dim);font:600 12px/1 var(--vc-font-cond);letter-spacing:.14em;text-transform:uppercase;${T("color")}}
.vc-check::before{content:"";flex:none;width:14px;height:14px;rotate:45deg;box-shadow:inset 0 0 0 1px var(--vc-line-2);background:${G("var(--vc-coral)", "50% 50%", "0 0")};${T("box-shadow", "background-size", "rotate")}}
.vc-check::after{content:"";position:absolute;left:3px;top:calc(50% - 4px);width:9px;height:8px;background:#fff;clip-path:polygon(0 45%,35% 80%,100% 0,100% 22%,35% 100%,0 66%);scale:0;${T("scale")}}
.vc-check:hover{color:var(--vc-paper)}
.vc-check:hover::before{box-shadow:inset 0 0 0 1px var(--vc-paper-dim);rotate:135deg}
.vc-check[aria-checked=true]{color:var(--vc-paper)}
.vc-check[aria-checked=true]::before{background-size:100% 100%;box-shadow:inset 0 0 0 1px var(--vc-coral)}
.vc-check[aria-checked=true]::after{scale:1}
.vc-check:focus-visible{outline:none;color:var(--vc-gold)}

/* ---------- list rows: index, body, meta; hover = coral bar + wipe, selected = bar + gold tick */
.vc-list{display:grid;gap:4px}
.vc-row{position:relative;isolation:isolate;display:grid;grid-template-columns:auto 1fr auto;align-items:center;gap:16px;min-height:52px;width:100%;padding:8px 16px 8px 18px;border:0;cursor:pointer;text-align:left;color:var(--vc-paper);font:inherit;
 background:${G("var(--vc-line)", "0 100%", "100% 1px")},linear-gradient(90deg,rgba(236,232,225,.05),rgba(236,232,225,.015));clip-path:polygon(0 0,100% 0,100% calc(100% - 8px),calc(100% - 8px) 100%,0 100%)}
.vc-row::before{content:"";position:absolute;left:0;top:0;bottom:0;width:3px;background:var(--vc-coral);transform:scaleY(0);${T("transform")}}
.vc-row::after{content:"";position:absolute;inset:0;z-index:-1;background:linear-gradient(90deg,rgba(255,70,85,.18),transparent 70%);transform:translate3d(-100%,0,0);${T("transform")}}
.vc-row>.vc-ix{font-size:26px;min-width:1.2em;color:var(--vc-paper-faint);${T("color")}}
.vc-row b{display:block;font:700 15px/1.15 var(--vc-font);letter-spacing:.01em}
.vc-row small{display:block;margin-top:3px;font:500 12px/1.3 var(--vc-font);color:var(--vc-paper-dim)}
.vc-row-meta{${CAPS};font-size:10px;color:var(--vc-paper-dim)}
.vc-row:hover::before{transform:scaleY(.5)}
.vc-row:hover::after{transform:none}
.vc-row:hover>.vc-ix{color:var(--vc-coral)}
.vc-row:is([aria-selected=true],[aria-current],.is-on){background:${G("var(--vc-gold)", "100% 100%", "26px 2px")},linear-gradient(90deg,rgba(236,232,225,.1),rgba(236,232,225,.03))}
.vc-row:is([aria-selected=true],[aria-current],.is-on)::before{transform:none}
.vc-row:is([aria-selected=true],[aria-current],.is-on)>.vc-ix{color:var(--vc-coral)}
.vc-row:focus-visible{outline:none;box-shadow:inset 0 0 0 1px var(--vc-gold)}
.vc-row:active{scale:.99}
.vc-row.vc-in{${IN("vc-from-left", 420)}}
.vc-row.vc-in::before{${IN("vc-draw-y", 380, 180, "var(--vc-ease-snap)")};transform-origin:top}

/* ---------- stat tile: notched hairline frame, coral dash, corner index, foot ruler */
.vc-tile{--vc-n:12px;--vc-edge:var(--vc-line-2);position:relative;display:grid;gap:10px;padding:18px 18px 20px;
 background:var(--vc-ne),${G("var(--vc-coral)", "12px 0", "28px 3px")},repeating-linear-gradient(90deg,var(--vc-line-2) 0 1px,transparent 1px 7px) 18px calc(100% - 7px)/calc(100% - 36px) 4px no-repeat,linear-gradient(160deg,rgba(31,45,58,.95),rgba(13,20,28,.95));clip-path:${NOTCH};${T("translate")}}
.vc-tile>.vc-ix{position:absolute;top:14px;right:16px}
.vc-tile:hover{translate:0 -3px;--vc-edge:rgba(236,232,225,.4)}
.vc-tile.is-on{--vc-edge:var(--vc-gold)}
.vc-tile.vc-in{${IN("vc-notch-in", 520, 0, "var(--vc-ease-snap)")}}

/* ---------- modal: scrim (flat, no blur), panel opens from its center line, coral head bar, gold hooks */
.vc-scrim{position:absolute;inset:0;display:grid;place-items:center;background:repeating-linear-gradient(180deg,rgba(255,255,255,.02) 0 1px,transparent 1px 3px),rgba(5,8,12,.74)}
.vc-modal{--vc-cut:18px;position:relative;width:min(580px,100%);padding:34px 34px 26px;background:${G("var(--vc-coral)", "0 0", "38% 4px")},${G("var(--vc-line-2)", "0 1px", "100% 1px")},
 linear-gradient(180deg,#1b2938,#0f1822 60%,#0c131b);clip-path:var(--vc-chamfer);box-shadow:inset 0 0 0 1px var(--vc-line)}
.vc-modal::before{content:"";position:absolute;inset:8px;pointer-events:none;background:${HOOKS("var(--vc-gold)", 14)}}
.vc-modal::after{content:"";position:absolute;right:0;top:0;width:64px;height:64px;pointer-events:none;background:linear-gradient(45deg,transparent calc(50% - 6px),rgba(198,176,114,.55) 0 calc(50% - 3px),transparent 0 calc(50% + 2px),rgba(198,176,114,.55) 0 calc(50% + 5px),transparent 0)}
.vc-modal-head{display:grid;gap:10px;padding-bottom:16px;margin-bottom:18px;box-shadow:inset 0 -1px 0 var(--vc-line)}
.vc-modal-foot{display:flex;justify-content:flex-end;align-items:center;gap:12px;margin-top:22px;padding-top:18px;box-shadow:inset 0 1px 0 var(--vc-line)}
.vc-scrim.vc-in{${IN("vc-fade", 260, 0, "linear")}}
.vc-modal.vc-in{${IN("vc-open", 520, 80, "var(--vc-ease-snap)")}}
.vc-modal.vc-in::before{${IN("vc-scale", 460, 420)}}
.vc-modal.vc-in::after{${IN("vc-stripe-in", 520, 460)}}

/* ---------- toast: slanted strip from the right, tone bar + hatch, drain line */
.vc-toast{--vc-tone:var(--vc-coral);position:relative;display:grid;gap:4px;min-width:300px;padding:13px 22px 15px 30px;color:var(--vc-paper);
 background:${G("var(--vc-tone)", "0 0", "4px 100%")},repeating-linear-gradient(-55deg,var(--vc-tone) 0 2px,transparent 2px 6px) 8px 0/12px 100% no-repeat,${G("rgba(236,232,225,.14)", "0 0", "100% 1px")},linear-gradient(90deg,#1c2836,#121b25);
 clip-path:polygon(0 0,100% 0,100% calc(100% - 10px),calc(100% - 10px) 100%,0 100%)}
.vc-toast[data-tone=ok]{--vc-tone:var(--vc-teal)}
.vc-toast[data-tone=warn]{--vc-tone:var(--vc-amber)}
.vc-toast[data-tone=info]{--vc-tone:var(--vc-gold)}
.vc-toast>b{font:900 18px/1 var(--vc-display);text-transform:uppercase;letter-spacing:.02em}
.vc-toast>span{font:500 12.5px/1.35 var(--vc-font);color:var(--vc-paper-dim)}
.vc-toast-t{position:absolute;left:24px;right:14px;bottom:5px;height:2px;background:var(--vc-tone);opacity:.7;transform-origin:left center}
.vc-toast.vc-in{${IN("vc-from-right", 460, 0, "var(--vc-ease-drop)")}}
.vc-toast.vc-in>b{${IN("vc-blink", 360, 260, "steps(1,end)")}}
.vc-toast.vc-in>.vc-toast-t{animation:vc-drain var(--vc-toast-ms,5s) linear calc(var(--vc-at,0ms) + 400ms) both}

/* ---------- progress: segmented, slanted end */
.vc-progress{position:relative;height:10px;background:repeating-linear-gradient(90deg,rgba(236,232,225,.1) 0 calc(10% - 3px),transparent 0 10%);clip-path:polygon(0 0,100% 0,calc(100% - 6px) 100%,0 100%)}
.vc-progress>i{position:absolute;inset:0 auto 0 0;width:var(--vc-v,50%);transform-origin:left center;
 background:${G("rgba(255,255,255,.5)", "0 0", "100% 1px")},repeating-linear-gradient(90deg,var(--vc-progress-c,var(--vc-coral)) 0 calc(var(--vc-seg,20px) - 3px),transparent 0 var(--vc-seg,20px));clip-path:polygon(0 0,100% 0,calc(100% - 6px) 100%,0 100%)}
.vc-progress.vc-in>i{${IN("vc-grow-x", 900, 120, "var(--vc-ease-snap)")}}

/* ---------- loader: the client's blank-screen dot, three ticks breathing (the only loops: tiny dots) */
.vc-loader{display:inline-flex;align-items:center;gap:7px;${CAPS};color:var(--vc-paper-dim)}
.vc-loader>i{width:4px;height:4px;background:var(--vc-paper);animation:vc-pulse 1.1s ease-in-out infinite}
.vc-loader>i:nth-child(2){animation-delay:.18s}
.vc-loader>i:nth-child(3){animation-delay:.36s;margin-right:6px}

/* ---------- empty state */
.vc-empty{display:grid;justify-items:center;align-content:center;gap:10px;padding:28px 24px;text-align:center;
 background:radial-gradient(circle,rgba(236,232,225,.09) 1px,transparent 1.5px) 0 0/16px 16px}
.vc-empty>.vc-slot{width:86px;min-height:116px;--vc-chev:22px;--vc-chev-in:19px;margin-bottom:8px;cursor:default}
.vc-empty>b{font:900 26px/.9 var(--vc-display);text-transform:uppercase;letter-spacing:.01em}
.vc-empty>p{max-width:30ch;margin:0;font:500 13px/1.4 var(--vc-font);color:var(--vc-paper-dim)}

/* ---------- tooltip: paper tag with a notch pointer */
.vc-tip{position:relative;display:inline-block;padding:7px 11px 8px;color:var(--vc-navy);background:var(--vc-paper);font:600 11px/1 var(--vc-font-cond);letter-spacing:.12em;text-transform:uppercase;
 clip-path:polygon(0 0,100% 0,100% calc(100% - 6px),calc(50% + 6px) calc(100% - 6px),50% 100%,calc(50% - 6px) calc(100% - 6px),0 calc(100% - 6px));padding-bottom:14px}
.vc-tip.vc-in{${IN("vc-pop", 320)}}

/* ---------- section header: index + kicker + display title over a ruler */
.vc-head{position:relative;display:grid;grid-template-columns:auto 1fr;align-items:end;gap:6px 18px;padding-bottom:14px;background:${G("var(--vc-line-2)", "0 100%", "100% 1px")},${G("var(--vc-coral)", "0 100%", "64px 3px")}}
.vc-head>.vc-ix{font-size:clamp(28px,3.4vw,64px);line-height:.8;color:transparent;-webkit-text-stroke:1px var(--vc-coral)}
.vc-head>div{display:grid;gap:8px}
.vc-head.vc-in{${IN("vc-draw", 640, 0, "var(--vc-ease-snap)")}}
.vc-head.vc-in>.vc-ix{${IN("vc-from-left", 520, 160)}}
`;
