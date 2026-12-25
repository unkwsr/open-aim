import { type MinimapTransform, type Outcome, WriteAck } from "@vaim-coach/contracts";
import { choreograph, THEME_FULL_CSS } from "@vaim-coach/ui-theme";
import { FONTS_CSS } from "@vaim-coach/ui-theme/fonts";
import { TrackIndex } from "./interp.js";
import { keyAction } from "./keys.js";
import { fitTransform } from "./minimap.js";
import type { ViewerHost, ViewerPayload } from "./payload.js";
import { Playback } from "./playback.js";
import { drawMapBase, drawMapLive, drawPlayhead, drawTimelineBase, stageLayout, timelineLayout, timelineTime } from "./render.js";
import { buildScene, fmtTime, metricReadout, timelineEvents, type Scene } from "./scene.js";

export interface MountedViewer {
  playback: Playback;
  destroy(): void;
}

/**
 * Viewer window styles (design system v2, the showcase's clip-review screen). Theme tokens/kit/decor come from
 * @vaim-coach/ui-theme; this adds the layout. Motion: one multi-part intro, hover/press feedback. Nothing here animates
 * while a clip plays: the only moving pixels are the two canvases and the round playhead (one transform).
 */
const CSS = `
html,body{margin:0;height:100%;background:#0d121b;overflow:hidden}
.vv{position:fixed;inset:0;display:grid;grid-template-columns:minmax(0,1fr) clamp(320px,24vw,420px);grid-template-rows:58px minmax(0,1fr) auto;user-select:none;
 background:radial-gradient(circle,rgba(236,232,225,.04) 1px,transparent 1.5px) 0 0/28px 28px,radial-gradient(70% 60% at 38% 42%,#1e2a3c 0,#151d2a 48%,#0d121b 100%)}
:where(.vv button){font-family:var(--vc-font)}
.vv svg{display:block;width:16px;height:16px;fill:currentColor}

/* top bar: mark, kicker, clip index + pips, map / round / outcome, replay time */
.vv-top{grid-column:1/-1;position:relative;z-index:3;display:flex;align-items:center;gap:20px;padding:0 24px;background:#090d14;box-shadow:inset 0 -1px 0 var(--vc-line)}
.vv-top::after{content:"";position:absolute;left:0;bottom:-1px;width:220px;height:2px;background:var(--vc-coral);transform-origin:left center}
.vv-brand{display:flex;align-items:center;gap:12px}
.vv-brand .vc-mark{--vc-mark:24px}
.vv-word{font:900 24px/1 var(--vc-display);letter-spacing:.02em;text-transform:uppercase;color:var(--vc-paper)}
.vv-kick{color:var(--vc-gold)}
.vv-sep{width:1px;height:24px;background:var(--vc-line-2)}
.vv-clipno{display:flex;align-items:baseline;gap:8px}
.vv-clipno b{font:900 28px/.8 var(--vc-display);color:var(--vc-paper)}
.vv-clipno i{font:600 12px/1 var(--vc-font-cond);font-style:normal;color:var(--vc-paper-faint);letter-spacing:.12em}
.vv-pips{display:flex;gap:4px}
.vv-pip{width:24px;height:7px;padding:0;border:0;cursor:pointer;background:var(--vc-line-2);clip-path:var(--vc-slant);transition:background-color var(--vc-t-fast) linear,scale var(--vc-t-fast) var(--vc-ease)}
.vv-pip:hover{background:var(--vc-paper-dim);scale:1 1.5}
.vv-pip[data-reviewed]{background:var(--vc-teal)}
.vv-pip[aria-current=true]{background:var(--vc-coral)}
.vv-meta{display:flex;align-items:center;gap:16px;min-width:0}
.vv-meta .vc-label{white-space:nowrap}
.vv-map{font:900 22px/1 var(--vc-display)!important;letter-spacing:.02em!important;color:var(--vc-paper)!important}
.vv-flex{flex:1}
.vv-stamp{display:flex;align-items:baseline;gap:10px}
.vv-stamp b{font:900 24px/1 var(--vc-display);color:var(--vc-paper);min-width:76px;text-align:right}

/* stage: minimap in gold Champions corners, edge labels, legend, keys; the mistake banner over its foot */
.vv-stage{position:relative;min-width:0;min-height:0;padding:22px 18px 14px 28px}
.vv-frame{--vc-corner-c:var(--vc-gold);--vc-corner-a:54px;--vc-corner-b:16px;position:relative;width:100%;height:100%;box-shadow:inset 0 0 0 1px var(--vc-line)}
.vv-frame::after{content:"";position:absolute;inset:6px;pointer-events:none;box-shadow:inset 0 0 0 1px rgba(236,232,225,.04)}
.vv-frame canvas{position:absolute;inset:0;width:100%;height:100%;display:block}
.vv-stripes{position:absolute;top:0;right:0;width:120px;height:120px;pointer-events:none;opacity:.75;clip-path:polygon(0 0,100% 0,100% 100%)}
.vv-tag{position:absolute;top:16px;left:18px;display:flex;flex-direction:column;gap:8px}
.vv-tag>div{display:flex;gap:10px;align-items:center}
.vv-tag .vc-edge-label{color:var(--vc-coral)}
.vv-legend{position:absolute;left:18px;top:64px;display:flex;flex-direction:column;gap:7px}
.vv-legend span{display:flex;align-items:center;gap:8px;font:600 10px/1 var(--vc-font-cond);letter-spacing:.22em;text-transform:uppercase;color:var(--vc-paper-dim)}
.vv-legend i{width:8px;height:8px;rotate:45deg}
.vv-legend i.l{width:16px;height:0;rotate:0deg;border-top:1.5px solid var(--vc-paper)}
.vv-legend i.d{width:16px;height:0;rotate:0deg;border-top:1.5px dashed var(--vc-gold)}
.vv-keys{position:absolute;right:16px;bottom:14px;display:flex;flex-direction:column;align-items:flex-end;gap:6px;font:600 10px/1 var(--vc-font-cond);letter-spacing:.14em;text-transform:uppercase;color:var(--vc-paper-faint)}
.vv-keys>span{display:flex;gap:4px;align-items:center}.vv-keys>span::after{content:attr(data-t);min-width:44px;text-align:right}
.vv-trace{left:auto;right:150px;top:-22px;width:80px;height:60px}

.vv-banner{position:absolute;z-index:2;left:18px;bottom:16px;max-width:min(64%,860px);padding:14px 28px 16px 24px;background:linear-gradient(90deg,rgba(9,12,20,.95),rgba(9,12,20,.86))}
.vv-banner-bar{position:absolute;left:0;top:0;bottom:0;width:4px;background:var(--vc-coral);transform-origin:top center!important}
.vv-banner .vc-edge-label{font-size:9px}
.vv-banner .vc-display{--vc-fs:40px;margin-top:10px;color:#fff}
.vv-banner .vc-display em{font-style:normal;color:var(--vc-coral);white-space:nowrap}
.vv-banner[data-outcome=won] .vc-display em{color:var(--vc-teal)}
.vv-banner[data-outcome=traded] .vc-display em{color:var(--vc-gold)}
.vv-banner-line{margin:8px 0 0;font:500 13px/1.4 var(--vc-font);color:var(--vc-paper-dim)}

/* rail: the 03 panel (dominant weakness, stats, crosshair vs head, read, review) */
.vv-rail{position:relative;z-index:2;min-height:0;margin:22px 24px 14px 0;--vc-cut:16px}
.vv-rail .vc-panel-head .vc-title{font-size:34px}
.vv-rail .vc-panel-head .vc-chip{margin-left:auto;align-self:center}
.vv-body{flex:1;min-height:0;display:flex;flex-direction:column;overflow-y:auto;padding:4px 20px 18px}
.vv-sec{padding:14px 0;box-shadow:inset 0 -1px 0 var(--vc-line)}
.vv-sec:last-child{box-shadow:none}
.vv-sec>.vc-label{display:flex;align-items:center;gap:12px}
.vv-sec>.vc-label>.vc-ruler{flex:1;height:8px}
.vv-mname{margin:10px 0 0;font:600 15px/1.1 var(--vc-font-cond);letter-spacing:.08em;text-transform:uppercase;color:var(--vc-paper)}
.vv-big{display:flex;align-items:flex-end;gap:6px;margin-top:8px}
.vv-big b{font:900 96px/.78 var(--vc-display);color:var(--vc-paper)}
.vv-big u{text-decoration:none;font:900 34px/1 var(--vc-display);color:var(--vc-coral);padding-bottom:2px}
.vv-big .vc-chip{margin:0 0 6px auto;text-transform:none;letter-spacing:.08em}
.vv-stats{display:grid;grid-template-columns:1fr 1fr;gap:16px 18px}
.vv-stat .vc-label{font-size:10px}
.vv-stat b{display:block;margin-top:7px;font:900 28px/.9 var(--vc-display);text-transform:uppercase;color:var(--vc-paper);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.vv-aim{display:grid;grid-template-columns:1fr 1fr;gap:16px;margin-top:10px}
.vv-aim b{font:900 52px/.82 var(--vc-display);color:var(--vc-paper)}
.vv-aim em{display:block;margin-top:6px;font:600 10px/1 var(--vc-font-cond);font-style:normal;text-transform:uppercase;letter-spacing:.24em;color:var(--vc-gold)}
.vv-line{margin:10px 0 0;font:500 13px/1.45 var(--vc-font);color:var(--vc-paper-dim)}
.vv-review{display:flex;flex-direction:column;gap:10px;margin-top:auto}
.vv-note{width:100%;height:70px;resize:none;padding:10px 12px;border:0;outline:0;background:rgba(5,8,12,.6);color:var(--vc-paper);font:500 13px/1.4 var(--vc-font);box-shadow:inset 0 0 0 1px var(--vc-line);clip-path:polygon(0 0,100% 0,100% calc(100% - 10px),calc(100% - 10px) 100%,0 100%);transition:box-shadow var(--vc-t-fast) linear}
.vv-note::placeholder{color:var(--vc-paper-faint)}
.vv-note:focus{box-shadow:inset 0 0 0 1px var(--vc-gold)}
.vv-review .vc-cta{margin:5px;min-height:50px;font-size:26px}
.vv-msg{min-height:14px;font:600 10px/1.3 var(--vc-font-cond);letter-spacing:.2em;text-transform:uppercase;color:var(--vc-paper-faint)}
.vv-msg[data-tone=ok]{color:var(--vc-teal)}.vv-msg[data-tone=err]{color:var(--vc-coral)}

/* bottom: round strip R1…Rn (clip markers, playhead in the current round) over the transport bar */
.vv-bottom{grid-column:1/-1;position:relative;display:grid;gap:10px;padding:8px 24px 14px 28px;background:linear-gradient(180deg,transparent,rgba(6,9,14,.75) 40%)}
.vv-rounds{display:flex;gap:3px;height:42px;align-items:flex-end}
.vv-round{position:relative;flex:1 1 0;min-width:0;height:12px;padding:0;border:0;cursor:default;background:rgba(236,232,225,.12);transition:background-color var(--vc-t-fast) linear}
.vv-round>b{position:absolute;left:50%;bottom:20px;translate:-50% 0;font:900 15px/1 var(--vc-display);color:var(--vc-paper-faint);white-space:nowrap}
.vv-round.has-clip{cursor:pointer;background:rgba(236,232,225,.18)}
.vv-round.has-clip:hover{background:rgba(236,232,225,.3)}
.vv-round.has-clip>b{color:var(--vc-paper-dim)}
.vv-round.is-on{background:rgba(236,232,225,.34)}
.vv-round.is-on>b{color:#fff}
.vv-round>em{position:absolute;top:-6px;left:calc(50% - 6px);width:12px;height:24px;background:var(--vc-coral);clip-path:polygon(30% 0,100% 0,70% 100%,0 100%)}
.vv-round>em+em{left:calc(50% + 4px)}
.vv-round>em[data-outcome=won]{background:var(--vc-teal)}
.vv-round>em[data-outcome=traded]{background:var(--vc-gold)}
.vv-round>em[data-outcome=disengaged]{background:var(--vc-paper-dim)}
.vv-rhead{position:absolute;inset:0;pointer-events:none}
.vv-rhead::before{content:"";position:absolute;left:-1px;top:-12px;width:3px;height:36px;background:#fff;box-shadow:0 0 0 2px rgba(255,255,255,.22)}
.vv-transport{display:grid;grid-template-columns:auto auto minmax(0,1fr) auto auto;align-items:center;gap:20px}
.vv-where{display:grid;gap:6px;min-width:230px}
.vv-where>b{font:900 26px/1 var(--vc-display);text-transform:uppercase;color:var(--vc-paper);white-space:nowrap}
.vv-where>b i{font-style:normal;color:var(--vc-paper-faint)}
.vv-where small{display:flex;align-items:center;gap:5px;font:600 10px/1 var(--vc-font-cond);letter-spacing:.16em;text-transform:uppercase;color:var(--vc-paper-dim)}
.vv-ctl{display:flex;align-items:center;gap:6px}
.vv-ctl .vc-btn{gap:8px;padding:0 14px;min-height:38px;background:rgba(20,24,34,.92)}
.vv-ctl .vv-play{min-width:110px}
.vv-flip{rotate:180deg}
.vv-tl{position:relative;height:46px;cursor:pointer;touch-action:none}
.vv-tl canvas{position:absolute;inset:0;width:100%;height:100%;display:block}
.vv-hover{position:absolute;top:4px;bottom:4px;left:0;width:1px;background:var(--vc-paper-dim);opacity:0;pointer-events:none;transition:opacity var(--vc-t-fast) linear}
.vv-tl:hover .vv-hover{opacity:1}
.vv-seg{background-color:rgba(20,24,34,.92)}
.vv-loop{gap:8px!important}
.vv-loop svg{transition:rotate var(--vc-t) var(--vc-ease)}
.vv-loop[aria-pressed=true]{color:var(--vc-gold);--vc-edge:var(--vc-gold)}
.vv-loop[aria-pressed=true] svg{rotate:180deg}
.vv-loop[aria-pressed=true]:hover{color:var(--vc-navy)}

/* intro parts (cues in mountViewer), compositor-only, one-shot */
.vv-top.vc-in{animation:vc-drop 420ms var(--vc-ease) var(--vc-at) backwards}
.vv-top.vc-in::after{animation:vc-grow-x 620ms var(--vc-ease-snap) calc(var(--vc-at) + 200ms) backwards}
.vv-top.vc-in .vc-mark::before{animation:vc-shard-l 420ms var(--vc-ease-drop) calc(var(--vc-at) + 120ms) backwards}
.vv-top.vc-in .vc-mark::after{animation:vc-shard-r 420ms var(--vc-ease-drop) calc(var(--vc-at) + 120ms) backwards}
.vv-stage.vc-in .vv-frame{animation:vc-wipe 620ms var(--vc-ease-snap) var(--vc-at) backwards}
.vv-stage.vc-in .vv-stripes{animation:vc-stripe-in 640ms var(--vc-ease) calc(var(--vc-at) + 360ms) backwards}
.vv-stage.vc-in .vv-tag{animation:vc-from-left 420ms var(--vc-ease) calc(var(--vc-at) + 300ms) backwards}
.vv-stage.vc-in .vv-legend span{animation:vc-from-left 360ms var(--vc-ease) calc(var(--vc-at) + 400ms + var(--k,0) * 50ms) backwards}
.vv-stage.vc-in .vv-keys{animation:vc-fade 300ms linear calc(var(--vc-at) + 600ms) backwards}
.vv-banner.vc-in{animation:vc-wipe 520ms var(--vc-ease-snap) var(--vc-at) backwards}
.vv-rail.vc-in .vv-sec{animation:vc-from-right 420ms var(--vc-ease) calc(var(--vc-at) + 200ms + var(--k,0) * 70ms) backwards}
.vv-rail.vc-in .vv-big b{animation:vc-rise 520ms var(--vc-ease) calc(var(--vc-at) + 320ms) backwards}
.vv-rail.vc-in .vv-big .vc-chip{animation:vc-flash 420ms var(--vc-ease) calc(var(--vc-at) + 640ms) backwards}
.vv-bottom.vc-in .vv-round{transform-origin:left center;animation:vc-grow-x 380ms var(--vc-ease-snap) calc(var(--vc-at) + var(--k,0) * 22ms) backwards}
.vv-bottom.vc-in .vv-round>em{animation:vc-pop 320ms var(--vc-ease) calc(var(--vc-at) + 520ms) backwards}
.vv-bottom.vc-in .vv-round>b{animation:vc-fade 260ms linear calc(var(--vc-at) + 200ms + var(--k,0) * 22ms) backwards}
.vv-bottom.vc-in .vv-transport>*{animation:vc-rise 420ms var(--vc-ease) calc(var(--vc-at) + 260ms + var(--k,0) * 60ms) backwards}
html[data-vc-motion=off] .vv :is(.vc-in,.vc-in *,.vc-in::before,.vc-in::after,.vc-in *::before,.vc-in *::after){animation:none!important}
html[data-vc-motion=reduced] .vv :is(.vc-in,.vc-in *,.vc-in::after){animation-name:vc-fade!important;animation-duration:var(--vc-t-fast)!important;animation-delay:0ms!important}
@media (prefers-reduced-motion:reduce){.vv :is(.vc-in,.vc-in *,.vc-in::before,.vc-in::after,.vc-in *::before,.vc-in *::after){animation:none!important}}
@media (max-width:1100px){.vv{grid-template-columns:minmax(0,1fr) 300px}.vv-where{min-width:0}.vv-stamp,.vv-kick,.vv-keys{display:none}.vv-banner .vc-display{--vc-fs:28px}.vv-transport{gap:12px}}
`;

const ICON = {
  play: '<svg viewBox="0 0 16 16"><path d="M4 2.5v11l9.5-5.5z"/></svg>',
  pause: '<svg viewBox="0 0 16 16"><path d="M3.5 2.5h3v11h-3zM9.5 2.5h3v11h-3z"/></svg>',
  prev: '<svg viewBox="0 0 16 16"><path d="M3 3h2v10H3zM13 3v10L6 8z"/></svg>',
  next: '<svg viewBox="0 0 16 16"><path d="M11 3h2v10h-2zM3 3v10l7-5z"/></svg>',
  loop: '<svg viewBox="0 0 16 16"><path d="M3 8a5 5 0 0 1 8.5-3.5L10 6h4.5V1.5L12.9 3.1A6.5 6.5 0 0 0 1.5 8zM13 8a5 5 0 0 1-8.5 3.5L6 10H1.5v4.5l1.6-1.6A6.5 6.5 0 0 0 14.5 8z"/></svg>',
} as const;

const OUTCOME_CHIP: Record<Outcome, string> = { won: "vc-chip vc-chip-teal", lost: "vc-chip vc-chip-coral", traded: "vc-chip vc-chip-gold", disengaged: "vc-chip" };

/** Browser entry: builds the viewer DOM inside `root` and runs the clock. */
export function mountViewer(root: HTMLElement, payload: ViewerPayload, host: ViewerHost): MountedViewer {
  const doc = root.ownerDocument;
  const win = doc.defaultView ?? globalThis;
  const pb = new Playback(payload.clips, { speeds: payload.speeds, startClipId: payload.startClipId });
  const review = new Map(Object.entries(payload.review));
  const indexes = new Map<number, TrackIndex>();
  const indexOf = (i: number) => {
    let idx = indexes.get(i);
    if (!idx) {
      const c = payload.clips[i];
      if (!c) throw new Error("clip out of range");
      indexes.set(i, (idx = new TrackIndex(c.track, c.rays)));
    }
    return idx;
  };
  const maps = new Map(payload.minimaps.map((m) => [m.mapId, m]));
  const fitted = new Map<number, MinimapTransform>();
  const transformOf = (i: number): MinimapTransform => {
    const c = payload.clips[i];
    const known = c?.track.map ? maps.get(c.track.map) : undefined;
    if (known) return known;
    let f = fitted.get(i);
    if (!f) fitted.set(i, (f = fitTransform(c?.track.samples ?? [])));
    return f;
  };
  const images = new Map<string, HTMLImageElement>();
  const imageOf = (m: MinimapTransform): HTMLImageElement | null => {
    if (!m.imageUrl) return null;
    let img = images.get(m.imageUrl);
    if (!img) {
      img = new Image();
      img.src = m.imageUrl;
      images.set(m.imageUrl, img);
    }
    return img.complete && img.naturalWidth > 0 ? img : null;
  };
  const eventsOf = new Map<number, ReturnType<typeof timelineEvents>>();

  // ── DOM ────────────────────────────────────────────────────────────────
  // Every block has a data-vc cue; choreograph() plays the intro once (top bar → stage wipe → rail → rounds →
  // mistake banner), then the window is still: the only moving pixels are the two canvases and the round playhead.
  const style = doc.createElement("style");
  style.textContent = FONTS_CSS + THEME_FULL_CSS + CSS;
  const wrap = div("vc-root vv");

  const top = cue(div("vv-top"), "0");
  const brand = div("vv-brand");
  brand.append(span("vc-mark"), span("vv-word", "Coach"));
  const clipNo = el("b");
  const clipOf = el("i");
  const clipBox = div("vv-clipno");
  clipBox.append(span("vc-label", "Clip"), clipNo, clipOf);
  const pips = div("vv-pips");
  const pipBtns = payload.clips.map((c, i) => {
    const b = el("button", { type: "button", className: "vv-pip", title: `Clip ${i + 1}: ${c.clip.line}` });
    b.addEventListener("click", () => {
      pb.jumpTo(c.clip.id);
      syncControls();
    });
    return b;
  });
  pips.append(...pipBtns);
  const mapName = span("vc-label vv-map");
  const roundLbl = span("vc-label");
  const outcomeChip = span("vc-chip");
  const meta = div("vv-meta");
  meta.append(mapName, roundLbl, outcomeChip);
  const stampV = el("b");
  const stamp = div("vv-stamp");
  stamp.append(span("vc-label", "Replay"), stampV);
  top.append(brand, span("vc-kicker vv-kick", "Clip review"), div("vv-sep"), clipBox, ...(payload.clips.length > 1 ? [pips] : []), div("vv-sep"), meta, div("vv-flex"), stamp);

  const stage = cue(div("vv-stage"), "stage");
  const frameEl = div("vv-frame vc-corners");
  const canvas = el("canvas");
  const tag = div("vv-tag");
  const liveChip = span("vc-chip vc-chip-coral", "Live");
  const tagRow = div("");
  tagRow.append(span("vc-label vc-label-gold", "Minimap · 2D"), liveChip);
  const edge = span("vc-edge-label");
  edge.append(el("b", { textContent: "01" }), "Track · flick · switch");
  tag.append(edge, tagRow);
  const legend = div("vv-legend");
  for (const [k, [cls, color, text]] of ([["", "var(--vc-teal)", "You"], ["", "#2a9d83", "Ally"], ["", "var(--vc-coral)", "Enemy"], ["l", "", "Aim"], ["d", "", "Head"]] as const).entries()) {
    const i = el("i");
    if (cls) i.className = cls;
    if (color) i.style.background = color;
    const s = el("span");
    s.style.setProperty("--k", String(k));
    s.append(i, text);
    legend.append(s);
  }
  const keys = div("vv-keys");
  for (const [k, t] of [["J", "K"], ["Space"], ["L"], ["1", "2", "3"], ["←", "→"]].map((ks, i) => [ks, ["Clip", "Play", "Loop", "Speed", "±1 s"][i] as string] as const)) {
    const s = el("span");
    for (const kk of k) s.append(span("vc-kbd", kk));
    s.dataset.t = t;
    keys.append(s);
  }
  // Mistake banner: edge label, condensed headline (metric + value · outcome), the clip's own line.
  const banner = cue(div("vv-banner"), "banner");
  const bannerEdge = span("vc-edge-label vc-p-label");
  const bannerHead = el("h2", { className: "vc-display vc-p-label" });
  const bannerLine = el("p", { className: "vv-banner-line vc-p-label" });
  banner.append(div("vv-banner-bar vc-p-grow"), bannerEdge, bannerHead, bannerLine);
  frameEl.append(canvas, div("vv-stripes vc-stripe-block"), tag, legend, keys, banner);
  stage.append(frameEl);

  const rail = cue(el("aside", { className: "vv-rail vc-panel" }), "rail");
  const reviewChip = span("vc-chip");
  const head = div("vc-panel-head");
  head.append(span("vc-idx", "03"), el("h3", { className: "vc-title", textContent: "Clip" }), reviewChip);
  const body = div("vv-body vc-scroll");
  const secMetric = sec(0);
  const mName = el("h2", { className: "vv-mname" });
  const bigV = el("b");
  const bigU = el("u");
  const zChip = span("vc-chip vc-chip-gold");
  const big = div("vv-big");
  big.append(bigV, bigU, zChip);
  secMetric.append(labelRow("Dominant weakness"), mName, big);
  const secStats = sec(1);
  const stats = div("vv-stats");
  const [enemyV, weaponV, roundTV, resultV] = ["Enemy", "Weapon", "Round time", "Result"].map((t) => {
    const s = div("vv-stat");
    const b = el("b");
    s.append(span("vc-label", t), b);
    stats.append(s);
    return b;
  }) as [HTMLElement, HTMLElement, HTMLElement, HTMLElement];
  secStats.append(stats);
  const secAim = sec(2);
  const aim = div("vv-aim");
  const [yawV, yawD, pitchV, pitchD] = [0, 1].flatMap(() => {
    const cell = el("div");
    const b = el("b");
    const e = el("em");
    cell.append(b, e);
    aim.append(cell);
    return [b, e];
  }) as [HTMLElement, HTMLElement, HTMLElement, HTMLElement];
  secAim.append(labelRow("Crosshair vs head"), aim);
  const secLine = sec(3);
  const lineP = el("p", { className: "vv-line" });
  secLine.append(labelRow("Read"), lineP);
  const secReview = sec(4);
  secReview.classList.add("vv-review");
  const note = el("textarea", { className: "vv-note vc-scroll", placeholder: "Note for this clip (optional)", maxLength: 2000 });
  const bReview = el("button", { type: "button", className: "vc-cta", title: "Mark this clip reviewed" });
  bReview.append(span("", "Mark reviewed"));
  const msg = span("vv-msg");
  secReview.append(labelRow("Review"), note, bReview, msg);
  body.append(secMetric, secStats, secAim, secLine, secReview);
  rail.append(head, body);

  // Round strip: R1 … Rn (n = the last round with a clip), one marker per clip; a round with clips jumps to its first.
  const bottom = cue(div("vv-bottom"), "bottom");
  const rounds = div("vv-rounds");
  const nRounds = Math.max(1, ...payload.clips.map((c) => c.clip.round + 1));
  const roundBtns = Array.from({ length: nRounds }, (_, r) => {
    const inRound = payload.clips.filter((c) => c.clip.round === r);
    const b = el("button", { type: "button", className: `vv-round${inRound.length ? " has-clip" : ""}` });
    b.style.setProperty("--k", String(r));
    b.append(el("b", { textContent: `R${r + 1}` }));
    for (const c of inRound) {
      const m = el("em");
      m.dataset.outcome = c.clip.outcome;
      b.append(m);
    }
    const first = inRound[0];
    if (first) {
      b.title = `Round ${r + 1}: ${inRound.map((c) => c.clip.line).join(" | ")}`;
      b.addEventListener("click", () => {
        pb.jumpTo(first.clip.id);
        syncControls();
      });
    } else b.tabIndex = -1;
    return b;
  });
  rounds.append(...roundBtns);
  const rHead = div("vv-rhead");

  const transport = div("vv-transport");
  const where = div("vv-where");
  where.style.setProperty("--k", "0");
  const whereRound = el("span");
  const timeCur = el("span");
  const timeTot = el("i");
  const whereB = el("b");
  whereB.append(whereRound, " · ", timeCur, " ", timeTot);
  const hint = el("small");
  hint.append(span("vc-kbd", "J"), "/", span("vc-kbd", "K"), " clips · ", span("vc-kbd", "Space"), " play");
  where.append(whereB, hint);
  const ctl = div("vv-ctl");
  ctl.style.setProperty("--k", "1");
  const bPrev = iconBtn("vc-btn", `${ICON.play.replace("<svg", '<svg class="vv-flip"')}<span>Clip</span>`, "Previous clip (J)");
  const bPlay = iconBtn("vc-btn vv-play", ICON.pause, "Play / pause (Space)");
  const bNext = iconBtn("vc-btn", `<span>Clip</span>${ICON.play}`, "Next clip (K)");
  ctl.append(bPrev, bPlay, bNext);
  const tlBox = div("vv-tl");
  tlBox.style.setProperty("--k", "2");
  const tlCanvas = el("canvas");
  const hover = div("vv-hover");
  tlBox.append(tlCanvas, hover);
  const seg = div("vc-seg vv-seg");
  seg.setAttribute("role", "group");
  seg.setAttribute("aria-label", "Speed");
  seg.style.setProperty("--k", "3");
  const speedBtns = pb.speeds.map((s, i) => el("button", { type: "button", textContent: `${s}×`, title: `Speed ${s}× (${i + 1})` }));
  seg.append(...speedBtns);
  const bLoop = iconBtn("vc-btn vc-btn-ghost vv-loop", `${ICON.loop}<span>Loop</span>`, "Loop the clip (L)");
  bLoop.style.setProperty("--k", "4");
  transport.append(where, ctl, tlBox, seg, bLoop);
  bottom.append(rounds, transport);

  wrap.append(top, stage, rail, bottom);
  root.append(style, wrap);
  choreograph(wrap, { cues: { stage: 120, rail: 280, bottom: 420, banner: 760 } });

  // ── State → DOM ────────────────────────────────────────────────────────
  let shownClip = -1;
  let shownPlaying: boolean | null = null;
  let busy = false;
  const setReviewState = (reviewed: boolean) => {
    reviewChip.className = reviewed ? "vc-chip vc-chip-teal" : "vc-chip";
    reviewChip.textContent = reviewed ? "Reviewed" : "Open";
    pipBtns[pb.clipIndex]?.toggleAttribute("data-reviewed", reviewed);
  };
  const say = (text: string, tone: "ok" | "err" | "" = "") => {
    msg.textContent = text;
    if (tone) msg.dataset.tone = tone;
    else delete msg.dataset.tone;
  };
  pipBtns.forEach((b, i) => b.toggleAttribute("data-reviewed", review.get(payload.clips[i]?.clip.id ?? "")?.status === "reviewed"));

  const syncControls = () => {
    if (shownPlaying !== pb.playing) {
      shownPlaying = pb.playing;
      bPlay.innerHTML = pb.playing ? `${ICON.pause}<span>Pause</span>` : `${ICON.play}<span>Play</span>`;
      bPlay.setAttribute("aria-label", pb.playing ? "Pause" : "Play");
    }
    bLoop.setAttribute("aria-pressed", String(pb.loop));
    const si = pb.speeds.indexOf(pb.speed);
    speedBtns.forEach((b, i) => b.setAttribute("aria-pressed", String(i === si)));
    bPrev.disabled = pb.clipIndex === 0;
    bNext.disabled = pb.clipIndex === pb.clips.length - 1;
    if (shownClip !== pb.clipIndex) {
      const first = shownClip < 0;
      shownClip = pb.clipIndex;
      showClip(first);
    }
  };
  const showClip = (first: boolean) => {
    const ct = pb.clip;
    const c = ct.clip;
    const n = pb.clips.length;
    clipNo.textContent = String(pb.clipIndex + 1).padStart(2, "0");
    clipOf.textContent = `/ ${String(n).padStart(2, "0")}`;
    pipBtns.forEach((b, i) => b.setAttribute("aria-current", String(i === pb.clipIndex)));
    mapName.textContent = ct.track.map ?? "Unknown map";
    roundLbl.textContent = `Round ${c.round + 1}`;
    whereRound.textContent = `Round ${c.round + 1}`;
    roundBtns.forEach((b, r) => b.classList.toggle("is-on", r === c.round));
    roundBtns[c.round]?.append(rHead);
    shown.head = "";
    outcomeChip.className = OUTCOME_CHIP[c.outcome];
    outcomeChip.textContent = c.outcome;
    const m = metricReadout(c.dominant, c.value, c.z);
    mName.textContent = m.label;
    bigV.textContent = m.value;
    bigU.textContent = m.unit;
    zChip.textContent = m.z;
    zChip.title = "Distance from your own baseline";
    enemyV.textContent = c.enemy_agent ?? "Unknown";
    weaponV.textContent = c.weapon ?? "—";
    roundTV.textContent = c.t_round;
    resultV.textContent = c.outcome;
    lineP.textContent = c.line;
    banner.dataset.outcome = c.outcome;
    const no = String(pb.clipIndex + 1).padStart(2, "0");
    bannerEdge.replaceChildren(el("b", { textContent: no }), `Mistake ${pb.clipIndex + 1} of ${n}`, span("vc-sep"), `R${c.round + 1} ${c.t_round}`);
    bannerHead.replaceChildren(`${m.label} ${m.value}${m.unit} `, el("em", { textContent: `· ${c.outcome}` }));
    bannerLine.textContent = c.line;
    timeTot.textContent = `/ ${fmtTime(ct.track.durationMs)}`;
    const r = review.get(c.id);
    note.value = r?.note ?? "";
    setReviewState(r?.status === "reviewed");
    say(`Clip ${pb.clipIndex + 1} of ${n}`);
    if (!first) for (const e of [bigV, mName, stats, lineP, banner]) settle(e);
  };

  const act = (a: ReturnType<typeof keyAction>) => {
    if (!a) return;
    if (a.kind === "prev") pb.prev();
    else if (a.kind === "next") pb.next();
    else if (a.kind === "toggle") pb.toggle();
    else if (a.kind === "loop") pb.toggleLoop();
    else if (a.kind === "speed") {
      const s = pb.speeds[a.index];
      if (s !== undefined) pb.setSpeed(s);
    } else pb.seek(pb.t + a.deltaMs);
    syncControls();
  };
  bPrev.addEventListener("click", () => act({ kind: "prev" }));
  bNext.addEventListener("click", () => act({ kind: "next" }));
  bPlay.addEventListener("click", () => act({ kind: "toggle" }));
  bLoop.addEventListener("click", () => act({ kind: "loop" }));
  speedBtns.forEach((b, i) => b.addEventListener("click", () => act({ kind: "speed", index: i })));
  bReview.addEventListener("click", async () => {
    if (busy) return;
    busy = true;
    bReview.disabled = true;
    const clipId = pb.clip.clip.id;
    const idx = pb.clipIndex;
    try {
      const ack = WriteAck.parse(await host.markReviewed({ clipId, note: note.value.slice(0, 2000) }));
      review.set(clipId, { status: "reviewed", note: note.value || null });
      pipBtns[idx]?.toggleAttribute("data-reviewed", true);
      if (pb.clip.clip.id === clipId) {
        setReviewState(true);
        say(ack.status === "queued" ? "Saved, applies on next start" : "Reviewed", "ok");
      }
    } catch (e) {
      say(`Could not save: ${e instanceof Error ? e.message : String(e)}`, "err");
    } finally {
      busy = false;
      bReview.disabled = false;
    }
  });
  const onKey = (e: KeyboardEvent) => {
    if (e.target === note) return;
    const a = keyAction(e.key);
    if (a) {
      e.preventDefault();
      act(a);
    }
  };
  doc.addEventListener("keydown", onKey);

  // Timeline: click or drag to seek; a hairline follows the pointer.
  let scrubbing = false;
  const seekAt = (clientX: number) => {
    if (!lastScene) return;
    const r = tlCanvas.getBoundingClientRect();
    pb.seek(timelineTime(timelineLayout(r.width, r.height), lastScene, clientX - r.left));
    syncControls();
  };
  tlBox.addEventListener("pointerdown", (e) => {
    scrubbing = true;
    tlBox.setPointerCapture(e.pointerId);
    seekAt(e.clientX);
  });
  tlBox.addEventListener("pointermove", (e) => {
    const r = tlBox.getBoundingClientRect();
    hover.style.transform = `translateX(${Math.round(e.clientX - r.left)}px)`;
    if (scrubbing) seekAt(e.clientX);
  });
  const endScrub = () => (scrubbing = false);
  tlBox.addEventListener("pointerup", endScrub);
  tlBox.addEventListener("pointercancel", endScrub);

  // ── Canvases: static layers cached offscreen, redrawn only when something changed ──
  const stageC = surface(canvas);
  const tlC = surface(tlCanvas);
  const ro = new ResizeObserver((entries) => {
    for (const e of entries) {
      const s = e.target === canvas ? stageC : tlC;
      s.w = e.contentRect.width;
      s.h = e.contentRect.height;
    }
  });
  ro.observe(canvas);
  ro.observe(tlCanvas);

  let lastScene: Scene | null = null;
  let lastKey = "";
  let raf = 0;
  let last = performance.now();
  const shown = { time: "", stamp: "", yaw: "", pitch: "", live: true, head: "" };
  const frame = (now: number) => {
    raf = requestAnimationFrame(frame);
    pb.advance(Math.min(100, now - last));
    last = now;
    if (shownPlaying !== pb.playing) syncControls();
    const dpr = win.devicePixelRatio || 1;
    const i = pb.clipIndex;
    const tf = transformOf(i);
    const img = imageOf(tf);
    const key = `${i}|${pb.t}|${stageC.w}x${stageC.h}|${tlC.w}x${tlC.h}|${dpr}|${img ? 1 : 0}`;
    if (key === lastKey) return; // paused and unchanged: no work at all
    lastKey = key;
    const scene = buildScene(pb.clip, indexOf(i), pb.t, tf, { coneHalfAngleDeg: payload.coneHalfAngleDeg });
    lastScene = scene;

    if (fit(stageC, dpr)) {
      const l = stageLayout(stageC.w, stageC.h);
      const baseKey = `${tf.mapId}|${img ? 1 : 0}|${stageC.cw}x${stageC.ch}`;
      paintBase(stageC, baseKey, dpr, (b) => drawMapBase(b, l, img));
      stageC.ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      drawMapLive(stageC.ctx, scene, l);
    }
    if (fit(tlC, dpr)) {
      const l = timelineLayout(tlC.w, tlC.h);
      let ev = eventsOf.get(i);
      if (!ev) eventsOf.set(i, (ev = timelineEvents(pb.clip.track)));
      const events = ev;
      paintBase(tlC, `${i}|${tlC.cw}x${tlC.ch}`, dpr, (b) => drawTimelineBase(b, scene, l, events));
      tlC.ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      drawPlayhead(tlC.ctx, scene, l);
    }

    setText(timeCur, "time", fmtTime(scene.t, 1));
    const headPct = scene.timeline.durationMs > 0 ? ((scene.timeline.playhead / scene.timeline.durationMs) * 100).toFixed(1) : "0";
    if (shown.head !== headPct) {
      shown.head = headPct;
      rHead.style.transform = `translateX(${headPct}%)`;
    }
    setText(stampV, "stamp", fmtTime(scene.replayT, 1));
    const ray = scene.rays;
    setText(yawV, "yaw", ray ? `${Math.abs(ray.yawErr).toFixed(0)}°` : "—");
    setText(pitchV, "pitch", ray ? `${Math.abs(ray.pitchErr).toFixed(0)}°` : "—");
    yawD.textContent = ray ? (ray.yawErr > 0 ? "Left" : "Right") : "Yaw";
    pitchD.textContent = ray ? (ray.pitchErr > 0 ? "Low" : "High") : "Pitch";
    if (shown.live !== pb.playing) {
      shown.live = pb.playing;
      liveChip.textContent = pb.playing ? "Live" : "Paused";
      liveChip.className = pb.playing ? "vc-chip vc-chip-coral" : "vc-chip";
    }
  };
  syncControls();
  raf = requestAnimationFrame(frame);

  return {
    playback: pb,
    destroy() {
      cancelAnimationFrame(raf);
      ro.disconnect();
      doc.removeEventListener("keydown", onKey);
      style.remove();
      wrap.remove();
    },
  };

  // ── helpers ────────────────────────────────────────────────────────────
  interface Surface {
    canvas: HTMLCanvasElement;
    ctx: CanvasRenderingContext2D;
    base: HTMLCanvasElement;
    baseCtx: CanvasRenderingContext2D;
    baseKey: string;
    w: number;
    h: number;
    cw: number;
    ch: number;
  }
  function surface(c: HTMLCanvasElement): Surface {
    const base = doc.createElement("canvas");
    const ctx = c.getContext("2d");
    const baseCtx = base.getContext("2d");
    if (!ctx || !baseCtx) throw new Error("Canvas 2D is not available");
    return { canvas: c, ctx, base, baseCtx, baseKey: "", w: c.clientWidth, h: c.clientHeight, cw: 0, ch: 0 };
  }
  /** Sizes the backing store to the element; false when there is nothing to draw. */
  function fit(s: Surface, dpr: number): boolean {
    if (s.w <= 0 || s.h <= 0) return false;
    const cw = Math.round(s.w * dpr);
    const ch = Math.round(s.h * dpr);
    if (s.cw !== cw || s.ch !== ch) {
      s.canvas.width = s.base.width = s.cw = cw;
      s.canvas.height = s.base.height = s.ch = ch;
      s.baseKey = "";
    }
    return true;
  }
  /** Repaints the cached static layer when its key changes, then blits it. */
  function paintBase(s: Surface, key: string, dpr: number, draw: (ctx: CanvasRenderingContext2D) => void): void {
    if (s.baseKey !== key) {
      s.baseKey = key;
      s.baseCtx.setTransform(1, 0, 0, 1, 0, 0);
      s.baseCtx.clearRect(0, 0, s.cw, s.ch);
      s.baseCtx.setTransform(dpr, 0, 0, dpr, 0, 0);
      draw(s.baseCtx);
    }
    s.ctx.setTransform(1, 0, 0, 1, 0, 0);
    s.ctx.clearRect(0, 0, s.cw, s.ch);
    s.ctx.drawImage(s.base, 0, 0);
  }
  function setText(e: HTMLElement, k: "time" | "stamp" | "yaw" | "pitch", v: string): void {
    if (shown[k] === v) return;
    shown[k] = v;
    e.textContent = v;
  }
  /** Small settle on clip change (user action, never during playback). Skipped when motion is reduced/off. */
  function settle(e: HTMLElement): void {
    const m = doc.documentElement.dataset.vcMotion;
    if (m === "off" || m === "reduced" || win.matchMedia?.("(prefers-reduced-motion: reduce)").matches) return;
    e.animate?.([{ opacity: 0, transform: "translate3d(0,8px,0)" }, { opacity: 1, transform: "none" }], { duration: 320, easing: "cubic-bezier(.16,1,.3,1)" });
  }
  function el<K extends keyof HTMLElementTagNameMap>(tag: K, props: Partial<HTMLElementTagNameMap[K]> = {}): HTMLElementTagNameMap[K] {
    return Object.assign(doc.createElement(tag), props);
  }
  function div(className: string): HTMLDivElement {
    return el("div", { className });
  }
  function span(className: string, text = ""): HTMLSpanElement {
    return el("span", { className, textContent: text });
  }
  function sec(i: number): HTMLElement {
    const s = el("section", { className: "vv-sec" });
    s.style.setProperty("--k", String(i));
    return s;
  }
  function labelRow(text: string): HTMLDivElement {
    const d = div("vc-label");
    d.append(span("", text), el("i", { className: "vc-ruler" }));
    return d;
  }
  function cue<T extends HTMLElement>(e: T, at: string): T {
    e.dataset.vc = at;
    return e;
  }
  function iconBtn(className: string, svg: string, title: string): HTMLButtonElement {
    const b = el("button", { type: "button", className, title });
    b.setAttribute("aria-label", title);
    b.innerHTML = svg;
    return b;
  }
}
