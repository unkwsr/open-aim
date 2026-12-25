// Coach's design tokens, motion and components in the page, once, shared by the panel and the skin.
import { THEME_PAGE_CSS } from "@vaim-coach/ui-theme";
import { ensureFonts, FONTS_STYLE_ID } from "@vaim-coach/ui-theme/fonts";
import { nativeUi } from "./hooks/native.js";

export const THEME_STYLE_ID = "vc-theme";

/** Adds the theme and the fonts once; a native v2 page ships both itself, so nothing is loaded twice. */
/** Takes back the theme and fonts this module added (the page turned native and ships its own). */
export function dropTheme(doc: Document = document): void {
  doc.getElementById(THEME_STYLE_ID)?.remove();
  doc.getElementById(FONTS_STYLE_ID)?.remove();
}

export function ensureTheme(doc: Document = document): void {
  if (nativeUi(doc)) return;
  ensureFonts(doc); // bundled OFL fonts as data: URLs (openVaim blocks every non-local request)
  if (doc.getElementById(THEME_STYLE_ID)) return;
  const style = doc.createElement("style");
  style.id = THEME_STYLE_ID;
  style.textContent = THEME_PAGE_CSS;
  (doc.head ?? doc.documentElement).appendChild(style);
}
