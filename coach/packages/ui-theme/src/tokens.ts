// Design tokens. One source for every Coach surface (in-page panel, openVaim skin, viewer windows).
// Palette sampled (PIL) from the refs: VALORANT V26 key art (paper, coral, navy bars, indigo circuits, weapon glow),
// the client lobby + Collection (loading navy, slot fills, tiles, gold stripes) and Champions 2026 (charcoal, gold).
// Type: Big Shoulders Display (Tungsten-like display), Barlow / Barlow Semi Condensed (DIN-like UI), Pirata One
// (blackletter accent). They ship inlined as FONTS_CSS from "@vaim-coach/ui-theme/fonts"; until that sheet is
// present, the stacks fall back to Windows' Bahnschrift.

export const COLOR = {
  ink: "#0b0f14",
  navy: "#0f1923",
  navy2: "#16222e",
  navy3: "#1f2d3a",
  /** Loading screen / app base of the client. */
  night: "#111524",
  /** Top nav and rails of the client. */
  bar: "#090c13",
  /** Chevron slot fill, top → bottom. */
  slot: "#121c22",
  slotD: "#080d13",
  /** Collection tile. */
  tile: "#2c2e3a",
  coral: "#ff4655",
  coralD: "#d93847",
  /** Coral as the client renders it (FIND MATCH, PLAY tab). */
  coralC: "#ef3055",
  paper: "#ece8e1",
  paperDim: "rgba(236,232,225,.62)",
  paperFaint: "rgba(236,232,225,.38)",
  line: "rgba(236,232,225,.12)",
  line2: "rgba(236,232,225,.22)",
  /** Hairline gold of the client stripes and Champions brackets (sampled #c0b276 / #c6b072). */
  gold: "#c6b072",
  goldHi: "#ecd9a0",
  glow: "#feb62e",
  charcoal: "#262626",
  charcoalD: "#131313",
  teal: "#3dd5b0",
  amber: "#f5b544",
  indigo: "#6f74ff",
  /** Circuit-line indigo of the key art (on paper). */
  circuit: "#4729bb",
  violet: "#b46cff",
  lavender: "#f0d0f0",
} as const;

/** UI face (DIN-like). Also the canvas font of the viewer. */
export const FONT = `"Barlow","Bahnschrift","DIN Next LT Pro","DIN Alternate","Segoe UI",system-ui,sans-serif`;
/** Compact caps for labels, buttons, tabs. */
export const FONT_COND = `"Barlow Semi Condensed","Bahnschrift SemiCondensed","Bahnschrift","Arial Narrow",system-ui,sans-serif`;
/** Heavy ultra-condensed display (Tungsten-like). */
export const FONT_DISPLAY = `"Big Shoulders Display","Tungsten","Bahnschrift Condensed","Impact","Arial Narrow",sans-serif`;
/** Blackletter accent, Champions-style headlines only. */
export const FONT_ACCENT = `"Pirata One","UnifrakturCook","Old English Text MT",serif`;

export const MOTION = {
  ease: "cubic-bezier(.16,1,.3,1)",
  easeSnap: "cubic-bezier(.7,0,.2,1)",
  /** Hard ease-out for drops and locks (fast start, no overshoot). */
  easeDrop: "cubic-bezier(.2,.9,.1,1)",
  fast: 140,
  base: 260,
  slow: 420,
  intro: 700,
  stagger: 50,
} as const;

/** Chamfer size (px) for cut corners. */
export const CUT = 10;

/**
 * Button / slot shapes from the lobby-load clip (ref 04). Written as polygons over element-level custom properties,
 * so an element can change its notch (--vc-n) or chevron depth (--vc-chev) and the shape follows.
 * (Custom properties that reference other custom properties resolve where they are declared, hence plain strings.)
 */
/** Notched: top-left and bottom-right cut by --vc-n (default 7px). Secondary buttons, toggles, segments. */
export const NOTCH = "polygon(var(--vc-n) 0,100% 0,100% calc(100% - var(--vc-n)),calc(100% - var(--vc-n)) 100%,0 100%,0 var(--vc-n))";
/** Chevron-bottom slot: flat top, pointed bottom --vc-chev deep (default 34px). */
export const CHEVRON = "polygon(0 0,100% 0,100% calc(100% - var(--vc-chev)),50% 100%,0 calc(100% - var(--vc-chev)))";

const kebab = (k: string) => k.replace(/[A-Z0-9]/g, (m) => `-${m.toLowerCase()}`);

/** CSS custom properties, all prefixed --vc- so they never clash with openVaim's own. */
export const TOKENS_CSS = `:root{${Object.entries(COLOR).map(([k, v]) => `--vc-${kebab(k)}:${v};`).join("")}`
  + `--vc-font:${FONT};--vc-font-cond:${FONT_COND};--vc-display:${FONT_DISPLAY};--vc-accent:${FONT_ACCENT};`
  + `--vc-ease:${MOTION.ease};--vc-ease-snap:${MOTION.easeSnap};--vc-ease-drop:${MOTION.easeDrop};`
  + `--vc-t-fast:${MOTION.fast}ms;--vc-t:${MOTION.base}ms;--vc-t-slow:${MOTION.slow}ms;--vc-t-intro:${MOTION.intro}ms;--vc-stagger:${MOTION.stagger}ms;`
  + `--vc-cut:${CUT}px;--vc-n:7px;--vc-chev:34px;`
  + `--vc-chamfer:polygon(var(--vc-cut) 0,100% 0,100% calc(100% - var(--vc-cut)),calc(100% - var(--vc-cut)) 100%,0 100%,0 var(--vc-cut));`
  + `--vc-chamfer-sm:polygon(6px 0,100% 0,100% calc(100% - 6px),calc(100% - 6px) 100%,0 100%,0 6px);`
  + `--vc-slant:polygon(8px 0,100% 0,calc(100% - 8px) 100%,0 100%);`
  + `}`;
