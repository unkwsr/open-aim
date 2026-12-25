// Replays screen styles on top of the shared theme (tokens, motion, kit). Static text, added once.
// Only transform/opacity animate; the intro is one-shot (gated on [data-intro]); hover feedback is transitions only;
// off-screen cards skip layout and paint (content-visibility). Motion follows html[data-vc-motion] and the OS setting.
import { minifyCss, NOTCH_EDGE } from "@vaim-coach/ui-theme";
import { ensureStyles, guard, typeRule } from "./styles.js";

export const REPLAYS_STYLE_ID = "vc-replays-style";
const RM = "@media (prefers-reduced-motion:reduce)";
const OFF = "html[data-vc-motion=off]";
const ease = (p: string, t = "var(--vc-t)") => `${p} ${t} var(--vc-ease)`;

/** Chamfer with a long cut bottom-right (map-art cards) and a notch top-left, like the client's collection tiles. */
const CARD_CUT = "polygon(0 0,calc(100% - 0px) 0,100% 0,100% calc(100% - 22px),calc(100% - 22px) 100%,0 100%)";

/** The screen's own type (host-page guard, see ui/styles.ts typeRule). */
const TYPE = [
  typeRule(".vc-rp-title,.vc-rp-ghost,.vc-rp-wm,.vc-rp-map,.vc-rp-score,.vc-rp-stat-v,.vc-rp-stat-v span,.vc-rp-empty-title", "display", 900, ".005em"),
  typeRule(".vc-rp-who strong,.vc-rp-stat-v small", "display", 700, ".02em"),
  typeRule(".vc-rp-kicker", "cond", 600, ".34em"),
  typeRule(".vc-rp-sub,.vc-rp-group>.vc-label,.vc-rp-count", "cond", 600, ".3em"),
  typeRule(".vc-rp-back,.vc-rp-back *,.vc-rp-toggle,.vc-rp-toggle *,.vc-rp-opt", "cond", 600, ".16em"),
  typeRule(".vc-rp-res,.vc-rp-when,.vc-rp-mode,.vc-rp-state-text,.vc-rp-who .vc-label", "cond", 600, ".2em"),
  typeRule(".vc-rp-empty-text", "body", 500, ".02em"),
  guard(".vc-rp-opt,.vc-rp-toggle,.vc-rp-back,.vc-rp-res,.vc-rp-when,.vc-rp-mode,.vc-rp-sub", "text-transform:uppercase"),
  guard(".vc-rp-card", `clip-path:${CARD_CUT}`),
  guard(".vc-rp-toggle", "clip-path:var(--vc-chamfer-sm)"),
  guard(".vc-rp-ghost,.vc-rp-wm", "-webkit-text-stroke:1px var(--vc-ghost,rgba(236,232,225,.07))"),
].join("");

export const REPLAYS_CSS = TYPE + minifyCss(`
@keyframes vc-rp-in{from{opacity:0;transform:translate3d(0,26px,0) scale(.97)}to{opacity:1;transform:none}}
@keyframes vc-rp-spin{from{transform:rotate(45deg)}to{transform:rotate(405deg)}}
.vc-rp{position:fixed;left:0;right:0;bottom:0;top:var(--vc-rp-top,0px);z-index:2147482000;overflow-x:hidden;overflow-y:auto;overscroll-behavior:contain;contain:strict;
  --vc-stagger:50ms;--vc-win:var(--vc-teal);--vc-loss:var(--vc-coral);
  background:radial-gradient(circle,rgba(236,232,225,.045) 1px,transparent 1.5px) 0 0/28px 28px,
    radial-gradient(ellipse 70% 55% at 78% -8%,rgba(255,70,85,.12),transparent 62%),
    radial-gradient(ellipse 60% 50% at 0% 100%,rgba(71,41,187,.12),transparent 60%),
    radial-gradient(120% 90% at 62% 38%,#1f2a3c 0,#161f2c 42%,#0f1620 100%)}
.vc-rp[hidden]{display:none}
.vc-rp{container:vc-rp/inline-size}
.vc-rp[data-embed]{top:var(--vc-rp-top,0px);left:var(--vc-rp-left,0px);width:var(--vc-rp-width,100vw);height:var(--vc-rp-height,100vh);right:auto;bottom:auto;
  box-shadow:inset 1px 0 0 var(--vc-line)}
.vc-rp[data-intro]{animation:vc-fade 200ms linear both}
.vc-rp:not([data-intro]) .vc-anim,.vc-rp:not([data-intro]) .vc-rp-deco *,.vc-rp:not([data-intro]) .vc-rp-deco::before,.vc-rp:not([data-intro]) .vc-rp-deco::after{animation:none!important}

/* decoration: gold double stripes, a coral shard, indigo circuit trace, edge label + ruler, outlined ghost word */
.vc-rp-deco{position:absolute;inset:0 0 auto 0;height:320px;overflow:hidden;pointer-events:none}
.vc-rp-deco::before{content:"02 // Review \\00b7  repeat \\00b7  local only";position:absolute;left:56px;top:14px;font:600 9px/1 var(--vc-font-cond);letter-spacing:.48em;text-transform:uppercase;color:var(--vc-coral);white-space:nowrap}
.vc-rp-deco::after{content:"";position:absolute;left:56px;right:56px;top:30px;height:8px;opacity:.7;
  background:repeating-linear-gradient(90deg,rgba(236,232,225,.22) 0 1px,transparent 1px 50px) 0 0/100% 8px no-repeat,repeating-linear-gradient(90deg,rgba(236,232,225,.12) 0 1px,transparent 1px 10px) 0 100%/100% 4px no-repeat}
.vc-rp-stripes{position:absolute;top:0;right:0;width:220px;height:220px;opacity:.85;
  background:linear-gradient(135deg,transparent calc(50% - 9px),var(--vc-gold) 0 calc(50% - 4px),transparent 0 calc(50% + 4px),var(--vc-gold) 0 calc(50% + 9px),transparent 0);clip-path:polygon(0 0,100% 0,100% 100%)}
.vc-rp-slash{position:absolute;top:96px;right:600px;width:64px;height:86px;background:var(--vc-coral);opacity:.9;clip-path:polygon(0 0,100% 0,62% 100%,38% 100%)}
.vc-rp-ghost{position:absolute;right:40px;top:52px;font:900 240px/.8 var(--vc-display);text-transform:uppercase;letter-spacing:-.01em;color:transparent;-webkit-text-stroke:1px rgba(236,232,225,.07);white-space:nowrap}
.vc-rp[data-intro] .vc-rp-deco::before{animation:vc-fade 300ms linear 200ms backwards}
.vc-rp[data-intro] .vc-rp-deco::after{transform-origin:left center;animation:vc-grow-x 800ms var(--vc-ease-snap) 120ms backwards}
.vc-rp[data-intro] .vc-rp-stripes{animation:vc-stripe-in 640ms var(--vc-ease) 160ms backwards}
.vc-rp[data-intro] .vc-rp-slash{animation:vc-settle 620ms var(--vc-ease-drop) 260ms backwards}
.vc-rp[data-intro] .vc-rp-ghost{animation:vc-from-right 900ms var(--vc-ease) 80ms backwards}

.vc-rp-wrap{position:relative;max-width:1720px;margin:0 auto;padding:52px 56px 72px}
.vc-rp-head{display:flex;align-items:flex-end;justify-content:space-between;gap:32px}
.vc-rp-headl{position:relative;min-width:0;padding-left:22px}
.vc-rp-headl::before{content:"";position:absolute;left:0;top:58px;bottom:6px;width:4px;background:var(--vc-coral)}
.vc-rp-back{position:relative;display:flex;align-items:center;gap:10px;height:30px;margin:0 0 18px -22px;padding:0 14px 0 10px;border:0;cursor:pointer;
  font:600 11px/1 var(--vc-font-cond);letter-spacing:.16em;text-transform:uppercase;color:var(--vc-paper-dim);background:none;transition:color var(--vc-t-fast) linear}
.vc-rp-back::before{content:"";position:absolute;inset:0;z-index:-1;background:rgba(236,232,225,.06);clip-path:polygon(0 0,100% 0,calc(100% - 8px) 100%,0 100%);transform:scaleX(.0001);transform-origin:left center;transition:transform var(--vc-t) var(--vc-ease)}
.vc-rp-back:hover{color:var(--vc-paper)}
.vc-rp-back:hover::before{transform:none}
.vc-rp-back:focus-visible{outline:1px solid var(--vc-gold);outline-offset:2px}
.vc-rp-back-ico{width:12px;height:12px;transition:${ease("transform", "var(--vc-t-fast)")}}
.vc-rp-back:hover .vc-rp-back-ico{transform:translate3d(-3px,0,0)}
.vc-rp-back .vc-kbd{color:var(--vc-paper-faint)}
.vc-rp-kicker{display:block;font:600 11px/1 var(--vc-font-cond);letter-spacing:.34em;color:var(--vc-gold)}
.vc-rp-title{margin:12px 0 0;font:900 112px/.8 var(--vc-display);text-transform:uppercase;letter-spacing:.005em;color:var(--vc-paper)}
.vc-rp-bar{display:block;width:440px;max-width:60vw;height:3px;margin:18px 0 14px;transform-origin:left center;background:linear-gradient(90deg,var(--vc-coral) 0 96px,transparent 96px 104px,var(--vc-line-2) 104px 70%,transparent)}
.vc-rp-sub{margin:0;font:600 11px/1 var(--vc-font-cond);letter-spacing:.3em;text-transform:uppercase;color:var(--vc-paper-dim)}

/* stats: big condensed numbers in notched tiles with a gold tick, the review tile in coral */
.vc-rp-stats{display:flex;gap:8px;flex:none}
.vc-rp-stats[hidden]{display:none}
.vc-rp-import{display:grid;grid-template-columns:auto auto;align-items:center;justify-items:end;gap:8px 14px;flex:none}
.vc-rp-import[hidden]{display:none}
.vc-rp-import-note{grid-column:1/-1;min-height:11px;letter-spacing:.14em}
.vc-rp-import-note[data-state=done]{color:var(--vc-teal)}
.vc-rp-import-note[data-state=failed]{color:var(--vc-coral)}
.vc-rp-stat{position:relative;min-width:160px;padding:16px 22px 16px;background:linear-gradient(180deg,rgba(31,45,58,.82),rgba(16,25,35,.82));clip-path:polygon(14px 0,100% 0,100% calc(100% - 14px),calc(100% - 14px) 100%,0 100%,0 14px);box-shadow:inset 0 0 0 1px var(--vc-line)}
.vc-rp-stat::before{content:"";position:absolute;left:22px;top:0;width:28px;height:3px;background:var(--vc-gold)}
.vc-rp-stat::after{content:"";position:absolute;right:10px;top:10px;width:5px;height:5px;background:var(--vc-line-2);transform:rotate(45deg)}
.vc-rp-stat .vc-label{font-size:10px;letter-spacing:.3em}
.vc-rp-stat-v{display:flex;align-items:baseline;gap:14px;margin-top:10px;font:900 56px/.8 var(--vc-display);font-variant-numeric:tabular-nums;color:var(--vc-paper)}
.vc-rp-stat-v small{margin-left:3px;font:700 20px/1 var(--vc-display);color:var(--vc-paper-faint)}
.vc-rp-stat[data-on=true] .vc-rp-stat-v{color:var(--vc-coral)}
.vc-rp-stat[data-on=true]::before{background:var(--vc-coral)}
.vc-rp-stat[data-on=true]{box-shadow:inset 0 0 0 1px var(--vc-line),inset 0 -3px 0 var(--vc-coral)}
.vc-rp-w{color:var(--vc-win)}.vc-rp-l{color:var(--vc-loss)}.vc-rp-d{color:var(--vc-paper-dim)}

/* sort and filter bar: segmented controls (notched well, paper block selected); sticks while the grid scrolls */
.vc-rp-filters{position:sticky;top:0;z-index:4;display:flex;flex-wrap:wrap;align-items:center;gap:12px 30px;margin:34px -56px 28px;padding:14px 56px;
  background:linear-gradient(180deg,rgba(12,18,26,.97),rgba(12,18,26,.93));box-shadow:inset 0 1px 0 var(--vc-line),inset 0 -1px 0 var(--vc-line),0 10px 24px rgba(0,0,0,.25)}
.vc-rp-filters::before{content:"";position:absolute;left:56px;top:-1px;width:64px;height:2px;background:var(--vc-coral)}
.vc-rp-filters[hidden]{display:none}
.vc-rp-group{display:flex;align-items:center;gap:14px;min-width:0}
.vc-rp-group > .vc-label{font-size:9px;letter-spacing:.3em;color:var(--vc-paper-faint)}
.vc-rp-group-map{order:9;flex:1 1 100%;padding-top:12px;box-shadow:inset 0 1px 0 var(--vc-line)}
.vc-rp-seg{--vc-n:8px;--vc-edge:var(--vc-line-2);display:inline-flex;flex-wrap:wrap;padding:3px;background:${NOTCH_EDGE},rgba(10,15,22,.6)}
.vc-rp-opt{position:relative;isolation:isolate;height:30px;padding:0 15px;border:0;cursor:pointer;background:none;color:var(--vc-paper-dim);
  font:600 11px/1 var(--vc-font-cond);letter-spacing:.16em;text-transform:uppercase;white-space:nowrap;transition:color var(--vc-t-fast) linear}
.vc-rp-opt::before{content:"";position:absolute;inset:2px 0;z-index:-1;background:var(--vc-paper);clip-path:polygon(6px 0,100% 0,calc(100% - 6px) 100%,0 100%);transform:scaleX(0);opacity:0;transition:${ease("transform")},${ease("opacity")}}
.vc-rp-opt:hover{color:var(--vc-paper)}
.vc-rp-opt:hover::before{transform:scaleX(.92);opacity:.1}
.vc-rp-opt[aria-pressed=true]{color:var(--vc-navy)}
.vc-rp-opt[aria-pressed=true]::before{transform:none;opacity:1}
.vc-rp-opt::after{content:"";position:absolute;left:30%;right:30%;bottom:-2px;height:2px;background:var(--vc-coral);transform:scaleX(0);transition:${ease("transform")}}
.vc-rp-opt[aria-pressed=true]::after{transform:none}
.vc-rp-opt:focus-visible,.vc-rp-toggle:focus-visible{outline:1px solid var(--vc-gold);outline-offset:2px}
.vc-rp-toggle{display:inline-flex;align-items:center;gap:10px;height:34px;padding:0 16px 0 13px;border:0;cursor:pointer;background:rgba(10,15,22,.6);clip-path:var(--vc-chamfer-sm);
  box-shadow:inset 0 0 0 1px var(--vc-line-2);color:var(--vc-paper-dim);font:600 11px/1 var(--vc-font-cond);letter-spacing:.16em;text-transform:uppercase;
  transition:color var(--vc-t-fast) linear,box-shadow var(--vc-t-fast) linear}
.vc-rp-toggle i{width:9px;height:9px;transform:rotate(45deg);box-shadow:inset 0 0 0 1px var(--vc-paper-dim);transition:${ease("transform")}}
.vc-rp-toggle:hover{color:var(--vc-paper)}
.vc-rp-toggle[aria-pressed=true]{color:#fff;box-shadow:inset 0 0 0 1px var(--vc-coral);background:rgba(255,70,85,.12)}
.vc-rp-toggle[aria-pressed=true] i{background:var(--vc-coral);box-shadow:none;transform:rotate(225deg)}
.vc-rp-count{margin-left:auto;font-size:10px;letter-spacing:.3em;color:var(--vc-paper-faint);white-space:nowrap}

/* cards: map art, condensed map name and score, result chip; long cut bottom-right; gold brackets + glint on hover */
.vc-rp-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(340px,1fr));gap:20px}
.vc-rp-card{position:relative;display:flex;flex-direction:column;min-width:0;padding:0;border:0;margin:0;text-align:left;font:inherit;color:inherit;cursor:pointer;
  background:linear-gradient(180deg,#17222e,#111a24);clip-path:${CARD_CUT};box-shadow:inset 0 0 0 1px var(--vc-line);
  content-visibility:auto;contain-intrinsic-size:auto 246px;transition:${ease("translate")},background-color var(--vc-t) var(--vc-ease)}
.vc-rp-card[hidden]{display:none}
.vc-rp-card:not(:disabled):hover{translate:0 -5px;background:linear-gradient(180deg,#1d2a38,#141f2b)}
.vc-rp-card:not(:disabled):active{translate:0 -2px;scale:.99}
.vc-rp-card:focus-visible{outline:none;box-shadow:inset 0 0 0 1px var(--vc-gold)}
.vc-rp-card:disabled{cursor:default}
.vc-rp-card::before,.vc-rp-card::after{content:"";position:absolute;z-index:3;width:18px;height:18px;border:solid var(--vc-gold);pointer-events:none;opacity:0;transition:${ease("opacity")},${ease("transform")}}
.vc-rp-card::before{top:8px;right:8px;border-width:2px 2px 0 0;transform:translate3d(-5px,5px,0)}
.vc-rp-card::after{bottom:8px;left:8px;border-width:0 0 2px 2px;transform:translate3d(5px,-5px,0)}
.vc-rp-card:not(:disabled):hover::before,.vc-rp-card:not(:disabled):hover::after,.vc-rp-card:focus-visible::before,.vc-rp-card:focus-visible::after{opacity:1;transform:none}
.vc-rp-card[data-result=win]{--vc-rc:var(--vc-win)}
.vc-rp-card[data-result=loss]{--vc-rc:var(--vc-loss)}
.vc-rp-card[data-result=draw],.vc-rp-card[data-result=none]{--vc-rc:var(--vc-paper-faint)}
.vc-rp-edge{position:absolute;z-index:2;left:0;top:0;bottom:0;width:4px;background:var(--vc-rc)}

.vc-rp-art{position:relative;height:168px;overflow:hidden;isolation:isolate;
  background:linear-gradient(120deg,transparent 58%,rgba(236,232,225,.05) 58% 59%,transparent 59%),
    linear-gradient(135deg,hsl(var(--vc-rp-h,220) 34% 24%),hsl(calc(var(--vc-rp-h,220) + 30) 30% 13%) 72%)}
.vc-rp-art::after{content:"";position:absolute;top:0;bottom:0;left:0;width:40%;z-index:2;pointer-events:none;background:linear-gradient(90deg,transparent,rgba(255,255,255,.16),transparent);transform:translate3d(-130%,0,0) skewX(-20deg)}
.vc-rp-card:not(:disabled):hover .vc-rp-art::after{transform:translate3d(330%,0,0) skewX(-20deg);transition:transform 800ms var(--vc-ease)}
.vc-rp-art img{position:absolute;inset:0;width:100%;height:100%;object-fit:cover;transition:${ease("transform", "var(--vc-t-slow)")}}
.vc-rp-card:not(:disabled):hover .vc-rp-art img{transform:scale(1.06)}
.vc-rp-card:disabled .vc-rp-art img{filter:grayscale(.75) brightness(.55)}
.vc-rp-wm{position:absolute;right:-6px;bottom:-26px;font:900 120px/1 var(--vc-display);text-transform:uppercase;white-space:nowrap;color:transparent;--vc-ghost:rgba(236,232,225,.16);-webkit-text-stroke:1px var(--vc-ghost)}
.vc-rp-shade{position:absolute;inset:0;background:linear-gradient(180deg,rgba(11,15,20,.55),transparent 30%,transparent 42%,rgba(11,15,20,.94)),linear-gradient(90deg,color-mix(in srgb,var(--vc-rc) 26%,transparent),transparent 45%)}
.vc-rp-res{position:absolute;left:16px;top:14px;display:inline-flex;align-items:center;height:20px;padding:0 12px;clip-path:var(--vc-slant);
  font:700 10px/1 var(--vc-font-cond);letter-spacing:.2em;text-transform:uppercase;color:var(--vc-navy);background:var(--vc-rc)}
.vc-rp-card[data-result=loss] .vc-rp-res{color:#fff}
.vc-rp-card[data-result=draw] .vc-rp-res{color:var(--vc-navy);background:var(--vc-paper)}
.vc-rp-when{position:absolute;right:18px;top:17px;font:600 10px/1 var(--vc-font-cond);letter-spacing:.2em;text-transform:uppercase;color:var(--vc-paper)}
.vc-rp-name{position:absolute;left:18px;bottom:14px;right:120px;display:flex;flex-direction:column;gap:7px}
.vc-rp-map{margin:0;font:900 46px/.8 var(--vc-display);text-transform:uppercase;letter-spacing:.005em;color:#fff;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.vc-rp-mode{font:600 10px/1 var(--vc-font-cond);letter-spacing:.2em;text-transform:uppercase;color:var(--vc-paper-dim)}
.vc-rp-score{position:absolute;right:18px;bottom:13px;font:900 48px/.8 var(--vc-display);font-variant-numeric:tabular-nums;color:var(--vc-rc)}
.vc-rp-card[data-result=draw] .vc-rp-score,.vc-rp-card[data-result=none] .vc-rp-score{color:var(--vc-paper)}
.vc-rp-play{position:absolute;left:50%;top:42%;display:grid;place-items:center;width:56px;height:56px;margin:-28px 0 0 -28px;color:#fff;background:var(--vc-coral);
  clip-path:polygon(50% 0,100% 50%,50% 100%,0 50%);opacity:0;transform:scale(.6) rotate(-45deg);transition:${ease("opacity", "var(--vc-t-fast)")},${ease("transform")}}
.vc-rp-play-ico{width:18px;height:18px;margin-left:2px}
.vc-rp-card:hover .vc-rp-play,.vc-rp-card:focus-visible .vc-rp-play{opacity:1;transform:none}
.vc-rp-state{position:absolute;inset:0;z-index:1;display:flex;flex-direction:column;align-items:center;justify-content:flex-start;gap:12px;padding-top:46px;background:rgba(11,15,20,.6)}
.vc-rp-state::before{content:"";position:absolute;left:0;right:0;top:0;height:6px;background:repeating-linear-gradient(-55deg,var(--vc-gold) 0 3px,transparent 3px 9px);opacity:.6}
.vc-rp-spin{width:16px;height:16px;transform:rotate(45deg);box-shadow:inset 0 0 0 2px var(--vc-gold)}
.vc-rp-card[data-status=analyzing] .vc-rp-spin{animation:vc-rp-spin 1.8s var(--vc-ease-snap) infinite}
.vc-rp-card[data-status=failed] .vc-rp-spin{box-shadow:inset 0 0 0 2px var(--vc-coral)}
.vc-rp-state-text{font:600 11px/1 var(--vc-font-cond);letter-spacing:.2em;text-transform:uppercase;color:var(--vc-gold)}
.vc-rp-card[data-status=failed] .vc-rp-state-text{color:var(--vc-coral)}

/* card foot: agent and rounds as small stats, mistake chip; segmented hairline (collection tile underline) */
.vc-rp-body{position:relative;display:flex;align-items:center;gap:24px;min-height:70px;padding:12px 30px 14px 22px}
.vc-rp-body::before{content:"";position:absolute;left:22px;right:30px;top:0;height:2px;background:linear-gradient(90deg,var(--vc-rc) 0 24%,rgba(236,232,225,.14) 24% 76%,transparent 76%)}
.vc-rp-who{display:flex;flex-direction:column;gap:6px;min-width:0}
.vc-rp-who .vc-label{font-size:9px;color:var(--vc-paper-faint)}
.vc-rp-who strong{font:700 20px/.9 var(--vc-display);letter-spacing:.02em;text-transform:uppercase;color:var(--vc-paper);overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.vc-rp-chip{margin-left:auto;flex:none;height:22px}
.vc-rp-card:disabled .vc-rp-body{opacity:.55}

.vc-rp-skel{display:block;height:236px;background:linear-gradient(180deg,var(--vc-navy-3) 0 168px,var(--vc-navy-2) 168px);clip-path:${CARD_CUT};box-shadow:inset 0 0 0 1px var(--vc-line)}
.vc-rp:not([data-intro]) .vc-rp-skel{animation:vc-pulse 1.6s ease-in-out infinite}

.vc-rp-empty{display:flex;flex-direction:column;align-items:center;justify-content:center;gap:14px;min-height:44vh;text-align:center}
.vc-rp-empty[hidden]{display:none}
.vc-rp-empty-mark{display:grid;place-items:center;width:64px;height:64px;margin-bottom:6px;color:var(--vc-coral);clip-path:polygon(50% 0,100% 50%,50% 100%,0 50%);background:rgba(255,70,85,.12);box-shadow:inset 0 0 0 1px rgba(255,70,85,.5)}
.vc-rp-empty-ico{width:22px;height:22px;margin-left:2px}
.vc-rp-empty-title{font-size:56px}
.vc-rp-empty-text{margin:0;color:var(--vc-paper-dim);font-size:14px;letter-spacing:.02em}
.vc-rp-empty .vc-btn{margin-top:8px}
.vc-rp-empty{animation:vc-rise var(--vc-t-slow) var(--vc-ease) both}

@container vc-rp (max-width:1366px){.vc-rp-wrap{padding-inline:36px}.vc-rp-filters{margin-inline:-36px;padding-inline:36px}.vc-rp-filters::before{left:36px}.vc-rp-deco::before,.vc-rp-deco::after{left:36px}.vc-rp-title{font-size:88px}.vc-rp-stat{min-width:128px;padding-inline:18px}.vc-rp-stat-v{font-size:46px}.vc-rp-ghost{font-size:180px}}
@container vc-rp (max-width:1100px){
  .vc-rp-wrap{padding:44px 26px 48px}.vc-rp-filters{margin:20px -26px 18px;padding:10px 26px;gap:8px 18px}.vc-rp-filters::before{left:26px}.vc-rp-deco::before,.vc-rp-deco::after{left:26px;right:26px}
  .vc-rp-head{flex-wrap:wrap;gap:18px}.vc-rp-back{margin-bottom:12px}.vc-rp-title{font-size:68px}.vc-rp-bar{width:300px;margin:14px 0 10px}
  .vc-rp-stat{min-width:0;padding:12px 16px 12px}.vc-rp-stat-v{font-size:38px}.vc-rp-ghost{font-size:130px;right:20px}.vc-rp-stripes{width:140px;height:140px}.vc-rp-slash{display:none}
  .vc-rp-grid{grid-template-columns:repeat(auto-fill,minmax(270px,1fr));gap:14px}
  .vc-rp-art{height:140px}.vc-rp-map{font-size:36px}.vc-rp-score{font-size:36px}.vc-rp-wm{font-size:96px}.vc-rp-card{contain-intrinsic-size:auto 214px}}
@container vc-rp (max-width:640px){
  .vc-rp-wrap{padding-inline:16px}.vc-rp-filters{margin-inline:-16px;padding-inline:16px}.vc-rp-title{font-size:52px}
  .vc-rp-stats{width:100%}.vc-rp-stat{flex:1}.vc-rp-grid{grid-template-columns:1fr}.vc-rp-count{margin-left:0}}
${OFF} .vc-rp *,${OFF} .vc-rp *::before,${OFF} .vc-rp *::after{animation:none!important;transition:none!important}
${OFF} .vc-rp{animation:none!important}
html[data-vc-motion=reduced] .vc-rp .vc-rp-deco *,html[data-vc-motion=reduced] .vc-rp .vc-rp-deco::before,html[data-vc-motion=reduced] .vc-rp .vc-rp-deco::after{animation:none!important}
${RM}{.vc-rp,.vc-rp *,.vc-rp *::before,.vc-rp *::after{animation:none!important;transition:none!important}}
`);

export function ensureReplaysStyles(doc: Document = document): void {
  ensureStyles(doc); // theme + the host-page guard
  if (doc.getElementById(REPLAYS_STYLE_ID)) return;
  const style = doc.createElement("style");
  style.id = REPLAYS_STYLE_ID;
  style.textContent = REPLAYS_CSS;
  (doc.head ?? doc.documentElement).appendChild(style);
}
