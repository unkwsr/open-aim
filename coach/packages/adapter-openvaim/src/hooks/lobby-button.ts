// Coach button in openVaim's lobby top bar, with a badge for unreviewed clips.
// openVaim's lobby-bar.js rebuilds its own ".es-bar" (the element right before ".hall-topnav-right") whenever
// the sidebar changes, so we never put anything inside that bar: our button is the first child of
// ".hall-topnav-right", and a page watcher puts it back if the game re-renders the top nav.
import type { Hook } from "./types.js";
import { guard, ok, fail } from "./types.js";
import { watchPage } from "./page-watch.js";
import { inRound } from "./page.js";
import { coachShown, nativeUi } from "./native.js";

export const TOP_RIGHT = ".hall-topnav > .hall-topnav-right";
const BUTTON_CLASS = "vc-coach-btn";
const BAR_CLASS = "es-bar-btn";
/**
 * On a native v2 page the button goes without the bar's class (that class hides <span> labels there), and the game's
 * own `.hall-topnav-right > :not(.hall-sens) { display: none !important }` (no id weight) would hide it: one id-weight
 * :is() shows it again.
 */
export const NATIVE_BUTTON_CSS = `:is(#vc-g,.${BUTTON_CLASS}){display:inline-flex!important}`;

let count = 0;
/** What Coach is doing (panel-view PanelMode) and whether its screen is open: drawn as the button's status dot and pressed look. */
let status = "";
let open = false;
let onClick: (() => void) | null = null;
let watching = false;

const SVG = "http://www.w3.org/2000/svg";

function render(button: HTMLButtonElement): void {
  const b = button.querySelector<HTMLElement>(".vc-badge");
  if (b) {
    const prev = Number(b.dataset.count ?? 0);
    b.textContent = count > 9 ? "9+" : String(count);
    b.dataset.count = String(count);
    b.hidden = count <= 0;
    // Pop when the count goes up, never during a round (CSS drops it for reduced motion).
    if (count > prev && !inRound()) {
      b.classList.remove("is-pop");
      void b.offsetWidth;
      b.classList.add("is-pop");
    }
  }
  if (status) button.dataset.state = status;
  button.classList.toggle("is-on", open);
  button.setAttribute("aria-expanded", String(open));
  const doing = status === "offline" ? "not running" : status === "analyzing" ? "analyzing your last match" : "";
  button.title = count > 0 ? `Coach: ${count} clip${count === 1 ? "" : "s"} to review` : doing ? `Coach: ${doing}` : "Coach";
  button.setAttribute("aria-label", button.title);
}

/** Coach's mark: two coral shards locking into an aim caret, sized like the bar's own icons. */
function icon(): SVGSVGElement {
  const svg = document.createElementNS(SVG, "svg");
  svg.setAttribute("viewBox", "0 0 16 16");
  svg.setAttribute("class", "vc-coach-ico");
  svg.setAttribute("aria-hidden", "true");
  const shape = document.createElementNS(SVG, "path");
  shape.setAttribute("d", "M7.3.5v7L4.5 15.5H0v-2.2ZM8.7.5 16 13.3v2.2h-4.5L8.7 7.5Z");
  shape.setAttribute("fill", "currentColor");
  svg.append(shape);
  return svg;
}

function build(): HTMLButtonElement {
  const button = document.createElement("button");
  button.type = "button";
  button.className = BUTTON_CLASS; // our CSS draws the slanted tab, mark and badge (ensureButton adds the bar's class)
  const bg = document.createElement("i");
  bg.className = "vc-coach-bg";
  bg.setAttribute("aria-hidden", "true");
  const label = document.createElement("span");
  label.className = "vc-coach-label";
  label.textContent = "Coach";
  const dot = document.createElement("b");
  dot.className = "vc-badge";
  dot.dataset.count = String(count); // a re-mount after the game re-renders its nav does not pop
  const st = document.createElement("i");
  st.className = "vc-coach-st";
  st.setAttribute("aria-hidden", "true");
  button.append(bg, icon(), label, st, dot);
  button.addEventListener("click", (event) => { event.stopPropagation(); try { onClick?.(); } catch { /* never into the game */ } });
  render(button);
  return button;
}

/** Puts the button in place if the lobby top bar is shown, or takes it away while the player has Coach hidden. True when it is there. */
export function ensureButton(): boolean {
  if (!coachShown()) { document.querySelectorAll(`.${BUTTON_CLASS}`).forEach((b) => b.remove()); return false; }
  const host = document.querySelector(TOP_RIGHT);
  if (!host) return false;
  let button = host.querySelector<HTMLButtonElement>(`:scope > .${BUTTON_CLASS}`);
  if (!button) { button = build(); host.prepend(button); }
  // the bar's own button class gives the stock bar's spacing; a native v2 bar hides that class's labels
  button.classList.toggle(BAR_CLASS, !nativeUi());
  return true;
}

export function mountLobbyButton(click: () => void): void {
  onClick = click;
  ensureButton();
  if (watching) return;
  watching = true;
  let queued = false;
  watchPage(() => {
    if (queued) return;
    queued = true;
    requestAnimationFrame(() => { queued = false; ensureButton(); });
  }, { childList: true, subtree: true });
}

export function setBadge(n: number): void {
  count = Math.max(0, Math.floor(Number(n) || 0));
  document.querySelectorAll<HTMLButtonElement>(`.${BUTTON_CLASS}`).forEach(render);
}

/** The button's status dot (connecting / offline / analyzing / …) and its pressed look while the screen is open. */
export function setButtonState(mode: string | null, isOpen?: boolean): void {
  if (mode !== null) status = mode;
  if (isOpen !== undefined) open = isOpen;
  document.querySelectorAll<HTMLButtonElement>(`.${BUTTON_CLASS}`).forEach(render);
}

export const lobbyButton: Hook = {
  feature: "lobbyButton",
  probe: () => guard(() => !coachShown() ? ok("hidden: Coach is off in the page's settings") : document.querySelector(TOP_RIGHT)
    ? ok("lobby top bar found")
    : fail(`lobby top bar (${TOP_RIGHT}) not on this page`)),
};

export const badge: Hook = {
  feature: "badge",
  probe: () => guard(() => {
    if (!coachShown()) return ok("hidden with the Coach button");
    if (document.querySelector(`.${BUTTON_CLASS} .vc-badge`)) return ok("badge on the Coach button");
    return document.querySelector(TOP_RIGHT) ? ok("lobby top bar found (badge mounts with the button)") : fail("no lobby top bar for the badge");
  }),
};
