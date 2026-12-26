export { COLOR, FONT, FONT_COND, FONT_DISPLAY, FONT_ACCENT, MOTION, CUT, NOTCH, CHEVRON, TOKENS_CSS } from "./tokens.js";
export { KEYFRAMES, DECOR_KEYFRAMES, MOTION_CSS, type Keyframe } from "./motion.js";
export { KIT_CSS, ENTRY_MS, NOTCH_EDGE, SLOT_EDGE, WIPE } from "./kit.js";
export { DECOR_PAGE_CSS, THEME_PAGE_CSS } from "./decor.js";
export { DECOR_CSS, DECOR_MOTION_CSS } from "./decor-extra.js";
export { THEME_FULL_CSS } from "./full.js";
export { CONTROLS_CSS } from "./controls.js";
export { FX_CSS, FX_KEYFRAMES } from "./fx.js";
export { choreograph, cueOf, motionOff, type ChoreoOptions, type ChoreoResult } from "./choreo.js";
// FONTS_CSS (≈110 KB of inlined woff2) lives in "@vaim-coach/ui-theme/fonts" so the core import stays small.
export { THEME_CSS, minifyCss } from "./core.js";
