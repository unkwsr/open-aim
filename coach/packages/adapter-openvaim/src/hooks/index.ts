import type { Hook } from "./types.js";
import { pointerLockSleep } from "./page-watch.js";
import { lobbyButton, badge } from "./lobby-button.js";
import { panel } from "./panel.js";
import { roundHistory } from "./round-history.js";
import { playlistsRead, playlistsWrite, playlistStart } from "./playlists.js";
import { drillsRead, drillsWrite } from "./drills.js";
import { gameLook } from "./game-look.js";
import { updaterTrigger } from "./updater.js";
import { skin } from "./skin.js";
import { replaysHome } from "./replays-home.js";
import { settingsSection } from "./settings-section.js";
import { aimTelemetry } from "./aim-telemetry.js";

/** Every integration point, one per Feature. */
export const HOOKS: readonly Hook[] = [
  pointerLockSleep, lobbyButton, badge, panel, roundHistory,
  playlistsRead, playlistsWrite, playlistStart, drillsRead, drillsWrite, updaterTrigger, gameLook, skin, replaysHome, aimTelemetry, settingsSection,
];

export { safeProbe, type Hook } from "./types.js";
