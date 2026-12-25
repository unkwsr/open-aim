// THEME_PAGE_CSS plus the rest of the decoration (DECOR_EXTRA_CSS), the surfaces / form controls (CONTROLS_CSS) and the motion-v1 sting primitives (FX_CSS): the
// viewer, the showcase and the native fork UI. Its own module, so the in-page adapter (which only needs THEME_PAGE_CSS)
// never bundles them.
import { CONTROLS_CSS } from "./controls.js";
import { minifyCss } from "./core.js";
import { THEME_PAGE_CSS } from "./decor.js";
import { DECOR_EXTRA_CSS } from "./decor-extra.js";
import { FX_CSS } from "./fx.js";

export const THEME_FULL_CSS = THEME_PAGE_CSS + minifyCss(DECOR_EXTRA_CSS + CONTROLS_CSS + FX_CSS);
