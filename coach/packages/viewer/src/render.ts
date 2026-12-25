import type { TrackEvent } from "@vaim-coach/contracts";
import { COLOR, FONT } from "@vaim-coach/ui-theme";
import { errorText, type Scene } from "./scene.js";
import type { MapPoint } from "./minimap.js";

/** The subset of CanvasRenderingContext2D the viewer uses (tests pass a recorder). */
export type Ctx2D = Pick<
  CanvasRenderingContext2D,
  | "save"
  | "restore"
  | "clearRect"
  | "fillRect"
  | "strokeRect"
  | "beginPath"
  | "closePath"
  | "moveTo"
  | "lineTo"
  | "arc"
  | "fill"
  | "stroke"
  | "fillText"
  | "drawImage"
  | "setLineDash"
  | "rect"
  | "clip"
> & {
  fillStyle: unknown;
  strokeStyle: unknown;
  lineWidth: number;
  globalAlpha: number;
  font: string;
  textAlign: CanvasTextAlign;
  textBaseline: CanvasTextBaseline;
};

/** Canvas palette, taken from the shared design tokens (VALORANT client look). */
export const COLORS = {
  bg: COLOR.navy,
  mapBg: COLOR.navy2,
  grid: "rgba(236,232,225,0.05)",
  frame: COLOR.line2,
  me: COLOR.teal,
  ally: "#2a9d83",
  enemy: COLOR.coral,
  cone: "rgba(236,232,225,0.09)",
  coneEdge: "rgba(236,232,225,0.22)",
  aimRay: COLOR.paper,
  headRay: COLOR.gold,
  target: COLOR.gold,
  tick: COLOR.paperFaint,
  /** Top-3 clips on the timeline (§8: "top 3 in red"). */
  top: COLOR.coral,
  current: COLOR.paper,
  marker: COLOR.coral,
  loop: "rgba(200,170,110,0.13)",
  loopEdge: "rgba(200,170,110,0.6)",
  playhead: COLOR.coral,
  text: COLOR.paper,
  dim: COLOR.paperDim,
  label: COLOR.ink,
} as const;

export const TIMELINE_H = 44;

export interface Layout {
  width: number;
  height: number;
  /** Map square: origin + side, px. */
  map: { x: number; y: number; size: number };
  timeline: { x: number; y: number; w: number; h: number };
}

/** One canvas holding map + timeline (drawScene). */
export function layout(width: number, height: number): Layout {
  const size = Math.max(10, Math.min(width, height - TIMELINE_H - 28));
  return {
    width,
    height,
    map: { x: (width - size) / 2, y: 24, size },
    timeline: { x: 12, y: height - TIMELINE_H, w: width - 24, h: TIMELINE_H - 8 },
  };
}

/** Map-only canvas (the viewer's stage): the largest centred square, with room for edge ticks. */
export function stageLayout(width: number, height: number, pad = 34): Layout {
  const size = Math.max(10, Math.min(width, height) - 2 * pad);
  return { width, height, map: { x: Math.round((width - size) / 2), y: Math.round((height - size) / 2), size: Math.round(size) }, timeline: { x: 0, y: height, w: 0, h: 0 } };
}

/** Timeline-only canvas (the transport bar). Leaves a small inset so the playhead cap stays visible. */
export function timelineLayout(width: number, height: number, inset = 8): Layout {
  return { width, height, map: { x: 0, y: 0, size: 0 }, timeline: { x: inset, y: 6, w: Math.max(1, width - 2 * inset), h: Math.max(1, height - 12) } };
}

/** Timeline x (px) → round time (ms). Used for click-to-seek. */
export function timelineTime(l: Layout, scene: Scene, px: number): number {
  const f = (px - l.timeline.x) / l.timeline.w;
  return Math.min(1, Math.max(0, f)) * scene.timeline.durationMs;
}

const font = (weight: number, px: number) => `${weight} ${px}px ${FONT}`;

/** Everything in one canvas (tests, exports). The viewer window splits this over two cached canvases. */
export function drawScene(ctx: Ctx2D, scene: Scene, l: Layout, image: CanvasImageSource | null = null): void {
  ctx.save();
  ctx.fillStyle = COLORS.bg;
  ctx.fillRect(0, 0, l.width, l.height);
  drawMapBase(ctx, l, image);
  drawMapLive(ctx, scene, l);
  drawTimelineBase(ctx, scene, l);
  drawPlayhead(ctx, scene, l);
  ctx.restore();
}

/** Static map layer: square, minimap image, grid, hairline frame, edge ticks. Draw once per size/map and cache. */
export function drawMapBase(ctx: Ctx2D, l: Layout, image: CanvasImageSource | null): void {
  const { x, y, size } = l.map;
  ctx.save();
  ctx.fillStyle = COLORS.mapBg;
  ctx.fillRect(x, y, size, size);
  if (image) {
    ctx.globalAlpha = 0.92;
    ctx.drawImage(image, x, y, size, size);
    ctx.globalAlpha = 1;
  }
  // 10×10 grid, hairline.
  ctx.strokeStyle = COLORS.grid;
  ctx.lineWidth = 1;
  ctx.beginPath();
  for (let i = 1; i < 10; i++) {
    const p = Math.round(x + (size * i) / 10) + 0.5;
    const q = Math.round(y + (size * i) / 10) + 0.5;
    ctx.moveTo(p, y);
    ctx.lineTo(p, y + size);
    ctx.moveTo(x, q);
    ctx.lineTo(x + size, q);
  }
  ctx.stroke();
  // Frame.
  ctx.strokeStyle = COLORS.frame;
  ctx.strokeRect(Math.round(x) + 0.5, Math.round(y) + 0.5, Math.round(size) - 1, Math.round(size) - 1);
  // Edge ticks outside the square: every 2 %, longer every 10 %, labelled 01-10.
  ctx.beginPath();
  for (let i = 0; i <= 50; i++) {
    const major = i % 5 === 0;
    const len = major ? 7 : 3;
    const p = Math.round(x + (size * i) / 50) + 0.5;
    const q = Math.round(y + (size * i) / 50) + 0.5;
    ctx.moveTo(p, y - 4);
    ctx.lineTo(p, y - 4 - len);
    ctx.moveTo(p, y + size + 4);
    ctx.lineTo(p, y + size + 4 + len);
    ctx.moveTo(x - 4, q);
    ctx.lineTo(x - 4 - len, q);
    ctx.moveTo(x + size + 4, q);
    ctx.lineTo(x + size + 4 + len, q);
  }
  ctx.strokeStyle = COLORS.frame;
  ctx.stroke();
  if (size > 240) {
    ctx.font = font(600, 9);
    ctx.fillStyle = COLORS.tick;
    ctx.textBaseline = "middle";
    ctx.textAlign = "center";
    const cols = "ABCDEFGHIJ";
    for (let i = 0; i < 10; i++) {
      ctx.fillText(cols[i] as string, x + (size * (i + 0.5)) / 10, y - 18);
      ctx.textAlign = "right";
      ctx.fillText(String(i + 1).padStart(2, "0"), x - 16, y + (size * (i + 0.5)) / 10);
      ctx.textAlign = "center";
    }
  }
  ctx.restore();
}

/** Moving map layer: cone, rays, events, players. */
export function drawMapLive(ctx: Ctx2D, scene: Scene, l: Layout): void {
  const P = (p: MapPoint) => [l.map.x + p.x * l.map.size, l.map.y + p.y * l.map.size] as const;
  ctx.save();
  ctx.beginPath();
  ctx.rect(l.map.x, l.map.y, l.map.size, l.map.size);
  ctx.clip();
  ctx.font = font(600, 11);
  ctx.textBaseline = "middle";

  if (scene.cone && scene.cone.length > 2) {
    ctx.fillStyle = COLORS.cone;
    ctx.strokeStyle = COLORS.coneEdge;
    ctx.lineWidth = 1;
    ctx.beginPath();
    scene.cone.forEach((p, i) => (i === 0 ? ctx.moveTo(...P(p)) : ctx.lineTo(...P(p))));
    ctx.closePath();
    ctx.fill();
    ctx.stroke();
  }

  if (scene.rays) {
    const { eye, aim, head } = scene.rays;
    ctx.lineWidth = 1.5;
    ctx.strokeStyle = COLORS.headRay;
    ctx.setLineDash([5, 4]);
    line(ctx, P(eye), P(head));
    ctx.setLineDash([]);
    ctx.strokeStyle = COLORS.aimRay;
    line(ctx, P(eye), P(aim));
    const [ax, ay] = P(aim);
    ctx.fillStyle = COLORS.aimRay;
    ctx.beginPath();
    ctx.arc(ax, ay, 2.5, 0, Math.PI * 2);
    ctx.fill();
    // Error tag: ink plate with a gold edge, next to the head.
    const [hx, hy] = P(head);
    const text = errorText(scene.rays.yawErr, scene.rays.pitchErr);
    const w = 8 + text.length * 6.2;
    const tx = Math.min(hx + 14, l.map.x + l.map.size - w - 4);
    const ty = Math.max(hy - 32, l.map.y + 4);
    ctx.fillStyle = COLORS.label;
    ctx.globalAlpha = 0.88;
    ctx.fillRect(tx, ty, w, 18);
    ctx.globalAlpha = 1;
    ctx.fillStyle = COLORS.headRay;
    ctx.fillRect(tx, ty, 2, 18);
    ctx.textAlign = "left";
    ctx.fillStyle = COLORS.text;
    ctx.fillText(text, tx + 8, ty + 9.5);
  }

  for (const e of scene.events) {
    const k = Math.max(0, 1 - e.age / 400);
    ctx.globalAlpha = Math.max(0.15, k);
    ctx.strokeStyle = e.kind === "shot" ? COLORS.aimRay : COLORS.enemy;
    ctx.lineWidth = e.kind === "shot" ? 1 : 1.5;
    const [x, y] = P(e);
    const r = (e.kind === "shot" ? 7 : 10) + (1 - k) * 6;
    ctx.beginPath();
    ctx.arc(x, y, r, 0, Math.PI * 2);
    ctx.stroke();
  }
  ctx.globalAlpha = 1;

  for (const d of scene.dots) {
    const [x, y] = P(d);
    const color = d.isMe ? COLORS.me : d.team === "ally" ? COLORS.ally : COLORS.enemy;
    if (!d.alive) {
      ctx.globalAlpha = 0.7;
      ctx.strokeStyle = color;
      ctx.lineWidth = 2;
      line(ctx, [x - 4, y - 4], [x + 4, y + 4]);
      line(ctx, [x - 4, y + 4], [x + 4, y - 4]);
      ctx.globalAlpha = 1;
      continue;
    }
    const r = d.isMe || d.target ? 6 : 4.5;
    ctx.fillStyle = color;
    ctx.beginPath();
    ctx.arc(x, y, r, 0, Math.PI * 2);
    ctx.fill();
    if (d.isMe) {
      ctx.strokeStyle = COLORS.text;
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.arc(x, y, r + 2.5, 0, Math.PI * 2);
      ctx.stroke();
    }
    if (d.target) {
      // Gold corner brackets around the clip's enemy.
      ctx.strokeStyle = COLORS.target;
      ctx.lineWidth = 1.5;
      const s = 11;
      const c = 4;
      ctx.beginPath();
      for (const [sx, sy] of [[-1, -1], [1, -1], [1, 1], [-1, 1]] as const) {
        ctx.moveTo(x + sx * s, y + sy * (s - c));
        ctx.lineTo(x + sx * s, y + sy * s);
        ctx.lineTo(x + sx * (s - c), y + sy * s);
      }
      ctx.stroke();
    }
    if (d.agent && (d.isMe || d.target)) {
      ctx.fillStyle = d.target ? COLORS.target : COLORS.text;
      ctx.textAlign = "left";
      ctx.fillText(d.agent.toUpperCase(), x + 15, y + 1);
    }
  }
  ctx.restore();
}

/** Static timeline layer: second ticks, loop window, engagement ticks, my shots/damage/kills. Cache per clip + size. */
export function drawTimelineBase(ctx: Ctx2D, scene: Scene, l: Layout, events: readonly TrackEvent[] = []): void {
  const { x, y, w, h } = l.timeline;
  const tl = scene.timeline;
  const X = (t: number) => x + (tl.durationMs > 0 ? (t / tl.durationMs) * w : 0);
  const base = Math.round(y + h) - 0.5;
  ctx.save();
  // Loop window.
  ctx.fillStyle = COLORS.loop;
  ctx.fillRect(X(tl.loop.fromT), y, Math.max(1, X(tl.loop.toT) - X(tl.loop.fromT)), h);
  ctx.strokeStyle = COLORS.loopEdge;
  ctx.lineWidth = 1;
  ctx.beginPath();
  for (const t of [tl.loop.fromT, tl.loop.toT]) {
    const px = Math.round(X(t)) + 0.5;
    ctx.moveTo(px, y);
    ctx.lineTo(px, y + h);
  }
  ctx.stroke();
  // Second ticks (taller every 5 s), and the baseline.
  ctx.strokeStyle = COLORS.tick;
  ctx.beginPath();
  ctx.moveTo(x, base);
  ctx.lineTo(x + w, base);
  const pxPerS = tl.durationMs > 0 ? (w * 1000) / tl.durationMs : 0;
  if (pxPerS >= 3) {
    for (let s = 0; s * 1000 <= tl.durationMs; s++) {
      const px = Math.round(X(s * 1000)) + 0.5;
      const len = s % 5 === 0 ? 6 : 3;
      ctx.moveTo(px, base);
      ctx.lineTo(px, base - len);
    }
  }
  ctx.stroke();
  // Engagements: bars from the baseline; top-3 coral, the current clip full height.
  for (const k of tl.ticks) {
    ctx.fillStyle = k.top ? COLORS.top : k.current ? COLORS.current : COLORS.tick;
    const tw = Math.max(2, X(k.endT) - X(k.t));
    const th = k.current ? h * 0.5 : k.top ? h * 0.32 : h * 0.2;
    ctx.fillRect(X(k.t), y + h - th, tw, th);
  }
  // My shots (short), damage (taller), kills (diamond) along the top edge. Paths only, never rects.
  ctx.strokeStyle = COLORS.marker;
  ctx.fillStyle = COLORS.marker;
  for (const e of events) {
    const px = Math.round(X(e.t)) + 0.5;
    if (e.kind === "kill") {
      ctx.globalAlpha = 1;
      ctx.beginPath();
      ctx.moveTo(px, y - 1);
      ctx.lineTo(px + 4, y + 3);
      ctx.lineTo(px, y + 7);
      ctx.lineTo(px - 4, y + 3);
      ctx.closePath();
      ctx.fill();
      continue;
    }
    ctx.globalAlpha = e.kind === "shot" ? 0.55 : 1;
    ctx.lineWidth = e.kind === "shot" ? 1 : 2;
    ctx.beginPath();
    ctx.moveTo(px, y + 1);
    ctx.lineTo(px, y + (e.kind === "shot" ? 6 : 10));
    ctx.stroke();
  }
  ctx.restore();
}

/** Moving timeline layer: progress line + crisp coral playhead with a cap. */
export function drawPlayhead(ctx: Ctx2D, scene: Scene, l: Layout): void {
  const { x, y, w, h } = l.timeline;
  const tl = scene.timeline;
  const px = Math.round(x + (tl.durationMs > 0 ? (tl.playhead / tl.durationMs) * w : 0)) + 0.5;
  const base = Math.round(y + h) - 0.5;
  ctx.save();
  ctx.strokeStyle = COLORS.playhead;
  ctx.lineWidth = 2;
  line(ctx, [x, base], [px, base]);
  ctx.lineWidth = 2;
  line(ctx, [px, y - 4], [px, y + h + 3]);
  ctx.fillStyle = COLORS.playhead;
  ctx.beginPath();
  ctx.moveTo(px - 5, y - 6);
  ctx.lineTo(px + 5, y - 6);
  ctx.lineTo(px, y - 1);
  ctx.closePath();
  ctx.fill();
  ctx.restore();
}

function line(ctx: Ctx2D, a: readonly [number, number], b: readonly [number, number]): void {
  ctx.beginPath();
  ctx.moveTo(a[0], a[1]);
  ctx.lineTo(b[0], b[1]);
  ctx.stroke();
}
