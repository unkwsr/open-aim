// The Coach screen: a full screen under the game's top bar with one reading order. Top line: which match this is and
// how it went. Stage: the one thing to fix as a plain sentence ("Your flick landed 6.2° off the head"), what is usual
// for this player, what the term means, Watch / Train, and next to it the same miss drawn to scale. Below, left to
// right: the other weaknesses in the same shape (their scales share one ruler, so they compare) and progress over
// time. Every other state (connecting, off, analyzing, new patch, failed, no match yet, clean) fills the same places.
// Pure DOM from the PanelState contract; never innerHTML for data. Knows nothing about openVaim.
// Motion: one intro per open (the screen wipes in, then the parts at their choreograph() cues, top to bottom).
// Re-renders after the intro stay still; nothing runs while the screen is hidden. Esc or a press on the top bar closes it.
import type { MetricName, PanelState } from "@vaim-coach/contracts";
import { choreograph } from "@vaim-coach/ui-theme";
import { ensureStyles } from "./styles.js";

export type PanelAction =
  | { type: "watchClip"; clipId: string }
  | { type: "trainClip"; clipId: string }
  | { type: "runWarmup" }
  | { type: "updateAll" };

export interface PanelView {
  readonly element: HTMLElement;
  setState(state: PanelState): void;
  /** Coach was asked for a state: with no answer within ANSWER_MS the screen says Coach is not running. */
  awaitAnswer(): void;
  mode(): PanelMode;
  show(): void;
  hide(): void;
  toggle(): boolean;
  isOpen(): boolean;
  destroy(): void;
}

export const EMPTY_STATE: PanelState = {
  unreviewed: 0, lastReplay: null, clips: [], health: "ok",
  update: { coach: "current", openVaim: "unknown", parser: "current" },
};

/** Intro cues (ms from open), in reading order. */
export const CUES = { head: 120, hero: 200, pic: 380, next: 560 } as const;
/** How long the open intro may run before the panel drops its animations (last cue + its longest part, with margin). */
export const INTRO_MS = 1800;

function el<K extends keyof HTMLElementTagNameMap>(tag: K, cls?: string, text?: string): HTMLElementTagNameMap[K] {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text !== undefined) e.textContent = text;
  if (e instanceof HTMLButtonElement) e.type = "button";
  return e;
}

/** Marks an element for the intro: data-vc cue ("" = previous + stagger). */
function cue<T extends HTMLElement>(e: T, at = ""): T {
  e.dataset.vc = at;
  return e;
}

export function updateLine(u: PanelState["update"]): string | null {
  const parts: string[] = [];
  if (u.openVaim === "available") parts.push("openVaim update available");
  if (u.coach === "available") parts.push("Coach update available");
  if (u.coach === "downloading") parts.push("Coach update downloading");
  if (u.coach === "held") parts.push("Coach update on hold (canary failed)");
  if (u.parser === "available") parts.push("Replay parser update available");
  if (u.parser === "waiting") parts.push("Waiting for a replay parser for this VALORANT patch");
  return parts.length ? parts.join(" · ") : null;
}

type Say = readonly [before: string, value: string, after: string];
/** A metric in plain words (template text, never LLM). Every metric is lower-is-better. */
interface Words {
  name: string;
  /** What happened in this fight; the value (with its unit) stands out in the middle. */
  say(v: string, signed: number): Say;
  usual(v: string): string;
  /** "<name> is ...": what the term means. */
  means: string;
}
export const METRIC_TEXT: Record<MetricName, Words> = {
  xhair_yaw_err: { name: "Crosshair placement", say: (v, n) => ["Your crosshair was ", v, ` to the ${n > 0 ? "left" : "right"} of the enemy`], usual: (v) => `You are usually ${v} off.`,
    means: "how far you still have to turn when an enemy appears" },
  xhair_pitch_err: { name: "Crosshair height", say: (v, n) => ["Your crosshair was ", v, ` too ${n > 0 ? "low" : "high"}`], usual: (v) => `You are usually ${v} off.`,
    means: "how far above or below the head you aim when an enemy appears" },
  flick_err: { name: "Flick error", say: (v) => ["Your flick landed ", v, " off the head"], usual: (v) => `You usually miss by ${v}.`,
    means: "the gap between your crosshair and the head at your first shot" },
  overshoot: { name: "Overshoot", say: (v) => ["You swung ", v, " past the enemy"], usual: (v) => `You usually go ${v} too far.`,
    means: "how far your crosshair flies past the enemy before you shoot" },
  t_first_shot: { name: "First shot", say: (v) => ["You took ", v, " to shoot"], usual: (v) => `You usually need ${v}.`,
    means: "the time from seeing the enemy to your first bullet" },
  t_first_dmg: { name: "First hit", say: (v) => ["You took ", v, " to land a hit"], usual: (v) => `You usually need ${v}.`,
    means: "the time from seeing the enemy to your first hit" },
  moving_shot_share: { name: "Shooting while moving", say: (v) => ["You fired ", v, " of your shots while moving"], usual: (v) => `It is usually ${v}.`,
    means: "the share of bullets you fired while too fast on your feet to shoot straight" },
  off_head_share: { name: "Head level", say: (v) => ["Your aim was off head height ", v, " of the time"], usual: (v) => `It is usually ${v}.`,
    means: "the share of the fight before your first shot with your crosshair above or below the head" },
  settle_ms: { name: "Settling", say: (v) => ["Your aim needed ", v, " to settle"], usual: (v) => `You usually need ${v}.`,
    means: "the time until your crosshair stops on the enemy" },
};

/** Units of the metrics (mirrors contracts METRIC_UNITS; a type import keeps zod out of the in-page bundle). */
const UNIT: Record<MetricName, "deg" | "ms" | "share"> = {
  xhair_yaw_err: "deg", xhair_pitch_err: "deg", flick_err: "deg", overshoot: "deg",
  t_first_shot: "ms", t_first_dmg: "ms", moving_shot_share: "share", off_head_share: "share", settle_ms: "ms",
};

/** A metric value as big number + unit: 12.4 / ° , 212 / ms , 61 / %. */
export function metricValue(metric: MetricName, value: number): { value: string; unit: string } {
  const unit = UNIT[metric];
  const v = Math.abs(value);
  if (unit === "deg") return { value: v.toFixed(v < 10 ? 1 : 0), unit: "°" };
  if (unit === "ms") return { value: String(Math.round(v)), unit: "ms" };
  return { value: String(Math.round(v * 100)), unit: "%" };
}

const textOf = (m: MetricName, value: number) => { const v = metricValue(m, value); return v.unit === "ms" ? `${v.value} ms` : v.value + v.unit; };

type Clip = PanelState["clips"][number];
export interface Weakness { metric: MetricName; clips: Clip[]; worst: Clip }

/** Clips grouped by their dominant metric, worst first (largest |z|). */
export function weaknesses(clips: readonly Clip[]): Weakness[] {
  const by = new Map<MetricName, Clip[]>();
  for (const c of clips) by.set(c.dominant, [...(by.get(c.dominant) ?? []), c]);
  const out: Weakness[] = [];
  for (const [metric, list] of by) {
    const worst = list.reduce((a, b) => (Math.abs(b.z) > Math.abs(a.z) ? b : a));
    out.push({ metric, clips: list, worst });
  }
  return out.sort((a, b) => Math.abs(b.worst.z) - Math.abs(a.worst.z));
}

type CarryOver = NonNullable<PanelState["carryOver"]>[number];
const SVG = "http://www.w3.org/2000/svg";
function svgEl(tag: string, attrs: Record<string, string | number>, text?: string): SVGElement {
  const e = document.createElementNS(SVG, tag);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, String(v));
  if (text) e.textContent = text;
  return e;
}

/** The picture's enemy stands 15 m away: one metre there is 3.82° of view, 1 cm is 0.0382°. */
const DEG_PER_CM = 0.0382;
/** Rifle run speed 5.4 m/s: what a running enemy covers per ms, in degrees at 15 m. */
const DEG_PER_MS = 0.54 * DEG_PER_CM;
/** An enemy in cm, the middle of the head at 0,0: legs, upper body, head, rifle, seams. */
const ENEMY = ["M-19 92H19L24 112 20 134 23 161 27 168H9L7 136 1 108-6 136-8 168H-26L-22 161-20 134-24 112Z",
  "M-8 15H8L11 20 25 25 32 40 34 57 20 64 18 78 20 94H-20L-18 78-20 62-34 55-32 38-25 25-11 20Z",
  "M-7-15L1-17 8-13 11-4 9 6 4 13H-4L-9 6-11-4Z",
  "M-40 41L-24 46-6 50 18 57 21 64 31 68 29 75 14 69 6 66 3 78-4 76-2 64-12 60-15 68-21 66-19 57-41 47Z",
  "M-8-3H8M-12 21L-9 44M12 21L10 50M-19 84H19M-22 112H-10M12 112H22"];
/** Head to floor, in degrees. */
const TALL = 168 * DEG_PER_CM;
const PW = 760;

/** The weakness drawn to scale: a miss next to the head, a delay as the way a running enemy covers, a share as ten bars. */
function picture(clip: Clip): { svg: SVGElement; caption: string } {
  const svg = svgEl("svg", { "aria-hidden": "true" });
  const size = (h: number) => svg.setAttribute("viewBox", `0 0 ${PW} ${Math.round(h)}`);
  const enemy = (x: number, y: number, k: number, cls: string) => {
    const g = svgEl("g", { class: `vc-pic-${cls}`, transform: `translate(${x.toFixed(1)} ${y.toFixed(1)}) scale(${(k * DEG_PER_CM).toFixed(3)})` });
    g.append(...ENEMY.map((d) => svgEl("path", { d })));
    svg.append(g);
  };
  const line = (cls: string, d: string) => svg.append(svgEl("path", { d, class: cls }));
  const note = (x: number, y: number, text: string, cls = "") => svg.append(svgEl("text", { x: x.toFixed(1), y: y.toFixed(1), class: cls }, text));
  const v = Math.abs(clip.value), usual = clip.usual ?? 0, unit = UNIT[clip.dominant];
  if (unit === "share") {
    for (let i = 0; i < 10; i++) line(i < Math.round(v * 10) ? "vc-pic-bad" : "vc-pic-rest", `M${82 + i * 60} 10h38l-14 210h-38Z`);
    size(230);
    return { svg, caption: clip.dominant === "moving_shot_share" ? "Each bar is a tenth of your shots. Red ones were fired on the move." : "Each bar is a tenth of the time. Red is off head height." };
  }
  if (unit === "ms") {
    const far = v * DEG_PER_MS, normal = usual * DEG_PER_MS, k = Math.min(46, 560 / Math.max(far, normal));
    const x0 = (PW - far * k) / 2, y = 62, foot = y + TALL * k + 16;
    enemy(x0, y, k, "ghost");
    if (usual) { enemy(x0 + normal * k, y, k, "ghost"); note(x0 + normal * k, 24, "your usual", "is-good"); }
    enemy(x0 + far * k, y, k, "enemy");
    line("vc-pic-miss", `M${x0} ${foot}H${x0 + far * k}`);
    note(x0, foot + 28, "you see them");
    note(x0 + far * k, foot + 28, "this fight", "is-bad");
    size(foot + 38);
    return { svg, caption: "How far a running enemy gets in that time, seen from 15 m." };
  }
  const tall = clip.dominant === "xhair_pitch_err", side = clip.dominant === "xhair_yaw_err" && clip.value > 0 ? -1 : 1, down = clip.value > 0 ? 1 : -1;
  const k = Math.min(46, (tall ? 330 : 520) / Math.max(v, usual * 1.5, 1)), ring = usual * k;
  const x = tall ? PW / 2 : PW / 2 - (side * v * k) / 2, y = Math.max(40, ring + 6, tall && down < 0 ? v * k + 30 : 0);
  const cx = tall ? x : x + side * v * k, cy = tall ? y + down * v * k : y;
  enemy(x, y, k, "enemy");
  if (usual) {
    svg.append(svgEl("circle", { cx: x, cy: y, r: ring.toFixed(1), class: "vc-pic-usual" }));
    note(x - side * (ring + 58), y + 6, "your usual", "is-good");
  }
  line("vc-pic-miss", `M${x} ${y}L${cx} ${cy}`);
  line("vc-pic-cross", `M${cx - 24} ${cy}h16M${cx + 8} ${cy}h16M${cx} ${cy - 24}v16M${cx} ${cy + 8}v16`);
  note(tall ? cx + 100 : cx, tall ? cy + 6 : cy + 54, clip.dominant === "flick_err" ? "your shot" : "your crosshair", "is-bad");
  size(Math.max(y + TALL * k, cy + 30) + 6);
  return { svg, caption: "To scale for an enemy 15 m away." };
}

const canUpdate = (u: PanelState["update"]) => u.openVaim === "available" || u.coach === "available" || u.parser === "available";

/**
 * What Coach is doing, for the screen and the top-bar button: `connecting` until the first state arrives,
 * `offline` when Coach stopped answering or reports no game link, `analyzing` while the last replay is in the pipeline.
 */
export type PanelMode = "connecting" | "offline" | "analyzing" | "waiting" | "failed" | "empty" | "ready";
const BUSY = ["queued", "converting", "ingesting", "analyzing"] as const;
const BUSY_LABEL = ["In line", "Unpacking", "Reading", "Measuring"] as const;
export function panelMode(state: PanelState, link: boolean | null): PanelMode {
  if (link === false || state.health === "down") return "offline";
  if (link === null) return "connecting";
  const s = state.lastReplay?.status;
  if (!s) return "empty";
  if ((BUSY as readonly string[]).includes(s)) return "analyzing";
  return s === "waiting_for_parser" ? "waiting" : s === "failed" ? "failed" : "ready";
}
/** The status in the top line, per mode. */
const STATUS: Record<PanelMode, string> = {
  connecting: "Connecting", offline: "Not connected", analyzing: "Reading a match", waiting: "Coach is on", failed: "Coach is on", empty: "Coach is on", ready: "Coach is on",
};
/** The stage without a weakness to show: tag, headline, what happens next (template text, never LLM). */
const STAGE: Record<PanelMode, readonly [tag: string, say: string, text: string]> = {
  connecting: ["One moment", "Connecting to Coach", "This takes a few seconds."],
  offline: ["One moment", "Coach is not running", "It comes back by itself in a moment. If it does not, restart the game."],
  analyzing: ["New match", "Coach is reading your match", "The first thing to fix shows up here when it is done."],
  waiting: ["New VALORANT patch", "Coach can't read this patch yet", "It needs an update first, then it reads this match by itself."],
  failed: ["That didn't work", "Coach couldn't read this match", "Your next match gets a fresh try."],
  empty: ["No match yet", "Play a VALORANT match", "Coach finds the replay by itself and shows you the one thing to fix first."],
  ready: ["Clean match", "Nothing stood out", "No fight was clearly worse than your usual level."],
};
/** How Coach works, in the places of the weaknesses while there are none. */
const HOW = [
  ["You play", "Coach picks up every new VALORANT replay on this PC."],
  ["Coach measures", "Each fight is compared with how you usually aim."],
  ["You fix one thing", "Watch the moment again, then train exactly that."],
] as const;
/** How long the panel waits for Coach's answer after it asked, before it says Coach is not running. */
export const ANSWER_MS = 3500;

/** The order of the weaknesses, in words. */
const ORDER = ["Fix this first", "Then this", "After that"] as const;
const OUTCOME: Record<Clip["outcome"], string> = {
  won: "You won this fight.", lost: "You lost this fight.", traded: "A teammate traded you.", disengaged: "The fight broke off.",
};
const TREND: Record<CarryOver["trend"], string> = { better: "getting better", worse: "getting worse", same: "holding steady" };

/** "13–11" → "Won 13–11" and its tone; my rounds come first. */
function result(score: string): { text: string; tone: string } {
  const m = /^(\d+)\D+(\d+)$/.exec(score.trim());
  const d = m ? Number(m[1]) - Number(m[2]) : NaN;
  return d > 0 ? { text: `Won ${score}`, tone: "good" } : d < 0 ? { text: `Lost ${score}`, tone: "bad" } : { text: d === 0 ? `Draw ${score}` : score, tone: "" };
}
const day = (at: number, time = false) => new Date(at).toLocaleString(undefined, { day: "numeric", month: "short", ...(time ? { hour: "2-digit", minute: "2-digit" } : {}) });

/** What the screen tells its owner (what Coach is doing, open / close) and asks it for (picture candidates of a map). */
export interface PanelEvents { mode?(mode: PanelMode): void; open?(isOpen: boolean): void; art?(map: string): string[] }

/**
 * `events` hear what Coach is doing and when the screen opens or closes (the top-bar button shows both). The panel is a full screen
 * under the game's top bar (its top edge: --vc-cp-top on the element); Esc and a click on the top bar close it.
 */
export function createPanel(host: HTMLElement, onAction: (action: PanelAction) => void, events: PanelEvents = {}): PanelView {
  const doc = host.ownerDocument;
  const win = doc.defaultView;
  ensureStyles(doc);
  const root = el("section", "vc-root vc-panel vc-cp");
  root.setAttribute("role", "dialog");
  root.setAttribute("aria-label", "Coach");
  root.tabIndex = -1;
  root.hidden = true;
  // Keys and clicks in the panel must not reach the game's hotkeys or lobby handlers.
  for (const type of ["keydown", "keyup", "keypress", "pointerdown"]) root.addEventListener(type, (e) => e.stopPropagation());
  host.appendChild(root);
  let state: PanelState = EMPTY_STATE;
  /** null = no answer from Coach yet, false = it stopped answering. */
  let link: boolean | null = null;
  let mode: PanelMode = "connecting";
  let introTimer: ReturnType<typeof setTimeout> | null = null;
  let answerTimer: ReturnType<typeof setTimeout> | null = null;

  const fire = (action: PanelAction) => (e: Event) => { e.stopPropagation(); try { onAction(action); } catch { /* never into the game */ } };
  const button = (label: string, action: PanelAction, cls: string) => {
    const b = el("button", cls);
    b.append(el("span", undefined, label), el("i", "vc-chev")); // the chevron slides on hover (kit)
    b.addEventListener("click", fire(action));
    return b;
  };
  /** Coral only on the stage: one action on the screen leads. */
  const watch = (c: Clip, n: number) => button("Watch the moment", { type: "watchClip", clipId: c.id }, `${n ? "vc-btn" : "vc-btn-primary"} vc-cp-watch`);
  const warmup = (cls: string) => {
    const b = button("Start a warmup", { type: "runWarmup" }, `${cls} vc-cp-warm`);
    b.title = "A playlist built from your weaknesses";
    return b;
  };

  /** Which match, how it went, a waiting update, and whether Coach is there. */
  function header(): HTMLElement {
    const r = state.lastReplay;
    const head = cue(el("header", "vc-cp-head"), "head");
    head.append(el("h2", "vc-cp-map", r ? (r.map ?? "Unknown map") : "Coach"));
    if (r?.score) {
      const { text, tone } = result(r.score);
      const b = el("b", "vc-cp-score", text);
      b.dataset.tone = tone;
      head.append(b);
    }
    if (r) head.append(el("div", "vc-cp-meta", ["Last match", r.agent && `as ${r.agent}`, r.playedAt && day(r.playedAt, true), r.fights && `${r.fights} fights measured`].filter(Boolean).join(" · ")));
    const news = updateLine(state.update);
    if (news) {
      const box = el("div", "vc-cp-update");
      const text = el("div", undefined, news);
      text.title = news;
      box.append(text);
      if (canUpdate(state.update)) box.append(button("Update all", { type: "updateAll" }, "vc-btn"));
      head.append(box);
    }
    const pill = el("div", "vc-cp-health");
    const dot = el("i", "vc-dot");
    dot.dataset.health = mode === "offline" ? "down" : state.health;
    pill.append(dot, el("div", "vc-cp-status", mode !== "offline" && state.health === "degraded" ? "Coach is on, some features are off" : STATUS[mode]));
    const close = el("button", "vc-cp-close");
    close.setAttribute("aria-label", "Close");
    close.append(el("b", undefined, "Esc"), el("i", undefined, "×"));
    close.addEventListener("click", (e) => { e.stopPropagation(); hide(); });
    head.append(pill, close);
    return head;
  }

  /** The words of one weakness, the same for the stage and the smaller ones: order, sentence, usual, meaning, fight, actions. */
  function fix(w: Weakness, n: number, box: HTMLElement): HTMLElement {
    const c = w.worst, t = METRIC_TEXT[w.metric];
    box.dataset.metric = w.metric;
    box.dataset.clip = c.id;
    const [before, value, after] = t.say(textOf(w.metric, c.value), c.value);
    const say = el("h3", "vc-cp-say", before);
    say.append(el("b", undefined, value), after);
    const means = el("div", "vc-cp-means");
    means.append(el("b", undefined, t.name), `: ${t.means}. Lower is better.`);
    box.append(el("div", "vc-cp-tag", ORDER[n]), say, el("div", "vc-cp-usual", c.usual ? t.usual(textOf(w.metric, c.usual)) : "Coach needs more fights to know your usual."));
    if (n && c.usual) {
      // One ruler for all: the usual always sits at a third, so twice as far right is twice as bad.
      const scale = el("div", "vc-cp-scale");
      scale.setAttribute("aria-hidden", "true");
      scale.style.setProperty("--v", `${Math.min(100, (Math.abs(c.value) / c.usual) * 33.3).toFixed(1)}%`);
      scale.append(el("i"), el("div", undefined, "usual"), el("b", undefined, "this fight"));
      box.append(scale);
    }
    const where = [`Round ${c.round + 1} at ${c.t_round}`, c.weapon, c.enemy_agent && `against ${c.enemy_agent}`].filter(Boolean).join(", ");
    const acts = el("div", "vc-cp-acts");
    acts.append(watch(c, n), button("Train it", { type: "trainClip", clipId: c.id }, "vc-btn vc-cp-train"));
    for (const more of w.clips) if (more !== c) {
      const b = button(`Also round ${more.round + 1}, ${more.t_round}`, { type: "watchClip", clipId: more.id }, "vc-btn-text vc-cp-more");
      b.title = more.line;
      acts.append(b);
    }
    box.append(means, el("div", "vc-cp-where", `${where}. ${OUTCOME[c.outcome]}`), acts);
    return box;
  }

  /** The stage: the one thing to fix and its picture, or what Coach is doing instead. */
  function hero(first: Weakness | undefined): HTMLElement {
    const stage = el("div", "vc-cp-hero");
    const lead = cue(el("div", "vc-cp-lead"), "hero");
    if (first) fix(first, 0, lead);
    else {
      const [tag, say, text] = STAGE[mode];
      lead.append(el("div", "vc-cp-tag", tag), el("h3", "vc-cp-say", say), el("div", "vc-cp-usual", mode === "analyzing" && state.progress ? `${state.progress.ready} of ${state.progress.total} ready. ${text}` : text));
      if (mode === "analyzing") {
        const at = (BUSY as readonly string[]).indexOf(state.lastReplay?.status ?? "");
        const steps = el("ol", "vc-cp-steps");
        BUSY_LABEL.forEach((l, i) => {
          const s = el("li", undefined, l);
          s.dataset.step = i < at ? "done" : i === at ? "now" : "next";
          steps.append(s);
        });
        lead.append(steps);
      } else if (mode !== "offline" && mode !== "connecting") {
        const acts = el("div", "vc-cp-acts");
        acts.append(warmup("vc-btn-primary"));
        lead.append(acts);
      }
    }
    let urls: string[] = [];
    try { urls = events.art?.(state.lastReplay?.map ?? "Ascent") ?? []; } catch { /* no picture */ }
    const art = el("i", "vc-cp-art");
    if (urls.length) art.style.backgroundImage = urls.map((u) => `url("${u}")`).join(",");
    stage.append(cue(art, "pic"), lead);
    if (first) {
      const pic = cue(el("figure", "vc-cp-pic"), "pic");
      const { svg, caption } = picture(first.worst);
      pic.append(svg, el("figcaption", undefined, caption));
      stage.append(pic);
    }
    return stage;
  }

  /** One metric over the last matches: a bar per match (shorter = better), its value, its day, the drill rounds before it. */
  function trend(c: CarryOver): HTMLElement {
    const box = el("div", "vc-cp-trend");
    box.dataset.metric = c.metric;
    box.dataset.trend = c.trend;
    const bars = el("div", "vc-cp-bars");
    bars.setAttribute("role", "img");
    bars.setAttribute("aria-label", c.line);
    const max = Math.max(...c.matches.map((m) => m.median)) || 1;
    c.matches.forEach((m, i) => {
      const col = el("div");
      if (i >= c.matches.length - c.recent) col.className = "is-new";
      const bar = el("i");
      bar.style.setProperty("--h", (m.median / max).toFixed(3));
      col.append(el("b", undefined, textOf(c.metric, m.median)), bar, el("div", undefined, day(m.at)));
      col.title = `${m.rounds} drill round${m.rounds === 1 ? "" : "s"} before this match`;
      bars.append(col);
    });
    const line = c.line.replace(/^[^:]+: */, ""); // the headline names the metric already
    box.append(el("h3", "vc-cp-say", `${METRIC_TEXT[c.metric].name}: ${TREND[c.trend]}`), el("div", "vc-cp-usual", `${line.charAt(0).toUpperCase()}${line.slice(1)}.`), bars,
      el("div", "vc-cp-means", "Your typical fight in each match. A shorter bar is better."));
    return box;
  }

  function column(n: number): HTMLElement { return cue(el("article", "vc-cp-col"), n ? "" : "next"); }

  function render(): void {
    const next = panelMode(state, link);
    if (next !== mode) { mode = next; try { events.mode?.(mode); } catch { /* never into the game */ } }
    root.dataset.mode = mode;
    const list = mode === "ready" ? weaknesses(state.clips) : [];
    const cols = list.slice(1).map((w, i) => fix(w, i + 1, column(i)));
    const carry = mode === "offline" || mode === "connecting" ? [] : (state.carryOver ?? []);
    if (!list.length) HOW.slice(0, carry.length ? 2 : 3).forEach(([say, text], i) => {
      const c = column(i);
      c.append(el("div", "vc-cp-tag", ["First", "Then", "After that"][i]), el("h3", "vc-cp-say", say), el("div", "vc-cp-usual", text));
      cols.push(c);
    });
    if (list.length || carry.length) {
      const c = column(cols.length);
      c.classList.add("vc-cp-time");
      c.append(el("div", "vc-cp-tag", "Over time"), ...(carry.length ? carry.map(trend) : [el("h3", "vc-cp-say", "No trend yet"), el("div", "vc-cp-usual", "After three matches you see here if your aim gets better.")]));
      if (list.length) c.append(warmup("vc-btn"));
      cols.push(c);
    }
    const band = el("div", "vc-cp-next");
    band.append(...cols);
    const body = el("div", "vc-cp-body vc-scroll");
    body.append(hero(list[0]), band);
    root.replaceChildren(header(), body);
    if (root.dataset.intro !== undefined) choreograph(root, { cues: CUES, stagger: 80 }); // data came in mid-intro
  }

  /** The screen wipes in (its own entry), then every [data-vc] part plays at its cue. */
  function play(): void {
    root.classList.remove("vc-in");
    void root.offsetWidth;
    root.style.setProperty("--vc-at", "0ms");
    root.classList.add("vc-in");
    choreograph(root, { cues: CUES, stagger: 80 });
  }

  function endIntro(): void {
    if (introTimer !== null) clearTimeout(introTimer);
    introTimer = null;
    delete root.dataset.intro;
  }
  function stopWaiting(): void {
    if (answerTimer !== null) clearTimeout(answerTimer);
    answerTimer = null;
  }

  /** Esc closes the screen before the page's own Esc runs (window capture is the first listener); held Esc is ignored. */
  const onKey = (e: KeyboardEvent) => {
    if (e.key !== "Escape" || root.hidden) return;
    e.preventDefault();
    e.stopImmediatePropagation();
    if (!e.repeat) hide();
  };
  /** A press outside the screen (the game's top bar) closes it; the Coach button toggles it itself. */
  const onPress = (e: Event) => {
    const t = e.target as Element | null;
    if (!root.hidden && t && !root.contains(t) && !t.closest?.(".vc-coach-btn")) hide();
  };

  function show(): void {
    if (!root.hidden) return;
    root.hidden = false;
    root.dataset.state = "open";
    root.dataset.intro = "";
    win?.addEventListener("keydown", onKey, true);
    doc.addEventListener("pointerdown", onPress, true);
    play();
    try { root.focus({ preventScroll: true }); events.open?.(true); } catch { /* never into the game */ }
    if (introTimer !== null) clearTimeout(introTimer);
    introTimer = setTimeout(endIntro, INTRO_MS);
  }
  function hide(): void {
    const was = !root.hidden;
    endIntro();
    win?.removeEventListener("keydown", onKey, true);
    doc.removeEventListener("pointerdown", onPress, true);
    root.hidden = true;
    root.dataset.state = "closed";
    if (was) try { events.open?.(false); } catch { /* never into the game */ }
  }
  render();
  root.dataset.state = "closed";
  return {
    element: root,
    setState(next) { stopWaiting(); state = next; link = true; render(); },
    awaitAnswer() {
      stopWaiting();
      answerTimer = setTimeout(() => { answerTimer = null; link = false; render(); }, ANSWER_MS);
    },
    mode: () => mode,
    show, hide,
    toggle() { if (root.hidden) show(); else hide(); return !root.hidden; },
    isOpen: () => !root.hidden,
    destroy() { endIntro(); stopWaiting(); hide(); root.remove(); },
  };
}
