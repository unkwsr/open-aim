import { minifyCss } from "@vaim-coach/ui-theme";
import { BASE_CSS } from "./base.js";
import { LOBBY_CSS } from "./lobby.js";
import { INTRO_CSS } from "./intro.js";
import { SCREENS_CSS } from "./screens.js";
import { COLLECTION_CSS } from "./collection.js";
import { BUY_CSS } from "./buy.js";

export { watchIntro } from "./intro.js";
/** The whole openVaim skin as one stylesheet (the theme itself is added once by ensureTheme). */
export const SKIN_CSS = minifyCss(BASE_CSS + LOBBY_CSS + SCREENS_CSS + COLLECTION_CSS + BUY_CSS + INTRO_CSS);
