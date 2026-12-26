// Bundled faces as data: URLs. openVaim blocks every non-localhost request and the viewer CSP forbids network, so
// nothing here may point at a URL. Kept out of THEME_CSS (≈110 KB): inject it once per document, next to the theme.
// Licenses: Big Shoulders Display, Barlow, Barlow Semi Condensed, Pirata One — all SIL Open Font License 1.1.
import { FONT_DATA } from "./fonts-data.js";

const face = (family: string, weight: number, data: string) =>
  `@font-face{font-family:"${family}";font-style:normal;font-weight:${weight};font-display:block;src:url(data:font/woff2;base64,${data}) format("woff2")}`;

/** @font-face rules for --vc-display (700, 900), --vc-font (500), --vc-font-cond (600) and --vc-accent (400). */
export const FONTS_CSS = [
  face("Big Shoulders Display", 900, FONT_DATA.display900),
  face("Big Shoulders Display", 700, FONT_DATA.display700),
  face("Barlow", 500, FONT_DATA.ui500),
  face("Barlow Semi Condensed", 600, FONT_DATA.cond600),
  face("Pirata One", 400, FONT_DATA.accent400),
].join("");

export const FONTS_STYLE_ID = "vc-fonts";

/** Adds FONTS_CSS to a document once. */
export function ensureFonts(doc: Document = document): void {
  if (doc.getElementById(FONTS_STYLE_ID)) return;
  const style = doc.createElement("style");
  style.id = FONTS_STYLE_ID;
  style.textContent = FONTS_CSS;
  (doc.head ?? doc.documentElement).appendChild(style);
}
