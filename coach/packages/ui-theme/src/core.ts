// THEME_CSS (tokens + motion + kit) and the minifier, in their own module so decor.ts can build on them.
import { TOKENS_CSS } from "./tokens.js";
import { MOTION_CSS } from "./motion.js";
import { KIT_CSS } from "./kit.js";

/** Tokens + motion + components, minified (comments and spacing stripped). */
export const THEME_CSS = minifyCss(TOKENS_CSS + MOTION_CSS + KIT_CSS);

/** Tiny CSS minifier for static strings: drops comments, collapses whitespace. Keeps strings and calc() spacing intact. */
export function minifyCss(css: string): string {
  return css
    .replace(/\/\*[\s\S]*?\*\//g, "")
    .replace(/\s*\n\s*/g, "")
    .replace(/\s*([{};,>])\s*/g, "$1")
    .replace(/:\s+/g, ":")
    .replace(/;}/g, "}")
    .trim();
}
