import { homedir } from "node:os";
import { join } from "node:path";
import { APP_DIR_NAME, APP_FILES } from "@vaim-coach/contracts";

/** Everything Coach keeps on disk. `VAIM_COACH_HOME` overrides the root (tests). */
export interface CoachPaths {
  home: string;
  db: string;
  config: string;
  apiJson: string;
  inbox: string;
  inboxFailed: string;
  replays: string;
  /** Copies of .vrf files imported from the Replays home. */
  imports: string;
  /** Import requests written by the game. */
  importQueue: string;
  /** Where the installed Coach is, for the game. */
  launchJson: string;
  /** The running game's own debug port. */
  gameJson: string;
  logs: string;
  undo: string;
  /** VALORANT's Demos folder (config.demos.folder overrides it at runtime). */
  demos: string;
}

export function resolvePaths(env: NodeJS.ProcessEnv = process.env): CoachPaths {
  const appData = env["APPDATA"] ?? join(homedir(), "AppData", "Roaming");
  const localAppData = env["LOCALAPPDATA"] ?? join(homedir(), "AppData", "Local");
  const home = env["VAIM_COACH_HOME"] ?? join(appData, APP_DIR_NAME);
  const inbox = join(home, APP_FILES.inboxDir);
  return {
    home,
    db: join(home, APP_FILES.db),
    config: join(home, APP_FILES.config),
    apiJson: join(home, APP_FILES.api),
    inbox,
    inboxFailed: join(inbox, "failed"),
    replays: join(home, APP_FILES.replaysDir),
    imports: join(home, APP_FILES.importsDir),
    importQueue: join(home, APP_FILES.importQueueDir),
    launchJson: join(home, APP_FILES.launch),
    gameJson: join(home, APP_FILES.game),
    logs: join(home, APP_FILES.logsDir),
    undo: join(home, APP_FILES.undoDir),
    demos: env["VAIM_DEMOS_DIR"] ?? join(localAppData, "VALORANT", "Saved", "Demos"),
  };
}
