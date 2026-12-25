// openVaim's theme variables remapped to Coach tokens, plus global type/scrollbar/focus/control polish. Owner: skin-lobby.
//
// openVaim's theme (theme-esports.css) scopes its rules as `html[data-aim-local]:not(#es) body …` (1 id) and uses
// !important a lot. Ours carry one more id (`:not(#vc)`) and the skin attribute, so they win on specificity alone;
// !important is only used where openVaim's own rule is !important. Every rule is gated on html[data-vc-skin]:
// removing the attribute (or the <style>) gives openVaim its own look back, and a selector that stops matching
// just does nothing.

import { NOTCH, NOTCH_EDGE } from "@vaim-coach/ui-theme";

/** Prefix for every skin rule on openVaim's pages: beats `html[data-aim-local]:not(#es) body` by one id. */
export const S = "html[data-vc-skin][data-aim-local]:not(#vc):not(#es) body";
/** Root scope for custom properties (beats openVaim's `:root` / `:root[data-aim-local]`). */
export const R = "html[data-vc-skin][data-aim-local]:not(#vc)";

/*
 * The button family of the design system (ui-theme kit: .vc-cta / .vc-btn / .vc-seg / .vc-tab), written for openVaim's
 * own elements, which we can't give children or classes. Each builder returns full rules for a selector list.
 * openVaim forces transform:none / clip-path / letter-spacing with !important, so press and hover move with the
 * individual `scale` / `translate` properties and the shape rules carry !important.
 */
const TR = (...p: string[]) => p.map((x) => `${x} var(--vc-t) var(--vc-ease)`).join(",");
const BTN_TYPE = "--es-head:var(--vc-font-cond);font-style:normal!important;text-transform:uppercase!important;filter:none!important";

/* ---------- v2 type (ui-theme fonts: display = Big Shoulders 700/900, cond = Barlow Semi Condensed 600, body = Barlow 500).
   openVaim sets most of its type with `font: … var(--es-head) !important`, and its theme gives EVERY element
   `font-family:var(--es-head)!important` (so nothing inherits a family, and every openVaim rule reads --es-head).
   So the face is picked by setting --es-head on the element: it and its own spans follow. */
const TYPE = (fam: string) => `--es-head:var(${fam})`;
/** Titles, map names, big numbers. */
export const DISPLAY = `${TYPE("--vc-display")};font-weight:900!important;text-transform:uppercase!important;letter-spacing:.01em!important;line-height:.9!important`;
/** Same face at 700 for smaller titles (rows, card names). */
export const DISPLAY7 = `${TYPE("--vc-display")};font-weight:700!important;text-transform:uppercase!important;letter-spacing:.02em!important`;
/** Spaced caps label: `px` size, `em` tracking (the condensed face has one weight). */
export const LABEL = (px: number, em: number) => `${TYPE("--vc-font-cond")};font-size:${px}px!important;letter-spacing:${String(em).replace(/^0\./, ".")}em!important;text-transform:uppercase!important`;
/** Big tabular number. */
export const NUM = `${TYPE("--vc-display")};font-weight:900!important;font-variant-numeric:tabular-nums;letter-spacing:0!important`;

/* ---------- decoration primitives (key art 01, client 04, Champions 03) as background layers and clip-paths, for
   openVaim's own pseudo-elements: no extra nodes in its DOM. Positions are "left 40px top 20px"-style 4-value offsets,
   so one layer can hang off any corner of a box. */
/** Solid fills and tick patterns as root custom properties (declared once in BASE_CSS), so each layer is short. */
const FILL: Record<string, string> = { "var(--vc-circuit)": "--vc-sk-ci", "var(--vc-coral)": "--vc-sk-co", "var(--vc-gold)": "--vc-sk-go" };
const DECOR_VARS = Object.entries(FILL).map(([c, v]) => `${v}:linear-gradient(${c} 0 0);`).join("")
  + "--vc-sk-t10:repeating-linear-gradient(90deg,rgba(236,232,225,.3) 0 1px,transparent 1px 10px);--vc-sk-t50:repeating-linear-gradient(90deg,rgba(236,232,225,.3) 0 1px,transparent 1px 50px);"
  + "--vc-sk-v10:repeating-linear-gradient(rgba(236,232,225,.3) 0 1px,transparent 1px 10px);--vc-sk-v50:repeating-linear-gradient(rgba(236,232,225,.3) 0 1px,transparent 1px 50px);"
  + "--vc-sk-dot:radial-gradient(circle,var(--vc-circuit) 3.5px,transparent 4.5px);"
  + "--vc-sk-gs:linear-gradient(135deg,transparent 46%,var(--vc-gold) 0 47.4%,transparent 0 50%,var(--vc-gold) 0 51.4%,transparent 0);";
/** One solid rectangle: a line, a dash, a bar. */
export const BOX = (c: string, pos: string, size: string) => `${FILL[c] ? `var(${FILL[c]})` : `linear-gradient(${c} 0 0)`} ${pos}/${size} no-repeat`;
/** Circuit trace (indigo, 2px) from a corner: points are [x,y] px offsets from that corner, axis-aligned turns; dot terminal at the end. */
export const TRACE = (corner: "tl" | "tr" | "bl" | "br", pts: [number, number][]) => {
  const [h, v] = [corner[1] === "l" ? "left" : "right", corner[0] === "t" ? "top" : "bottom"];
  const at = (x: number, y: number) => `${h} ${x}px ${v} ${y}px`;
  const out: string[] = [];
  for (let i = 1; i < pts.length; i++) {
    const [[x1, y1], [x2, y2]] = [pts[i - 1] as [number, number], pts[i] as [number, number]];
    out.push(BOX("var(--vc-circuit)", at(Math.min(x1, x2), Math.min(y1, y2)), `${Math.abs(x2 - x1) || 2}px ${Math.abs(y2 - y1) || 2}px`));
  }
  const [ex, ey] = pts[pts.length - 1] as [number, number];
  out.push(`var(--vc-sk-dot) ${at(ex - 4, ey - 4)}/10px 10px no-repeat`);
  return out.join(",");
};
/** Tick ruler: short ticks every 10px, long every 50px. `pos` 4-value offset, `w` its length (any CSS length). */
export const RULER = (pos: string, w: string) => `var(--vc-sk-t50) ${pos}/${w} 10px no-repeat,var(--vc-sk-t10) ${pos}/${w} 5px no-repeat`;
/** Vertical tick ruler. */
export const RULER_V = (pos: string, h: string) => `var(--vc-sk-v50) ${pos}/10px ${h} no-repeat,var(--vc-sk-v10) ${pos}/5px ${h} no-repeat`;
/** Client corner stripes: two gold diagonal bands across a square corner block of `s`px. */
export const STRIPES = (pos: string, s: number) => `var(--vc-sk-gs) ${pos}/${s}px ${s}px no-repeat`;
/** Champions gold corner brackets (long arm, short arm) in all four corners of the box. */
export const CORNERS = (a: number, b: number) => (["left top", "right top", "left bottom", "right bottom"] as const)
  .map((p) => `${BOX("var(--vc-gold)", p, `${a}px 1px`)},${BOX("var(--vc-gold)", p, `1px ${b}px`)}`).join(",");
/** Several angular shards in one clip-path: each polygon is closed back to its first point, so the links cancel out. */
export const SHARDS = (...polys: string[][]) => `polygon(${polys.map((p) => [...p, p[0]].join(",")).join(",")})`;
/** Spaced-caps edge label (key art): pseudo-element text, coral 9px. */
export const EDGE = (text: string, c = "var(--vc-coral)") => `content:"${text}";${LABEL(9, 0.46)};line-height:1!important;color:${c};white-space:pre`;
/** Inner hairline frame 4px inside a coral bar: two inset rings (bar color, then the hairline). */
const RING = (bar: string, line: string) => `inset 0 0 0 4px ${bar},inset 0 0 0 5px ${line}`;

/**
 * Primary CTA, the FIND MATCH bar: flat coral rectangle; hover lightens it and draws the inner hairline frame;
 * press compresses it. `sel` is relative to S (rules are nested in it). The light sweep lives on a pseudo where the
 * element has one free (see lobby.ts .es-ml-go).
 */
export const cta = (sel: string) => `
${S}{${sel}{background:var(--vc-coral)!important;color:#fff!important;border:0!important;border-radius:0!important;clip-path:none!important;
 box-shadow:${RING("var(--vc-coral)", "rgba(255,255,255,0)")}!important;${BTN_TYPE};letter-spacing:.1em!important;
 transition:background-color var(--vc-t-fast) linear,${TR("box-shadow", "scale", "translate")}!important;
 &:hover{background:#ff5865!important;box-shadow:${RING("#ff5865", "rgba(255,255,255,.75)")}!important}
 &:active{scale:.97 .94}
 &:focus-visible{outline:none!important;box-shadow:${RING("var(--vc-coral)", "#fff")}!important}
 &:is(:disabled,[aria-disabled=true]){background:var(--vc-navy-3)!important;color:var(--vc-paper-faint)!important;box-shadow:none!important}
}}`;

/** Secondary: notched hairline outline (drawn, not bordered); hover brightens the edge and washes the fill. `sel` relative to S. */
export const secondary = (sel: string) => `
${S}{${sel}{--vc-edge:var(--vc-line-2);background:${NOTCH_EDGE},transparent!important;border:0!important;border-radius:0!important;box-shadow:none!important;
 clip-path:${NOTCH}!important;color:var(--vc-paper)!important;${BTN_TYPE};font-weight:600!important;letter-spacing:.1em!important;
 transition:background-color var(--vc-t-fast) linear,color var(--vc-t-fast) linear,${TR("scale", "translate")}!important;
 &:hover{--vc-edge:rgba(236,232,225,.62);background-color:rgba(236,232,225,.07)!important;color:#fff!important}
 &:active{scale:.96}
 &:focus-visible{--vc-edge:var(--vc-gold);outline:none!important}
}}`;

/** Segmented control: notched hairline well; the selected option (`on`, a compound like `.is-on`) is a notched paper block. */
export const segmented = (wrap: string, on: string) => `
${S}{${wrap}{--vc-edge:var(--vc-line-2);gap:0!important;padding:0!important;border:0!important;border-radius:0!important;box-shadow:none!important;background:${NOTCH_EDGE},transparent!important;clip-path:none!important;
 button{border:0!important;border-radius:0!important;box-shadow:none!important;background:transparent!important;color:var(--vc-paper-dim)!important;clip-path:${NOTCH}!important;
  font-family:var(--vc-font)!important;text-transform:uppercase!important;letter-spacing:.12em!important;transition:background-color var(--vc-t-fast) linear,color var(--vc-t-fast) linear,${TR("scale")}!important}
 button:hover{color:var(--vc-paper)!important;background:rgba(236,232,225,.06)!important}
 button:active{scale:.95}
 button:is(${on}){background:var(--vc-paper)!important;color:var(--vc-navy)!important}
}}`;

export const BASE_CSS = `
${R}{
--es-bg:var(--vc-navy);--es-panel:var(--vc-navy-2);--es-raised:var(--vc-navy-3);--es-raised-2:#283849;
--es-line:rgba(236,232,225,.1);--es-line-2:rgba(236,232,225,.2);
--es-text:var(--vc-paper);--es-soft:rgba(236,232,225,.84);--es-muted:var(--vc-paper-dim);--es-dim:var(--vc-paper-faint);
--es-red:var(--vc-coral);--es-red-2:#ff5f6c;--es-red-d:var(--vc-coral-d);--es-red-wash:rgba(255,70,85,.14);
--es-green:var(--vc-teal);--es-head:var(--vc-font);
--es-ease:var(--vc-ease);--es-glass:rgba(15,25,35,.94);--es-glass-blur:none;--es-glass-edge:var(--vc-line-2);
--local-font:var(--vc-font);--local-accent:var(--vc-coral);--aim-focus:var(--vc-paper);
--vc-sk-chrome:#0b131b;--vc-sk-deep:#0a1219;--vc-sk-wash:rgba(255,70,85,.12);
--vc-sk-stripes:repeating-linear-gradient(-55deg,var(--vc-gold) 0 3px,transparent 3px 9px);
${DECOR_VARS}color-scheme:dark;accent-color:var(--vc-coral)}
${S} :is(.hall-root,.hall-portal,.al-studio-shell),${S} :is(.hall-root,.hall-portal).hall-light{
--h-font:var(--vc-font);--h-bg:var(--vc-navy);--h-panel:var(--vc-navy-2);--h-surface:var(--vc-navy-3);--h-surface-soft:rgba(31,45,58,.6);
--h-chrome:var(--vc-sk-chrome);--h-chrome-2:var(--vc-navy-2);--h-chrome-line:var(--vc-line);--h-topnav:var(--vc-sk-chrome);
--h-border:var(--vc-line);--h-rule:var(--vc-line-2);--h-row-active:#283849;--h-row-hover:var(--vc-navy-3);
--h-text:var(--vc-paper);--h-text-soft:rgba(236,232,225,.84);--h-text-muted:var(--vc-paper-dim);--h-text-author:rgba(236,232,225,.84);
--h-accent:var(--vc-coral);--h-accent-mid:var(--vc-coral-d);--h-accent-deep:#7d1f2a;--h-danger:var(--vc-coral);
--h-tone-warm:var(--vc-coral);--h-tone-cool:var(--vc-paper);--h-tone-deep:#ff5f6c}
html[data-vc-skin]:not(#vc) body{font-family:var(--vc-font)!important;color:var(--vc-paper);-webkit-font-smoothing:antialiased;text-rendering:optimizeLegibility}
${S}{background:var(--vc-navy)!important}
html[data-vc-skin] ::selection{background:var(--vc-coral);color:#fff}
/* v2 type everywhere: headings in the display face, buttons and tabs in condensed caps */
${S}:not(.al-training-active) :is(h1,h2){${DISPLAY}}
${S}:not(.al-training-active) h3{${DISPLAY7}}
${S} :is(h4,th,button,.hall-tab,kbd){--es-head:var(--vc-font-cond)}

/* scrollbars: openVaim's own '* { scrollbar-color: var(--es-line-2) … }' picks up the remap above (no universal rule here) */
html[data-vc-skin][data-aim-local]:not(#vc){scrollbar-color:rgba(236,232,225,.24) var(--vc-navy)}

/* focus: a paper hairline one step outside the control, never on mouse click */
${S} :is(button,a,input,select,textarea,[tabindex]):focus-visible{outline:1px solid var(--vc-paper)!important;outline-offset:2px!important}
${S} :is(button,a,[role=button]):focus:not(:focus-visible){outline:none}

/* text fields: navy well, hairline frame, coral edge on focus */
${S} :is(input[type=text],input[type=search],input[type=number],input:not([type]),select,textarea):not(.hall-scene-import-file){
caret-color:var(--vc-coral);transition:border-color var(--vc-t-fast) var(--vc-ease),background-color var(--vc-t-fast) var(--vc-ease)}
${S} :is(input,textarea)::placeholder{color:var(--vc-paper-faint);letter-spacing:.02em}
${S} input[type=range]{accent-color:var(--vc-coral)}

/* openVaim's shared button classes (dialogs, results, settings); their CTA / secondary looks are in screens.ts */
${S} :is(.gw-btn,.aim-btn,.al-btn){letter-spacing:.1em!important;font-style:normal!important}
${S} :is(.gw-btn,.aim-btn,.al-btn):active{scale:.96}
html[data-vc-skin][data-vc-motion=off] :is(.gw-btn,.aim-btn,.al-btn){transition:none!important}
`;
