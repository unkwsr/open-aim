# How open-aim works

## The big picture

```
┌──────────────── Electron app (app/main.js) ────────────────┐
│                                                            │
│  Local web server 127.0.0.1:8000                           │
│    ├─ serves the game from base/                           │
│    ├─ swaps in files from app/site/                        │
│    ├─ adds the extra scenarios (training-set.json)         │
│    └─ answers account and leaderboard requests locally     │
│                                                            │
│  Chromium window → http://localhost:8000/aim               │
│    └─ on every page, injects:                              │
│         theme-esports.css   ui.css   offline.css           │
│         lobby-bar.js   player-tools.js   studio-launch.js  │
│                                                            │
│  Studio → http://localhost:8000/studio/  (app/studio/)     │
│    └─ 2D map editor + 3D preview (three.js)                │
│                                                            │
│  Pages cannot load anything from the internet, except the  │
│  AIMVAL card's clips (AIMVAL_CLIPS in main.js). The app    │
│  itself downloads updates, game files and skins, and on    │
│  Install AIMVAL, AIMVAL's setup (both from GitHub).        │
└────────────────────────────────────────────────────────────┘
```

## Files in `app/`

| File | Job |
| --- | --- |
| `main.js` | Starts the server, opens the window, blocks the internet, injects styles and scripts |
| `preload.js` | Small bridge between the page and the app (fullscreen, backups, Install AIMVAL) |
| `backups.js` | Backs up player data at every launch (last 10 kept), restore, export, import |
| `theme-esports.css` | The esports look: colors, type, motion, glass |
| `ui.css` | Compact pause and results menus |
| `offline.css` | Hides sign-in, leaderboards and other online-only parts |
| `lobby-bar.js` | Top bar (Favorites, Creator, Quick start), FPS meter, smooth scrolling |
| `interface-mode.js` | Interface setting in Video settings: Enhanced (default, full theme) or Performance (no glass blur, no looping animations in rounds) |
| `startup-screen.js` | Startup screen over the lobby until its training list has loaded (lobby page only, 20 s safety limit); main.js keeps the window hidden until it is in place |
| `page-watch.js` | One page watcher the UI scripts share; it sleeps while the mouse is locked in a round |
| `smooth-scroll.js` | Mouse-wheel steps glide (~150 ms) in the lobby and menus instead of jumping; touchpads, zoom and aiming are left alone |
| `player-tools.js` | Backups and Sens tools panels |
| `aimval-card.js` | AIMVAL card at the lobby's top right: gameplay clips, info panel, collapse tab |
| `aimval-install.js` | Windows: on Install AIMVAL, downloads `AimValSetup.exe` from the latest `xBambooz/aimval` GitHub release, checks its SHA-256 and opens it |
| `studio/` | The Studio: `studio.js` (editor UI), `drill.js` (turns a layout into a playable drill), `map-data.js` (map outlines), `view3d.js` (3D preview), `detailed-map.js` (Detailed view: the game's real map, rewrapped for the Studio's three.js), `vendor/` (three.js, MIT) |
| `studio-store.js` | Saves your Studio drills so they show up in the lobby |
| `studio-launch.js` | Starts a Studio drill in the game and brings you back to the Studio after |
| `shooting-error.js` | The shooting error graph on the results screen |
| `translations.js`, `english-fixes.js` | Proper English for the interface |
| `test-maps.mjs` | Smoke test: loads several maps in a running app and reports errors |

## Native rounds on Linux and Mac

The Linux and Mac apps are native Electron menus around the Windows round engine
(`aimval-engine.exe`). They share one Wine layer in `app/`:

| File | Job |
| --- | --- |
| `wine-engine.js` | Finds the engine folder (`OPENVAIM_ENGINE_DIR`, or beside the app, or the app's data folder), translates Windows/host paths, prepares the Wine prefix and fonts, and stands in for the engine's named pipe with a token-protected loopback socket |
| `wine-bridge.cjs` | Runs inside Wine under the pinned Windows `node.exe`; joins the engine's `\\.\pipe\...` to that loopback socket and starts `aimval-engine.exe` |
| `wine-setup.js` | First launch: checks system Wine (Linux) or installs Mach9 (Mac), then downloads the release's game files and `node.exe`, checking every SHA-256 |
| `wine-main.cjs`, `wine-update.js` | Shared Electron entry point and update check (offers a release only when its `openVaim-linux-x86_64.AppImage`, `openVaim-linux-x86_64.deb` or `openVaim-mac.zip` is uploaded) |

`mac-engine.js`, `mac-setup.js`, `mac-main.cjs`, `mac-bridge.cjs` and `mac-update.js` are thin
compatibility shims over those modules. `native-round.js`, `main.js` and `preload.js` select them
for `darwin` and `linux`; Windows keeps its own direct engine launch. On Linux, Wine comes from
the system (set `OPENVAIM_WINE` / `OPENVAIM_WINESERVER` to override), while on Mac it comes from
the signed Mach9 archive downloaded on first launch.

Both apps ship code only: `build/linux.cjs` and `build/mac.cjs` bake in the SHA-256 of the
matching release's `openVaim-manifest.json` (`OPENVAIM_MANIFEST` at build time), and `.github/workflows/linux-app.yml` and `.github/workflows/macos-app.yml` add the app archives to a release that does not have them yet.

## Where player data lives

The game keeps history, bests, replays, scenes and settings in its own browser storage
(localStorage and IndexedDB), which Electron stores in `%APPDATA%\AimTrainer`.
Backups go to `%APPDATA%\AimTrainer-Backups`.

> **Careful:** running the app from this repository uses the same data folder as an installed
> AimTrainer, and makes a backup at every start. Close the installed app before running
> `npm start`, since only one copy can run at a time.

## Extra scenarios

`scripts/build-scenarios.mjs` reads every file in `scenarios/` and writes
`app/training-set.json`. `main.js` adds those entries to the game's training list and serves
their scenes, so they play exactly like built-in scenarios, with results and history.
