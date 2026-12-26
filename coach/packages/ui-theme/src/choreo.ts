// Tiny choreography helper, safe in-page: no deps, no timers left running, no layout reads, one class write per element.
//
// Markup: give each element that should enter a `data-vc` attribute. Its value is the cue (ms from the start), or a
// cue name from `cues`, or empty for "next in order" (the previous cue + stagger). Parts inside it (.vc-p-frame,
// .vc-p-fill, …) start relative to their element, see DECOR_CSS.
//   <nav data-vc="150"> <div data-vc="art"> <button class="vc-cta" data-vc="cta">
// choreograph(root, { cues: { art: 350, cta: 1600 } }) sets --vc-at on each element and adds .vc-in, which starts
// the CSS entries in the same frame. Calling it again replays the whole sequence (the class is removed, one style
// flush, then added back), so a Replay button is just another call.

export interface ChoreoOptions {
  /** Named cues in ms, used by data-vc="<name>". Also accepts "<name>+<ms>" in markup. */
  cues?: Record<string, number>;
  /** Gap between elements with an empty data-vc (default 50 ms). */
  stagger?: number;
  /** Added to every cue (default 0). */
  offset?: number;
  /** Selector for the elements to cue (default "[data-vc]"). */
  selector?: string;
}

export interface ChoreoResult {
  /** Number of elements cued. */
  count: number;
  /** Latest cue in ms (the last element's start; its own entry runs after that). */
  last: number;
}

/** Resolve one data-vc value to ms. Exported for tests. */
export function cueOf(value: string, prev: number, opts: ChoreoOptions = {}): number {
  const v = value.trim();
  const stagger = opts.stagger ?? 50;
  if (v === "") return prev + stagger;
  if (/^-?\d+(\.\d+)?$/.test(v)) return Number(v);
  const m = /^([\w-]+)\s*([+-])\s*(\d+)$/.exec(v);
  const name = m ? (m[1] ?? "") : v;
  const base = opts.cues?.[name];
  if (base === undefined) return prev + stagger;
  return m ? base + (m[2] === "-" ? -1 : 1) * Number(m[3]) : base;
}

/** True when the document asks for no motion (data-vc-motion=off or the OS setting). */
export function motionOff(doc: Document): boolean {
  if (doc.documentElement.getAttribute("data-vc-motion") === "off") return true;
  const mm = doc.defaultView?.matchMedia?.("(prefers-reduced-motion: reduce)");
  return Boolean(mm?.matches);
}

/** Cue every [data-vc] element under root and (re)start its entry. */
export function choreograph(root: ParentNode & { ownerDocument?: Document | null }, opts: ChoreoOptions = {}): ChoreoResult {
  const els = Array.from(root.querySelectorAll<HTMLElement>(opts.selector ?? "[data-vc]"));
  const offset = opts.offset ?? 0;
  let prev = -(opts.stagger ?? 50);
  let last = 0;
  for (const el of els) el.classList.remove("vc-in");
  // One flush so removing and re-adding the class restarts the animations.
  if (els.length > 0) void els[0]?.offsetWidth;
  for (const el of els) {
    const at = Math.max(0, cueOf(el.dataset.vc ?? "", prev, opts) + offset);
    prev = at - offset;
    last = Math.max(last, at);
    el.style.setProperty("--vc-at", `${at}ms`);
    el.classList.add("vc-in");
  }
  return { count: els.length, last };
}
